#include "pe_builder.h"
#include "segment_loader_code.h"

#include "engine/data/segment_table.h"
#include "engine/formats/byte_reader.h"
#include "engine/importer/pe_image.h"
#include "engine/importer/segment_extraction.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

using odl::data::FogColour;
using odl::data::Segment;
using odl::data::SegmentArrival;
using odl::data::SegmentEncounters;
using odl::data::SegmentEntry;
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
    table.segments[0].entries = {{0, {108000, 0, 149000, 768}}, {2, {105600, 0, 121000, 295}}};
    table.segments[0].encounters = {true, 7000, 4000, 80000, 35000};
    table.segments[4].settings = SegmentSettings{false, "", 65536.0F, 2, 4096.0F, 6552.0F, 40960.0F, 82178.0F};
    table.segments[4].levels = {{"DOJO02", "DOJO02", 150, 150, -17, -22, 33, 44, {}}};
    table.segments[4].arrival = SegmentArrival{151039, -512, 154624, 256};
    table.segments[39].settings = SegmentSettings{false, "pool00.bmp", 65536.0F, 1, 1536.0F, 7192.0F, 14336.0F, 65584.0F};
    table.segments[40].settings = SegmentSettings{false, "pool00.bmp", 49152.0F, 1, 1536.0F, 7192.0F, 14336.0F, 50272.0F};
    table.segments[40].levels = {
        {"TOWNMAIN72", "TOWNMAIN72", 200, 100, -46, -45, 142, 112, {}},
        {"INTERIOR_INN23", "INN_AT_NIGHT", 50, 50, -14, -8, 27, 25,
         SegmentSettings{false, "pool00.bmp", 32768.0F, 3, 1024.0F, 7370.0F, 12384.0F, 33179.0F}}};
    table.fog_colours = {{{11, 15, 24}, {48, 108, 120}}, {{11, 15, 24}, {48, 108, 120}}, {}, {{8, 24, 28}, {8, 24, 28}}};
    table.daylight = {0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.25F, 0.5F, 0.75F, 1.0F, 1.0F, 1.0F,
                      1.0F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F, 0.75F, 0.5F, 0.25F, 0.0F, 0.0F, 0.0F};
    return table;
}

// The offset at which the files of two tables first differ.
std::size_t first_difference(const SegmentTable& a, const SegmentTable& b) {
    const auto file_a = a.serialize();
    const auto file_b = b.serialize();
    return static_cast<std::size_t>(std::mismatch(file_a.begin(), file_a.end(), file_b.begin(), file_b.end()).first -
                                    file_a.begin());
}

PeImage image_with_loader(const std::vector<TestSegment>& segments, const TestFog& fog = {},
                          bool frame_called = true) {
    const auto loader =
        build_segment_loader(0x401000, 0x402000, segments, test_terrain_settings(), {}, fog, frame_called);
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
        CHECK(read.fog_colours == table.fog_colours);
        CHECK(read.daylight == table.daylight);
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
        CHECK(read.segment(0).encounters == SegmentEncounters{true, 7000, 4000, 80000, 35000});
        CHECK(read.segment(4).encounters == SegmentEncounters{});
    }
    SUBCASE("refuses encounters that make no sense") {
        auto table = small_table();
        table.segments[5].encounters.on = true;
        CHECK_THROWS_WITH_AS(table.serialize(), "segment table: a segment has encounters and no settings", FormatError);

        table = small_table();
        auto file = table.serialize();
        // After the header: the flags, the name of the water texture and the view of segment 0.
        const std::size_t encounters_of_the_first = 28 + 1 + (1 + 7) + 21;
        REQUIRE(file[encounters_of_the_first] == std::byte{1});
        file[encounters_of_the_first] = std::byte{2};
        CHECK_THROWS_WITH_AS(SegmentTable::parse(file), "segment table: encounters that are neither on nor off",
                             FormatError);
    }
    SUBCASE("gives the arrival for an entry number") {
        const auto table = SegmentTable::parse(small_table().serialize());
        CHECK(table.segment(4).arrival == SegmentArrival{151039, -512, 154624, 256});
        CHECK(table.segment(4).arrival_by(0) == table.segment(4).arrival);
        CHECK(table.segment(4).arrival_by(200) == table.segment(4).arrival);
        CHECK(!table.segment(0).arrival);
        CHECK(table.segment(0).arrival_by(2) == SegmentArrival{105600, 0, 121000, 295});
        CHECK(!table.segment(0).arrival_by(1));
        CHECK(!table.segment(40).arrival_by(0));

        auto both = small_table();
        both.segments[0].arrival = SegmentArrival{1, 2, 3, 4};
        const auto read = SegmentTable::parse(both.serialize());
        CHECK(read.segments == both.segments);
        CHECK(read.segment(0).arrival_by(1) == SegmentArrival{1, 2, 3, 4});
        CHECK(read.segment(0).arrival_by(0) == SegmentArrival{108000, 0, 149000, 768});
    }
    SUBCASE("refuses arrivals that make no sense") {
        const auto refused = [](auto&& change, const char* message = "segment table: a segment has arrivals that make no sense") {
            auto table = small_table();
            change(table);
            CHECK_THROWS_WITH_AS(table.serialize(), message, FormatError);
        };
        CHECK(SegmentTable::valid_arrival({0, 0, 0, 1023}));
        CHECK(!SegmentTable::valid_arrival({0, 0, 0, 1024}));
        refused([](SegmentTable& table) { table.segments[4].arrival->heading = 1024; });
        refused([](SegmentTable& table) { table.segments[0].entries[1].arrival.heading = 1024; });
        refused([](SegmentTable& table) { table.segments[0].entries[1].number = 0; });
        refused([](SegmentTable& table) { std::swap(table.segments[0].entries[0], table.segments[0].entries[1]); });
        refused([](SegmentTable& table) { table.segments[0].entries.resize(256); });
        refused([](SegmentTable& table) { table.segments[5].arrival = SegmentArrival{}; },
                "segment table: a segment has arrivals and no settings");
        refused([](SegmentTable& table) { table.segments[5].entries = {{0, {}}}; },
                "segment table: a segment has arrivals and no settings");

        // A heading of 256 is the bytes 00 01; with 00 05 it is 1280, more than a full turn.
        auto turned = small_table();
        turned.segments[4].arrival->heading = 257;
        auto file = small_table().serialize();
        const auto heading = first_difference(small_table(), turned);
        REQUIRE(file[heading + 1] == std::byte{1});
        file[heading + 1] = std::byte{5};
        CHECK_THROWS_AS(SegmentTable::parse(file), FormatError);
    }
    SUBCASE("gives the settings for the level the player is on") {
        const auto table = SegmentTable::parse(small_table().serialize());
        const auto& town = table.segment(40);
        CHECK(town.settings_on(1) == *town.settings);
        CHECK(town.settings_on(2) ==
              SegmentSettings{false, "pool00.bmp", 32768.0F, 3, 1024.0F, 7370.0F, 12384.0F, 33179.0F});
        CHECK(!town.levels[0].settings);
        CHECK_THROWS_AS(town.settings_on(0), FormatError);
        CHECK_THROWS_AS(town.settings_on(3), FormatError);
        CHECK_THROWS_AS(table.segment(0).settings_on(1), FormatError);

        const auto refused = [](auto&& change, const char* message = "segment table: a level has settings that make no sense") {
            auto changed = small_table();
            change(*changed.segments[40].levels[1].settings);
            CHECK_THROWS_WITH_AS(changed.serialize(), message, FormatError);
        };
        refused([](SegmentSettings& settings) { settings.view_distance = -1.0F; });
        refused([](SegmentSettings& settings) { settings.fog_end = settings.fog_start; });
        refused([](SegmentSettings& settings) { settings.terrain = true; });
        refused([](SegmentSettings& settings) { settings.water_texture = "lava00.bmp"; });
        refused([](SegmentSettings& settings) { settings.fog_colour = 4; },
                "segment table: a segment has a fog colour that the table does not hold");

        // A level's own settings are a byte of 1 and then 21 bytes: the view distance, the
        // colour rule and the four numbers of the fog.
        auto without = small_table();
        without.segments[40].levels[1].settings.reset();
        const auto with_file = small_table().serialize();
        const auto flag = first_difference(without, small_table());
        REQUIRE(with_file[flag] == std::byte{1});
        auto file = with_file;
        file[flag] = std::byte{2};
        CHECK_THROWS_AS(SegmentTable::parse(file), FormatError);
        CHECK(with_file.size() == without.serialize().size() + 21);
    }
    SUBCASE("colours the fog by the daylight of the hour") {
        const auto table = SegmentTable::parse(small_table().serialize());
        const auto& by_day = table.fog_colours[0];
        CHECK(by_day.at(0.0F) == FogColour::Rgb{11, 15, 24});
        CHECK(by_day.at(1.0F) == FogColour::Rgb{48, 108, 120});
        // A quarter of the way from 11 to 48 is 20.25, from 15 to 108 it is 38.25.
        CHECK(by_day.at(0.25F) == FogColour::Rgb{20, 38, 48});
        CHECK(by_day.at(-1.0F) == by_day.night);
        CHECK(by_day.at(7.0F) == by_day.day);
        CHECK(table.fog_colours[3].at(0.5F) == FogColour::Rgb{8, 24, 28});

        CHECK(table.daylight_at(0.5F) == 0.0F);
        CHECK(table.daylight_at(6.0F) == 0.25F);
        CHECK(table.daylight_at(6.5F) == 0.375F);
        CHECK(table.daylight_at(12.9F) == 1.0F);
        CHECK(table.daylight_at(20.5F) == 0.125F);
        CHECK(table.daylight_at(24.0F) == table.daylight_at(0.0F));
        CHECK_THROWS_AS(table.daylight_at(24.5F), FormatError);
        CHECK_THROWS_AS(table.daylight_at(-1.0F), FormatError);

        // The last hour interpolates towards the first.
        auto bright_midnight = small_table();
        bright_midnight.daylight[0] = 1.0F;
        CHECK(bright_midnight.daylight_at(23.25F) == 0.25F);
    }
    SUBCASE("refuses fog colours and daylight that make no sense") {
        const auto refused = [](auto&& change, const char* message) {
            auto table = small_table();
            change(table);
            CHECK_THROWS_WITH_AS(table.serialize(), message, FormatError);
        };
        const char* no_colour = "segment table: a segment has a fog colour that the table does not hold";
        const char* no_sense = "segment table: fog colours or daylight that make no sense";
        refused([](SegmentTable& table) { table.fog_colours.resize(2); }, no_colour);
        refused([](SegmentTable& table) { table.segments[39].settings->fog_colour = 4; }, no_colour);
        refused([](SegmentTable& table) { table.fog_colours.resize(256); }, no_sense);
        refused([](SegmentTable& table) { table.daylight[12] = 1.5F; }, no_sense);
        refused([](SegmentTable& table) { table.daylight[3] = -0.25F; }, no_sense);
        refused([](SegmentTable& table) { table.daylight[3] = std::numeric_limits<float>::quiet_NaN(); }, no_sense);
        auto full = small_table();
        full.fog_colours.resize(255);
        CHECK(SegmentTable::parse(full.serialize()).fog_colours.size() == 255);

        // The file ends with the daylight of the last hour, which is 0: four zero bytes.
        auto file = small_table().serialize();
        file[file.size() - 1] = std::byte{0x40};
        CHECK_THROWS_WITH_AS(SegmentTable::parse(file), no_sense, FormatError);
        // Before the 24 numbers of the daylight lie the four colour rules of six bytes each
        // and, before those, their count.
        file = small_table().serialize();
        const std::size_t rule_count = file.size() - 4 * 24 - 6 * 4 - 1;
        REQUIRE(file[rule_count] == std::byte{4});
        file[rule_count] = std::byte{3};
        CHECK_THROWS_AS(SegmentTable::parse(file), FormatError);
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
        for (const int unknown_kind : {2, 4, 6, 8, 0x83}) {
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
        CHECK(table.segments[4].levels[0] == SegmentLevel{"DOJO02", "DOJO02", 150, 150, -17, -22, 33, 44, {}});
        CHECK(table.segments[5].levels[0] ==
              SegmentLevel{"TOWNMAIN72", "TOWNMAIN72", 200, 100, -46, -45, 142, 112, {}});
        CHECK(table.segments[5].levels[1] ==
              SegmentLevel{"INTERIOR_INN23", "INN_AT_NIGHT", 50, 50, -14, -8, 27, 25,
                           SegmentSettings{false, "pool00.bmp", 32768.0F, 3, 1024.0F, 7370.0F, 12384.0F, 33179.0F}});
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
    SUBCASE("takes the random encounters of a segment from what the loader stores last") {
        const auto table = extract_segment_table(image_with_loader(test_segments()));
        for (std::size_t number = 0; number < table.segments.size(); ++number) {
            CAPTURE(number);
            const auto& encounters = table.segments[number].encounters;
            if (number < first_test_segment) {
                CHECK(encounters == SegmentEncounters{true, 7000, 4000, 80000, 35000});
            } else if (number == 5) {
                CHECK(encounters == SegmentEncounters{true, 3000, 2000, 50000, 12000});
            } else if (number < first_test_segment + test_segments().size()) {
                CHECK(encounters == SegmentEncounters{false, 9000, 6000, 200000, 25000});
            } else {
                CHECK(encounters == SegmentEncounters{});
            }
        }
    }
    SUBCASE("runs the arrival routine for every segment and entry number") {
        const auto table = extract_segment_table(image_with_loader(test_segments()));
        CHECK(!table.segments[0].arrival);
        CHECK(table.segments[0].entries ==
              std::vector<SegmentEntry>{{0, {108000, 0, 149000, 768}}, {2, {105600, 0, 121000, 295}}});
        for (const std::size_t number : {1, 2, 3}) {
            CAPTURE(number);
            CHECK(table.segments[number].arrival == SegmentArrival{4096, 0, 8192, 0});
            CHECK(table.segments[number].entries.empty());
        }
        // 2560.5 before and 1024.25 past the origin at 150 cells, which is 153600.
        CHECK(table.segments[4].arrival == SegmentArrival{151039, 512, 154624, 256});
        // From the second level, at 50 cells. Fractions are truncated towards zero.
        CHECK(table.segments[5].arrival == SegmentArrival{52700, -64, 50499, 0});
        CHECK(table.segments[5].entries.empty());
        // Settings, yet neither terrain nor levels.
        REQUIRE(table.segments[6].settings);
        CHECK(!table.segments[6].arrival);

        // A level segment whose case sets nothing has no arrival.
        auto segments = test_segments();
        segments[1].arrival.reset();
        const auto partly = extract_segment_table(image_with_loader(segments));
        CHECK(partly.segments[4].arrival == table.segments[4].arrival);
        CHECK(!partly.segments[5].arrival);
    }
    SUBCASE("runs the frame routine for every level and notes the settings it changes") {
        const SegmentSettings town{false, "pool00.bmp", 49152.0F, 1, 1536.0F, 7192.0F, 14336.0F, 50272.0F};
        const SegmentSettings indoors{false, "pool00.bmp", 32768.0F, 3, 1024.0F, 7370.0F, 12384.0F, 33179.0F};
        const auto table = extract_segment_table(image_with_loader(test_segments()));
        CHECK(!table.segments[4].levels[0].settings);
        CHECK(!table.segments[5].levels[0].settings);
        CHECK(table.segments[5].levels[1].settings == indoors);
        CHECK(table.segments[5].settings_on(1) == town);
        CHECK(table.segments[5].settings_on(2) == indoors);
        CHECK(SegmentTable::parse(table.serialize()).segments == table.segments);

        const auto with = [](auto&& change) {
            auto segments = test_segments();
            change(*segments[1].level_settings);
            return extract_segment_table(image_with_loader(segments)).segments[5];
        };
        const auto everywhere = with([](TestLevelSettings& settings) { settings.from_level = 1; });
        CHECK(everywhere.levels[0].settings == indoors);
        CHECK(everywhere.levels[1].settings == indoors);
        const auto nowhere = with([](TestLevelSettings& settings) { settings.from_level = 3; });
        CHECK(!nowhere.levels[1].settings);

        // Settings that the frame routine does not set keep the segment's values.
        const auto farther = with([](TestLevelSettings& settings) {
            settings.view_distances = {131072.0F, 131072.0F};
            settings.fog_colour.reset();
            settings.fog.clear();
        });
        CHECK(farther.levels[1].settings ==
              SegmentSettings{false, "pool00.bmp", 131072.0F, 1, 1536.0F, 7192.0F, 14336.0F, 50272.0F});
        const auto same = with([](TestLevelSettings& settings) {
            settings.view_distances = {49152.0F};
            settings.fog_colour = 1;
            settings.fog = {{1536.0F, 7192.0F, 14336.0F, 50272.0F, 1.0F}};
        });
        CHECK(!same.levels[1].settings);

        const auto through_the_fog_routine = with([](TestLevelSettings& settings) { settings.fog_opacity = 255; });
        CHECK(through_the_fog_routine.levels[1].settings == indoors);
    }
    SUBCASE("says which level it cannot change the settings on") {
        const auto fails_with = [](auto&& change, const std::string& reason) {
            auto segments = test_segments();
            change(*segments[1].level_settings);
            const auto message = "segment table: segment 5 changes its settings on level 2 in a way the importer "
                                 "does not know (" + reason + ")";
            CHECK_THROWS_WITH_AS(extract_segment_table(image_with_loader(segments)), message.c_str(), FormatError);
        };
        fails_with([](TestLevelSettings& settings) { settings.view_distances = {32768.0F, 65536.0F}; },
                   "it sets two view distances");
        fails_with([](TestLevelSettings& settings) { settings.view_distances = {0.0F}; },
                   "it sets a view distance or a fog that makes no sense");
        fails_with([](TestLevelSettings& settings) { settings.fog[0][1] = settings.fog[0][0]; },
                   "it sets a view distance or a fog that makes no sense");
        fails_with([](TestLevelSettings& settings) { settings.fog[0][4] = 0.5F; },
                   "it sets a fog whose fifth number is not 1");
        fails_with([](TestLevelSettings& settings) { settings.fog.push_back(settings.fog[0]); },
                   "it sets the fog more than once");
        fails_with([](TestLevelSettings& settings) { settings.fog_colour = 255; },
                   "it sets a colour rule the importer cannot hold");
        fails_with([](TestLevelSettings& settings) { settings.fog_opacity = 170; }, "it sets a fog that is not opaque");

        CHECK_THROWS_WITH_AS(extract_segment_table(image_with_loader(test_segments(), {}, false)),
                             "segment table: no routine changes the settings by level in a way the importer knows",
                             FormatError);
    }
    SUBCASE("runs the colour routine for every rule and the daylight routine for every hour") {
        const auto table = extract_segment_table(image_with_loader(test_segments()));
        CHECK(table.fog_colours == std::vector<FogColour>{{{11, 15, 24}, {48, 108, 120}},
                                                          {{11, 15, 24}, {48, 108, 120}},
                                                          {},
                                                          {{30, 20, 10}, {30, 20, 10}}});
        CHECK(table.daylight == TestFog{}.daylight);
        const auto read = SegmentTable::parse(table.serialize());
        CHECK(read.fog_colours == table.fog_colours);
        CHECK(read.daylight == table.daylight);

        TestFog five_rules;
        five_rules.colours = {{0, 0, 0, 255, 255, 255}, {0, 0, 0, 0, 0, 0}, {1, 2, 3, 1, 2, 3}, {0, 0, 0, 0, 0, 0},
                              {0, 0, 0, 0, 0, 0}};
        five_rules.daylight.fill(0.5F);
        const auto trimmed = extract_segment_table(image_with_loader(test_segments(), five_rules));
        // The test segments use rules 0 to 2, and one of their levels uses rule 3. The fifth rule is black, as is a
        // number without a rule.
        CHECK(trimmed.fog_colours ==
              std::vector<FogColour>{{{0, 0, 0}, {255, 255, 255}}, {}, {{1, 2, 3}, {1, 2, 3}}, {}});
        CHECK(trimmed.daylight[23] == 0.5F);

        // The table is cut off before a black rule that no segment uses.
        auto one_segment = test_segments();
        one_segment.resize(1);
        one_segment[0].settings->fog_colour = 0;
        TestFog two_rules;
        two_rules.colours = {{5, 6, 7, 50, 60, 70}, {0, 0, 0, 0, 0, 0}};
        const auto shortest = extract_segment_table(image_with_loader(one_segment, two_rules));
        CHECK(shortest.fog_colours == std::vector<FogColour>{{{5, 6, 7}, {50, 60, 70}}});
    }
    SUBCASE("says how it cannot colour the fog") {
        const auto fails_with = [](const TestFog& fog, const std::string& message) {
            CHECK_THROWS_WITH_AS(extract_segment_table(image_with_loader(test_segments(), fog)), message.c_str(),
                                 FormatError);
        };
        const std::string unknown_loader = "segment table: the loader does not colour the fog in a way the importer knows";
        const auto unknown = [](const std::string& reason) {
            return "segment table: the fog is not coloured in a way the importer knows (" + reason + ")";
        };
        TestFog fog;
        fog.rule_kept_in_a_global = false;
        fails_with(fog, unknown_loader);
        fog = {};
        fog.called = false;
        fails_with(fog, unknown_loader);
        fog = {};
        fog.render_state = 7;
        fails_with(fog, unknown("the colour routine sets something else than the colour of the fog"));
        fog = {};
        fog.daylight[12] = 1.5F;
        fails_with(fog, unknown("the daylight of an hour is not between 0 and 1"));
        // The colour routine is run with the hour at 0 before the daylight routine is known.
        fog = {};
        fog.daylight[0] = std::numeric_limits<float>::quiet_NaN();
        fails_with(fog, unknown("x86: a number that is too large for an integer"));
        fog = {};
        fog.daylight[1] = std::numeric_limits<float>::quiet_NaN();
        fails_with(fog, unknown("the daylight of an hour is not between 0 and 1"));
        fog = {};
        fog.colours = {{1, 2, 3, 1, 2, 3}, {4, 5, 6, 4, 5, 6}, {7, 8, 9, 7, 8, 9}};
        fails_with(fog, unknown("the daylight changes no colour"));
    }
    SUBCASE("says which segment it cannot place the player in") {
        const auto fails_with = [](std::size_t index, const TestArrival& arrival, const std::string& reason) {
            auto segments = test_segments();
            segments[index].arrival = arrival;
            const auto message = "segment table: segment " + std::to_string(first_test_segment + index) +
                                 " places the player in a way the importer does not know (" + reason + ")";
            CHECK_THROWS_WITH_AS(extract_segment_table(image_with_loader(segments)), message.c_str(), FormatError);
        };
        // The first segment has one level, and the levels are mapped 0x01000000 apart from 0x90000000.
        fails_with(0, {{0.0F, 0.0F, 0.0F}, 2, 0}, "x86: read of memory that is not there, at 92002ff8");
        fails_with(1, {{0.0F, 0.0F, 0.0F}, 3, 0}, "x86: read of memory that is not there, at 93002ff8");
        fails_with(1, {{0.0F, 0.0F, 0.0F}, 2, 1024}, "it sets a heading of more than a full turn");
        fails_with(0, {{std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F}, 1, 0},
                   "x86: a number that is too large for an integer");

        const auto with_terrain = [](const TestTerrainArrivals& arrivals) {
            const auto loader = build_segment_loader(0x401000, 0x402000, test_segments(), test_terrain_settings(), arrivals);
            return PeImage::parse(build_pe(
                0x400000, {{".text", 0x1000, 0x1000, loader.code, true}, {".data", 0x2000, 0x1000, loader.data, false}}));
        };
        const char* unknown_code = "segment table: the loader does not place the player in a way the importer knows";
        TestTerrainArrivals never_called;
        never_called.called = false;
        CHECK_THROWS_WITH_AS(extract_segment_table(with_terrain(never_called)), unknown_code, FormatError);
        TestTerrainArrivals turned_too_far;
        turned_too_far.entries[2]->heading = 5000;
        CHECK_THROWS_WITH_AS(extract_segment_table(with_terrain(turned_too_far)),
                             "segment table: segment 0 places the player in a way the importer does not know "
                             "(it sets a heading of more than a full turn)",
                             FormatError);
        // Without a heading that is ever set, the importer cannot tell which global holds it.
        TestTerrainArrivals facing_one_way;
        for (auto& entry : facing_one_way.entries) {
            if (entry) {
                entry->heading = 0;
            }
        }
        auto segments = test_segments();
        segments[0].arrival->heading = 0;
        const auto loader = build_segment_loader(0x401000, 0x402000, segments, test_terrain_settings(), facing_one_way);
        const auto image = PeImage::parse(build_pe(
            0x400000, {{".text", 0x1000, 0x1000, loader.code, true}, {".data", 0x2000, 0x1000, loader.data, false}}));
        CHECK_THROWS_WITH_AS(extract_segment_table(image), unknown_code, FormatError);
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
        // 0xFF is the last rule number that the colour routine is run with. It stands for all numbers without a rule.
        settings = {};
        settings.fog_colour = 0xFF;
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
