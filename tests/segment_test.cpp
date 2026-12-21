#include "pe_builder.h"
#include "segment_loader_code.h"

#include "odl/data/segment_table.h"
#include "odl/formats/byte_reader.h"
#include "odl/importer/pe_image.h"
#include "odl/importer/segment_extraction.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using odl::data::Segment;
using odl::data::SegmentLevel;
using odl::data::SegmentTable;
using odl::formats::FormatError;
using odl::importer::extract_segment_table;
using odl::importer::PeImage;

namespace {

SegmentTable small_table() {
    SegmentTable table;
    table.source = {1234, 0xFEEDFACECAFEBEEFULL};
    table.segments.resize(SegmentTable::segment_count);
    table.segments[4].levels = {{"DOJO02", "DOJO02", 150, 150, -17, -22, 33, 44}};
    table.segments[40].levels = {{"TOWNMAIN72", "TOWNMAIN72", 200, 100, -46, -45, 142, 112},
                                 {"INTERIOR_INN23", "INN_AT_NIGHT", 50, 50, -14, -8, 27, 25}};
    return table;
}

PeImage image_with_loader(const std::vector<TestSegment>& segments) {
    const auto loader = build_segment_loader(0x401000, 0x402000, segments);
    return PeImage::parse(
        build_pe(0x400000, {{".text", 0x1000, 0x1000, loader.code, true}, {".data", 0x2000, 0x1000, loader.data, false}}));
}

} // namespace

TEST_CASE("SegmentTable") {
    SUBCASE("reads back what it wrote") {
        const auto table = small_table();
        const auto read = SegmentTable::parse(table.serialize());
        CHECK(read.source == table.source);
        CHECK(read.segments == table.segments);
        CHECK(read.segment(40).levels[1].objects == "INN_AT_NIGHT");
        CHECK(read.segment(5).levels.empty());
        CHECK_THROWS_AS(read.segment(SegmentTable::segment_count), FormatError);
    }
    SUBCASE("refuses files that are not whole or not its own") {
        const auto file = small_table().serialize();
        CHECK_THROWS_AS(SegmentTable::parse(std::span(file).first(file.size() - 1)), FormatError);
        auto longer = file;
        longer.push_back(std::byte{0});
        CHECK_THROWS_AS(SegmentTable::parse(longer), FormatError);
        auto other_kind = file;
        other_kind[3] = std::byte{'I'};
        CHECK_THROWS_AS(SegmentTable::parse(other_kind), FormatError);
        auto other_version = file;
        other_version[4] = std::byte{0x7F};
        CHECK_THROWS_AS(SegmentTable::parse(other_version), FormatError);
    }
    SUBCASE("refuses segments it could not hold") {
        auto crowded = small_table();
        crowded.segments[4].levels.resize(SegmentTable::max_levels + 1, crowded.segments[4].levels[0]);
        CHECK_THROWS_AS(crowded.serialize(), FormatError);
        auto short_table = small_table();
        short_table.segments.pop_back();
        CHECK_THROWS_AS(short_table.serialize(), FormatError);

        const std::string unusable_names[] = {"", "TWO WORDS", "..\\SECRET",
                                              std::string(SegmentTable::max_name_length + 1, 'A')};
        for (const auto& name : unusable_names) {
            CAPTURE(name);
            CHECK(!SegmentTable::valid_name(name));
            auto table = small_table();
            table.segments[4].levels[0].objects = name;
            CHECK_THROWS_AS(table.serialize(), FormatError);
        }
        CHECK(SegmentTable::valid_name(std::string(SegmentTable::max_name_length, 'A')));

        auto flat = small_table();
        flat.segments[4].levels[0].depth = 0;
        CHECK_THROWS_AS(flat.serialize(), FormatError);
        // Past the file's start, the segment count, four empty segments, a level count,
        // two names of six letters and five numbers lies the depth of the first level.
        auto flat_file = small_table().serialize();
        const std::size_t depth_offset = 24 + 4 + 4 + 1 + 7 + 7 + 5 * 4;
        REQUIRE(flat_file[depth_offset] == std::byte{44});
        flat_file[depth_offset] = std::byte{0};
        CHECK_THROWS_AS(SegmentTable::parse(flat_file), FormatError);
    }
}

TEST_CASE("extract_segment_table") {
    SUBCASE("runs the loader for every segment number and notes what it reads") {
        const auto table = extract_segment_table(image_with_loader(test_segments()));
        REQUIRE(table.segments.size() == SegmentTable::segment_count);
        for (std::size_t number = 0; number < table.segments.size(); ++number) {
            CAPTURE(number);
            CHECK(table.segments[number].levels.size() == (number == 4 ? 1 : number == 5 ? 2 : 0));
        }
        CHECK(table.segments[4].levels[0] == SegmentLevel{"DOJO02", "DOJO02", 150, 150, -17, -22, 33, 44});
        CHECK(table.segments[5].levels[0] == SegmentLevel{"TOWNMAIN72", "TOWNMAIN72", 200, 100, -46, -45, 142, 112});
        CHECK(table.segments[5].levels[1] == SegmentLevel{"INTERIOR_INN23", "INN_AT_NIGHT", 50, 50, -14, -8, 27, 25});
        CHECK(SegmentTable::parse(table.serialize()).segments == table.segments);
    }
    SUBCASE("fails when the executable has no such routine") {
        const auto loader = build_segment_loader(0x401000, 0x402000, test_segments());
        const auto without_code =
            PeImage::parse(build_pe(0x400000, {{".text", 0x1000, 0x1000, ByteBuilder().hex("c3").bytes, true},
                                               {".data", 0x2000, 0x1000, loader.data, false}}));
        CHECK_THROWS_WITH_AS(extract_segment_table(without_code),
                             "segment table: no routine in the executable loads the segments", FormatError);
        const auto without_text = PeImage::parse(
            build_pe(0x400000, {{".text", 0x1000, 0x1000, loader.code, true}, {".data", 0x2000, 0x1000, {}, false}}));
        CHECK_THROWS_AS(extract_segment_table(without_text), FormatError);
        CHECK_THROWS_WITH_AS(extract_segment_table(image_with_loader({{}, {}})),
                             "segment table: the loader reads no level", FormatError);
    }
    SUBCASE("says which level it cannot place") {
        const auto fails_with = [](TestSegment segment, const char* message) {
            CHECK_THROWS_WITH_AS(extract_segment_table(image_with_loader({segment})), message, FormatError);
        };
        const TestSegment town = test_segments()[1];

        auto deferred = town;
        deferred.levels[1].arguments[9] = 1;
        fails_with(deferred, "segment table: INTERIOR_INN23 is placed in a way the importer does not know");
        auto shifted = town;
        shifted.levels[0].arguments[5] = 2;
        fails_with(shifted, "segment table: TOWNMAIN72 is placed in a way the importer does not know");
        auto flat = town;
        flat.levels[0].arguments[2] = 0;
        fails_with(flat, "segment table: TOWNMAIN72 has no footprint");

        auto without_objects = town;
        without_objects.objects.pop_back();
        fails_with(without_objects, "segment table: INTERIOR_INN23 has no object file");
        auto stray_objects = town;
        stray_objects.objects[1].level = 3;
        fails_with(stray_objects, "segment table: INN_AT_NIGHT holds the objects of no level or of a level that has some");
        auto doubled_objects = town;
        doubled_objects.objects[1].level = 1;
        fails_with(doubled_objects, "segment table: INN_AT_NIGHT holds the objects of no level or of a level that has some");

        auto crowded = town;
        crowded.levels.resize(SegmentTable::max_levels + 1, town.levels[0]);
        fails_with(crowded, "segment table: too many levels in a segment");
        auto misnamed = town;
        misnamed.levels[0].name = "TOWN MAIN";
        fails_with(misnamed, "segment table: the loader names a file in a way the importer does not know");
    }
}
