#include "pe_builder.h"
#include "segment_loader_code.h"

#include "odl/data/segment_table.h"
#include "odl/formats/byte_reader.h"
#include "odl/importer/pe_image.h"
#include "odl/importer/segment_extraction.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

using odl::data::Segment;
using odl::data::SegmentLevel;
using odl::data::SegmentSettings;
using odl::data::SegmentTable;
using odl::formats::FormatError;
using odl::importer::extract_segment_table;
using odl::importer::PeImage;

namespace {

SegmentTable small_table() {
    SegmentTable table;
    table.source = {1234, 0xFEEDFACECAFEBEEFULL};
    table.segments.resize(SegmentTable::segment_count);
    table.segments[0].settings = SegmentSettings{true, "sky.bmp", 71680.0F, 0, 2560.0F, 6540.0F, 25600.0F, 65400.0F};
    table.segments[4].settings = SegmentSettings{false, "", 65536.0F, 2, 4096.0F, 6552.0F, 40960.0F, 82178.0F};
    table.segments[4].levels = {{"DOJO02", "DOJO02", 150, 150, -17, -22, 33, 44}};
    table.segments[39].settings = SegmentSettings{false, "pool00.bmp", 65536.0F, 1, 1536.0F, 7192.0F, 14336.0F, 65584.0F};
    table.segments[40].settings = SegmentSettings{false, "pool00.bmp", 49152.0F, 1, 1536.0F, 7192.0F, 14336.0F, 50272.0F};
    table.segments[40].levels = {{"TOWNMAIN72", "TOWNMAIN72", 200, 100, -46, -45, 142, 112},
                                 {"INTERIOR_INN23", "INN_AT_NIGHT", 50, 50, -14, -8, 27, 25}};
    return table;
}

// Where the files of two tables first differ.
std::size_t first_difference(const SegmentTable& a, const SegmentTable& b) {
    const auto file_a = a.serialize();
    const auto file_b = b.serialize();
    return static_cast<std::size_t>(std::mismatch(file_a.begin(), file_a.end(), file_b.begin(), file_b.end()).first -
                                    file_a.begin());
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
        CHECK(!read.segment(5).settings);
        REQUIRE(read.segment(0).settings);
        CHECK(read.segment(0).settings->terrain);
        CHECK(read.segment(0).settings->water_texture == "sky.bmp");
        REQUIRE(read.segment(4).settings);
        CHECK(read.segment(4).settings->water_texture.empty());
        CHECK(read.segment(39).levels.empty());
        CHECK(read.segment(39).settings->device_fog_end == 65584.0F);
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

        // The first segment's kind follows the file's start and the segment count.
        const std::size_t first_kind = 24 + 4;
        REQUIRE(file[first_kind] == std::byte{3});
        for (const int unknown_kind : {2, 4, 0x83}) {
            auto other_segment = file;
            other_segment[first_kind] = static_cast<std::byte>(unknown_kind);
            CHECK_THROWS_AS(SegmentTable::parse(other_segment), FormatError);
        }
    }
    SUBCASE("refuses settings that make no sense") {
        const auto refused = [](auto&& change) {
            auto table = small_table();
            change(*table.segments[40].settings);
            CHECK(!SegmentTable::valid_settings(*table.segments[40].settings));
            CHECK_THROWS_AS(table.serialize(), FormatError);
        };
        CHECK(SegmentTable::valid_settings(*small_table().segments[40].settings));
        refused([](SegmentSettings& settings) { settings.view_distance = 0.0F; });
        refused([](SegmentSettings& settings) { settings.view_distance = std::numeric_limits<float>::infinity(); });
        refused([](SegmentSettings& settings) { settings.fog_end = settings.fog_start; });
        refused([](SegmentSettings& settings) { settings.fog_start = -1.0F; });
        refused([](SegmentSettings& settings) { settings.device_fog_start = settings.device_fog_end + 1.0F; });
        refused([](SegmentSettings& settings) { settings.device_fog_end = std::numeric_limits<float>::quiet_NaN(); });
        for (const char* name : {"pool00", "pool 00.bmp", "..\\pool.bmp", "pool.00.bmp", ".bmp", "pool."}) {
            CAPTURE(name);
            CHECK(!SegmentTable::valid_texture_name(name));
            refused([name](SegmentSettings& settings) { settings.water_texture = name; });
        }
        CHECK(!SegmentTable::valid_texture_name(std::string(SegmentTable::max_name_length - 3, 'A') + ".bmp"));
        CHECK(SegmentTable::valid_texture_name(std::string(SegmentTable::max_name_length - 4, 'A') + ".bmp"));

        auto without_settings = small_table();
        without_settings.segments[4].settings.reset();
        CHECK_THROWS_WITH_AS(without_settings.serialize(), "segment table: a segment has levels and no settings",
                             FormatError);
        auto terrain_with_levels = small_table();
        terrain_with_levels.segments[4].settings->terrain = true;
        CHECK_THROWS_WITH_AS(terrain_with_levels.serialize(), "segment table: a segment has both terrain and levels",
                             FormatError);

        // 71680 and 71681 differ in the first byte of the number.
        auto farther = small_table();
        farther.segments[0].settings->view_distance = 71681.0F;
        const auto view_distance = first_difference(small_table(), farther);
        auto file = small_table().serialize();
        const std::array<std::byte, 4> not_a_number{std::byte{0x00}, std::byte{0x00}, std::byte{0xC0}, std::byte{0x7F}};
        std::copy(not_a_number.begin(), not_a_number.end(), file.begin() + static_cast<std::ptrdiff_t>(view_distance));
        CHECK_THROWS_AS(SegmentTable::parse(file), FormatError);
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
        auto deeper = small_table();
        deeper.segments[4].levels[0].depth = 45;
        auto flat_file = small_table().serialize();
        const auto depth_offset = first_difference(small_table(), deeper);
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

        const SegmentSettings terrain{true, "sky.bmp", 71680.0F, 0, 2560.0F, 6540.0F, 25600.0F, 65400.0F};
        const SegmentSettings plain{false, "", 65536.0F, 2, 4096.0F, 6552.0F, 40960.0F, 82178.0F};
        for (std::size_t number = 0; number < table.segments.size(); ++number) {
            CAPTURE(number);
            const auto& settings = table.segments[number].settings;
            if (number < first_test_segment) {
                CHECK(settings == terrain);
            } else if (number == 5) {
                CHECK(settings == SegmentSettings{false, "pool00.bmp", 49152.0F, 1, 1536.0F, 7192.0F, 14336.0F, 50272.0F});
            } else if (number < first_test_segment + test_segments().size()) {
                CHECK(settings == plain);
            } else {
                CHECK(!settings);
            }
        }
    }
    SUBCASE("says which segment it cannot set up") {
        const auto fails_with = [](const TestSettings& settings, const char* message) {
            auto segment = test_segments()[0];
            segment.settings = settings;
            CHECK_THROWS_WITH_AS(extract_segment_table(image_with_loader({segment})), message, FormatError);
        };
        const char* unknown = "segment table: segment 4 is set up in a way the importer does not know";
        TestSettings settings;
        settings.view_distance.reset();
        fails_with(settings, unknown);
        settings = {};
        settings.fog_opacity = 128;
        fails_with(settings, unknown);
        settings = {};
        settings.fog[4] = 0.5F;
        fails_with(settings, unknown);
        settings = {};
        settings.fog[1] = settings.fog[0];
        fails_with(settings, unknown);
        settings = {};
        settings.fog_colour = 0x100;
        fails_with(settings, unknown);
        settings = {};
        settings.water = static_cast<std::uint32_t>(test_water_textures.size());
        fails_with(settings, "segment table: the loader names a water texture in a way the importer does not know");
        settings.water = 0x40000000;
        fails_with(settings, "segment table: the loader picks a water texture that cannot exist");

        auto without_settings = test_segments()[0];
        without_settings.settings.reset();
        CHECK_THROWS_WITH_AS(extract_segment_table(image_with_loader({without_settings})),
                             "segment table: segment 4 has levels and no settings", FormatError);

        auto misty = test_terrain_settings();
        misty.fog[2] = misty.fog[3];
        const auto loader = build_segment_loader(0x401000, 0x402000, test_segments(), misty);
        const auto image = PeImage::parse(build_pe(
            0x400000, {{".text", 0x1000, 0x1000, loader.code, true}, {".data", 0x2000, 0x1000, loader.data, false}}));
        CHECK_THROWS_WITH_AS(extract_segment_table(image),
                             "segment table: segment 0 is set up in a way the importer does not know", FormatError);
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
