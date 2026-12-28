#include "installs.h"
#include "temporary_directory.h"

#include "engine/data/save.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

using odl::data::Save;
using odl::data::SegmentTable;
using odl::formats::FormatError;
using odl::formats::SavedGame;
using odl::formats::Vec3;

namespace {

Save parsed(std::string_view json) { return Save::parse(std::as_bytes(std::span(json))); }

Save some_save() {
    Save save;
    save.steam_release = true;
    save.segment = 7;
    save.level = 2;
    save.hour = 21.25F;
    save.members = {{{1.5F, -200.125F, 3000}, 700.5F}, {{4, 5, 6}, 0}};
    save.flags = {{0, 3, 1}, {63, 255, -2}};
    return save;
}

SegmentTable two_levels() {
    SegmentTable table;
    table.segments.resize(SegmentTable::segment_count);
    auto& levels = table.segments[7].levels;
    levels.resize(3);
    levels[0] = {"first", "first", 10, 20, 0, 0, 4, 4, {}};
    levels[1] = {"second", "second", 14, 20, -1, 0, 5, 4, {}};
    levels[2] = {"over it", "over it", 14, 20, -1, 0, 5, 4, {}};
    return table;
}

SavedGame original(std::int32_t segment, Vec3 position) {
    SavedGame game;
    game.segment = segment;
    game.played = 6;
    game.clock = 3 * 86400 + 21 * 3600 + 900;
    game.flags.resize(SavedGame::segments * SavedGame::flags_per_segment);
    game.flags[7 * SavedGame::flags_per_segment + 12] = std::byte{0xFF};
    game.members.resize(2);
    game.members[1].slot = 6;
    game.members[1].position = position;
    game.members[1].heading = 1024 + 256;
    return game;
}

} // namespace

TEST_CASE("a saved game of this engine comes back from its JSON as it was") {
    const auto save = some_save();
    auto json = save.serialize();
    CHECK(parsed(json) == save);
    CHECK(Save::read(std::as_bytes(std::span(json)), {}) == save);
    CHECK(parsed(Save().serialize()) == Save());

    // One that a later program of the same version adds to.
    json.insert(json.find('{') + 1, R"("fog": [1, 2], )");
    CHECK(parsed(json) == save);
}

TEST_CASE("a saved game that this engine did not make, or of another version, is refused") {
    const auto json = some_save().serialize();
    const auto with = [&](std::string_view old, std::string_view fresh) {
        auto changed = json;
        const auto at = changed.find(old);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, old.size(), fresh);
    };
    CHECK_THROWS_WITH_AS(parsed(with(R"("version": 1)", R"("version": 2)")),
                         "saved game: version 2, and this program reads version 1", FormatError);
    for (const auto& wrong :
         {std::string(), std::string("{"), std::string("[]"), std::string("{}"), json.substr(0, json.size() / 2),
          with(R"("steam")", R"("other")"), with("21.25", "24.5"), with("21.25", "-1"), with("21.25", R"("late")"),
          with(R"("members")", R"("people")"), with("3000", "1e30"), with("3000", "null"),
          with(R"("segment": 7)", R"("segment": "7")")}) {
        CAPTURE(wrong);
        CHECK_THROWS_AS(parsed(wrong), FormatError);
    }
    auto nobody = some_save();
    nobody.members.clear();
    CHECK_THROWS_AS(parsed(nobody.serialize()), FormatError);
}

TEST_CASE("a saved game of the original becomes one of this engine") {
    const auto table = two_levels();
    auto save = Save::from_original(original(0, {500000, 0, 600000}), table);
    CHECK(!save.steam_release);
    CHECK(save.segment == 0);
    CHECK(save.level == 0);
    CHECK(save.hour == 21.25F);
    CHECK(save.members == std::vector<Save::Member>{{{500000, 0, 600000}, 256}});
    CHECK(save.flags == std::vector<Save::Flag>{{7, 12, -1}});

    // The footprint of the second and the third begins a cell before their origin, where the first ends.
    save = Save::from_original(original(7, {13.5F * 1024, -300, 21 * 1024}), table);
    CHECK(save.level == 1);
    CHECK(save.members[0].position == Vec3{3.5F * 1024, -300, 1024});
    save = Save::from_original(original(7, {14 * 1024, -300, 21 * 1024}), table);
    CHECK(save.level == 2);
    CHECK(save.members[0].position == Vec3{0, -300, 1024});

    CHECK_THROWS_AS(Save::from_original(original(7, {18 * 1024, 0, 21 * 1024}), table), FormatError);
    CHECK_THROWS_AS(Save::from_original(original(8, {}), table), FormatError);
    CHECK_THROWS_AS(Save::from_original(original(-1, {}), table), FormatError);
    CHECK_THROWS_AS(Save::from_original(original(0, {1e30F, 0, 0}), table), FormatError);
    auto without_its_member = original(0, {});
    without_its_member.played = 5;
    CHECK_THROWS_AS(Save::from_original(without_its_member, table), FormatError);
}

TEST_CASE("a file is replaced as a whole") {
    const TemporaryDirectory folder;
    const auto file = folder.path / "quick.json";
    const std::vector<std::byte> before(3, std::byte{1});
    const std::vector<std::byte> after(2, std::byte{2});
    odl::formats::replace_file(file, before);
    odl::formats::replace_file(file, after);
    CHECK(odl::formats::read_file(file) == after);
    CHECK(std::distance(std::filesystem::directory_iterator(folder.path), {}) == 1);

    // The new one cannot be written, and the old one stays.
    std::filesystem::create_directory(folder.path / "quick.json.new");
    CHECK_THROWS(odl::formats::replace_file(file, before));
    CHECK(odl::formats::read_file(file) == after);
}

RELEASE_TEST_CASE("game data: the saved games of the original become ones of this engine") {
    for (const auto& root : install_dirs<Release>()) {
        const auto table = SegmentTable::parse(
            odl::formats::read_file(imported_from(root) / SegmentTable::file_name));
        const auto folder = odl::formats::find_file_ignoring_case(root, "save");
        if (!folder) {
            continue;
        }
        constexpr bool is_steam = std::is_same_v<Release, SteamEdition>;
        for (const auto& entry : std::filesystem::directory_iterator(*folder)) {
            if (entry.path().extension() != (is_steam ? ".svg" : ".sav")) {
                continue;
            }
            const auto file = odl::formats::read_file(entry.path());
            const auto save = Save::read(file, table);
            CHECK(save.steam_release == is_steam);
            CHECK((save.level == 0) == (save.segment == 0));
            const auto flags = SavedGame::parse(file).flags;
            CHECK(save.flags.size() == flags.size() - static_cast<std::size_t>(std::ranges::count(flags, std::byte{0})));
            const auto json = save.serialize();
            CHECK(Save::read(std::as_bytes(std::span(json)), table) == save);
        }
    }
}
