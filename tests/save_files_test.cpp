#include "temporary_directory.h"

#include "engine/data/character_id.h"
#include "engine/data/save_files.h"
#include "engine/formats/io.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl::data;
using odl::formats::Image;

namespace {

constexpr std::string_view alma = "0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3";
constexpr std::string_view brom = "5c2d7e90-1b3a-4c6f-8d21-7e9f0a4b6c85";

SaveSlot quick(std::string_view id) { return {std::string(id)}; }
SaveSlot autosave(std::string_view id) { return {std::string(id), SaveSlot::Kind::Autosave}; }
SaveSlot numbered(std::string_view id, std::uint32_t number) {
    return {std::string(id), SaveSlot::Kind::Numbered, number};
}

Save save_of(std::string_view id, std::string_view player, std::int32_t level, std::string_view name = "") {
    Save save;
    save.name = name;
    save.segment = 7;
    save.level = 2;
    save.day = 3;
    save.hour = 21.25F;
    auto& character = save.players.front().character.emplace();
    character.id = id;
    character.name = player;
    character.level = level;
    save.segments.resize(2);
    return save;
}

Image picture(std::uint8_t shade) {
    Image image{5, 4, false, std::vector<std::byte>(5 * 4 * 4, std::byte{shade})};
    for (std::size_t alpha = 3; alpha < image.rgba.size(); alpha += 4) {
        image.rgba[alpha] = std::byte{255};
    }
    return image;
}

void put(const std::filesystem::path& file, std::string_view text) {
    std::filesystem::create_directories(file.parent_path());
    odl::formats::write_file(file, std::as_bytes(std::span(text)));
}

void set_age(const std::filesystem::path& file, std::chrono::hours age) {
    std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now() - age);
}

Save read(const std::filesystem::path& file) { return Save::parse(odl::formats::read_file(file)); }

std::map<std::filesystem::path, std::vector<std::byte>> files_below(const std::filesystem::path& folder) {
    std::map<std::filesystem::path, std::vector<std::byte>> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (entry.is_regular_file()) {
            files[entry.path().lexically_relative(folder)] = odl::formats::read_file(entry.path());
        }
    }
    return files;
}

void no_damage(const std::string& message) { FAIL_CHECK(message); }

std::vector<SaveSlot> slots(const std::vector<SaveSummary>& saves) {
    std::vector<SaveSlot> slots;
    for (const auto& save : saves) {
        slots.push_back(save.slot);
    }
    return slots;
}

} // namespace

TEST_CASE("a saved game comes back from its files, and the list shows what it is") {
    const TemporaryDirectory folder;
    CHECK(saves_in(folder.path / "none", no_damage).empty());
    CHECK(saves_of(folder.path, "", no_damage).empty());

    const auto before = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    auto save = save_of(alma, "Alma", 4, "By the gate");
    save.players.push_back({{}, 0, Character()});
    save.players.back().character->name = "Brom";
    save.players.back().character->level = 2;
    write_save(folder.path, numbered(alma, 12), save, picture(40));

    const auto file = folder.path / alma / "12.json";
    CHECK(save_file(folder.path, numbered(alma, 12)) == file);
    const auto saves = saves_of(folder.path, alma, no_damage);
    REQUIRE(saves.size() == 1);
    const auto saved_at = saves[0].saved_at;
    CHECK(saved_at >= before);
    CHECK(saved_at <= std::chrono::system_clock::now());
    CHECK(saves[0] == SaveSummary{numbered(alma, 12), "By the gate", saved_at, 3, 21.25F, 7,
                                  {{"Alma", 4}, {"Brom", 2}}});
    save.saved_at = saved_at;
    CHECK(read(file) == save);
    CHECK(screenshot_of(folder.path, numbered(alma, 12)) == picture(40));
    CHECK(screenshot_of(folder.path, quick(alma)) == std::nullopt);

    // A game saved over it without a screenshot does not keep the old one.
    write_save(folder.path, numbered(alma, 12), save, std::nullopt);
    CHECK(screenshot_of(folder.path, numbered(alma, 12)) == std::nullopt);
    CHECK(files_below(folder.path).size() == 1);
}

TEST_CASE("the saved games of all characters are listed, the newest first") {
    const TemporaryDirectory folder;
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const auto put_saved = [&](const SaveSlot& slot, int hours_ago) {
        auto save = save_of(slot.character_id, "Alma", 1);
        save.saved_at = now - std::chrono::hours(hours_ago);
        put(save_file(folder.path, slot), save.serialize());
    };
    put_saved(numbered(alma, 0), 3);
    put_saved(numbered(brom, 0), 2);
    put_saved(numbered(alma, 1), 1);
    put_saved(quick(alma), 4);
    put_saved(autosave(alma), 5);
    CHECK(slots(saves_in(folder.path, no_damage)) ==
          std::vector{numbered(alma, 1), numbered(brom, 0), numbered(alma, 0), quick(alma), autosave(alma)});
    CHECK(slots(saves_of(folder.path, alma, no_damage)) ==
          std::vector{numbered(alma, 1), numbered(alma, 0), quick(alma), autosave(alma)});
    CHECK(save_file(folder.path, autosave(alma)) == folder.path / alma / "autosave.json");
}

TEST_CASE("a quick save from before saved games had a name, a time and a day is listed by the time of its file") {
    const TemporaryDirectory folder;
    put(folder.path / alma / "quick.json",
        R"({"version": 2, "release": "collectors", "segment": 4, "level": 1, "hour": 9.5, "players": [
            {"position": {"x": 1, "y": 2, "z": 3}, "heading": 0, "character": {"id": ")" + std::string(alma) +
            R"(", "name": "Alma", "race": 0, "woman": true, "classes": [1, 0, 0, 0, 0], "heraldries": [],
            "attributes": [10, 10, 10, 10, 10, 10], "skills": [], "level": 6, "experience": 0, "points": 0,
            "attribute_points": 0, "hit_points": 20, "mana": 0, "gold": 0, "carried": [], "quests": [], "acquaintances": []}}],
            "flags": []})");
    set_age(folder.path / alma / "quick.json", std::chrono::hours(5));
    const auto saves = saves_in(folder.path, no_damage);
    REQUIRE(saves.size() == 1);
    CHECK(saves[0] == SaveSummary{quick(alma), "", saves[0].saved_at, 1, 9.5F, 4, {{"Alma", 6}}});
    const auto age = std::chrono::system_clock::now() - saves[0].saved_at;
    CHECK(age > std::chrono::minutes(299));
    CHECK(age < std::chrono::minutes(301));
    CHECK(screenshot_of(folder.path, quick(alma)) == std::nullopt);
}

TEST_CASE("the list does not read what became of the segments, unless the file has them before the rest") {
    const TemporaryDirectory folder;
    const auto json = save_of(alma, "Alma", 4).serialize();
    const auto segments = json.find("\n  \"segments\":");
    REQUIRE(segments != std::string::npos);
    put(save_file(folder.path, numbered(alma, 1)), json.substr(0, segments) + "\n  \"segments\": [");
    put(save_file(folder.path, numbered(alma, 2)),
        "{" + json.substr(segments, json.rfind("\n}") - segments) + "," + json.substr(1, segments - 2) + "\n}\n");
    CHECK(read(save_file(folder.path, numbered(alma, 2))) == save_of(alma, "Alma", 4));
    CHECK(saves_in(folder.path, no_damage).size() == 2);
}

TEST_CASE("a damaged or foreign file among the saved games leaves the others listed") {
    const TemporaryDirectory folder;
    write_save(folder.path, quick(alma), save_of(alma, "Alma", 4), picture(40));
    write_save(folder.path, numbered(brom, 3), save_of(brom, "Brom", 2), picture(50));

    const auto json = save_of(alma, "Alma", 4).serialize();
    put(folder.path / alma / "1.json", "");
    put(folder.path / alma / "2.json", json.substr(0, json.size() / 3));
    put(folder.path / alma / "3.json", "GIF89a \xFF\xFE\n\n");
    put(folder.path / alma / "4.json", "[]");
    auto nobody = save_of(alma, "Alma", 4);
    nobody.players.front().character.reset();
    put(folder.path / alma / "5.json", nobody.serialize());
    std::vector<std::string> damaged;
    const auto note = [&](const std::string& message) { damaged.push_back(message); };
    const std::vector both{numbered(brom, 3), quick(alma)};
    const auto saves = slots(saves_in(folder.path, note));
    CHECK(std::ranges::is_permutation(saves, both));
    CHECK(damaged.size() == 5);

    // None of these has the name of a saved game.
    for (const auto* name : {"07.json", "+7.json", "-7.json", "7.JSON", "7.json.new", "7 .json", "99999999999.json",
                             "other.json", "Autosave.json", "autosave.txt"}) {
        put(folder.path / alma / name, json);
    }
    put(folder.path / "other" / "quick.json", json);
    put(folder.path / "quick.json", json);
    std::filesystem::create_directories(folder.path / alma / "8.json");
    damaged.clear();
    CHECK(saves_in(folder.path, note).size() == 2);
    CHECK(damaged.size() == 5);

    put(folder.path / alma / "quick.bmp", "BM and then nothing of a picture");
    CHECK(screenshot_of(folder.path, quick(alma)) == std::nullopt);
}

TEST_CASE("a slot has a saved game also when its file cannot be read") {
    const TemporaryDirectory folder;
    write_save(folder.path, quick(alma), save_of(alma, "Alma", 4), std::nullopt);
    put(folder.path / alma / "3.json", "nothing of a saved game");
    CHECK(has_save(folder.path, quick(alma)));
    CHECK(has_save(folder.path, numbered(alma, 3)));
    CHECK(!has_save(folder.path, numbered(alma, 4)));
    CHECK(!has_save(folder.path, quick(brom)));
    CHECK(!has_save(folder.path, quick("")));
}

TEST_CASE("the number of a new saved game is above all that there are, also those that cannot be read") {
    const TemporaryDirectory folder;
    CHECK(next_slot(folder.path / "none", alma) == numbered(alma, 1));
    write_save(folder.path, quick(alma), save_of(alma, "Alma", 4), std::nullopt);
    write_save(folder.path, autosave(alma), save_of(alma, "Alma", 4), std::nullopt);
    write_save(folder.path, numbered(alma, 3), save_of(alma, "Alma", 4), std::nullopt);
    CHECK(next_slot(folder.path, alma) == numbered(alma, 4));
    put(folder.path / brom / "11.json", "nothing of a saved game");
    put(folder.path / brom / "012.json", "no number of a slot");
    put(folder.path / "other" / "20.json", "");
    CHECK(next_slot(folder.path, alma) == numbered(alma, 12));
    CHECK(next_slot(folder.path, "") == numbered("", 12));
    // Above the highest number it begins anew, at the first one that is free.
    put(folder.path / alma / "4294967295.json", "");
    put(folder.path / alma / "0.json", "");
    CHECK(next_slot(folder.path, alma) == numbered(alma, 1));
}

TEST_CASE("a saved game that cannot be written leaves the old one as it was") {
    const TemporaryDirectory folder;
    write_save(folder.path, quick(alma), save_of(alma, "Alma", 4), picture(40));
    const auto before = files_below(folder.path);
    std::filesystem::create_directory(folder.path / alma / "quick.json.new");
    CHECK_THROWS(write_save(folder.path, quick(alma), save_of(alma, "Alma", 5), picture(50)));
    CHECK(files_below(folder.path) == before);

    std::filesystem::remove(folder.path / alma / "quick.json.new");
    std::filesystem::create_directory(folder.path / alma / "quick.bmp.new");
    write_save(folder.path, quick(alma), save_of(alma, "Alma", 5), picture(50));
    CHECK(saves_in(folder.path, no_damage).at(0).players.at(0).level == 5);
    CHECK(screenshot_of(folder.path, quick(alma)) == std::nullopt);
}

TEST_CASE("deleting a saved game removes its files and no other") {
    const TemporaryDirectory folder;
    for (const auto& slot : {quick(alma), autosave(alma), numbered(alma, 1), numbered(alma, 11), numbered(brom, 1)}) {
        write_save(folder.path, slot, save_of(slot.character_id, "Alma", 4), picture(40));
    }
    put(folder.path / alma / "1.txt", "notes of the player");
    auto files = files_below(folder.path);
    delete_save(folder.path, numbered(alma, 1));
    CHECK(files.erase(std::filesystem::path(alma) / "1.json") == 1);
    CHECK(files.erase(std::filesystem::path(alma) / "1.bmp") == 1);
    CHECK(files_below(folder.path) == files);
    delete_save(folder.path, numbered(alma, 1));
    CHECK(files_below(folder.path) == files);
}

TEST_CASE("neither the name of a saved game nor a wrong id leads out of the folder of its character") {
    const TemporaryDirectory folder;
    const auto saves = folder.path / "saves";
    const std::string name = "../../\"C:\\x\"/quick.json\n  \"segments\": [\t%s \xC3\x86";
    write_save(saves, numbered(alma, 1), save_of(alma, name, 4, name), picture(40));
    const auto files = files_below(folder.path);
    CHECK(files.size() == 2);
    CHECK(files.contains(std::filesystem::path("saves") / alma / "1.json"));
    CHECK(files.contains(std::filesystem::path("saves") / alma / "1.bmp"));
    const auto listed = saves_in(saves, no_damage);
    REQUIRE(listed.size() == 1);
    CHECK(listed[0].name == name);
    CHECK(listed[0].players[0].name == name);

    for (const auto* id : {"", ".", "..", "../saves", "/", "0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3/."}) {
        CAPTURE(id);
        CHECK_THROWS_AS(save_file(saves, numbered(id, 1)), std::invalid_argument);
        CHECK_THROWS_AS(delete_save(saves, numbered(id, 1)), std::invalid_argument);
        CHECK_THROWS_AS(write_save(saves, numbered(id, 1), save_of(alma, "Alma", 4), std::nullopt),
                        std::invalid_argument);
        CHECK_THROWS_AS(screenshot_of(saves, numbered(id, 1)), std::invalid_argument);
        CHECK(saves_of(saves, id, no_damage).empty());
    }
    CHECK(files_below(folder.path) == files);
}
