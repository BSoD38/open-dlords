#include "byte_builder.h"
#include "temporary_directory.h"

#include "engine/data/settings.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/configuration.h"
#include "engine/formats/io.h"
#include "engine/importer/settings_import.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using odl::data::GameVersion;
using odl::data::RuleGroup;
using odl::data::Settings;
using odl::data::UiRole;
using odl::data::UiSkin;
using odl::formats::FormatError;
using odl::formats::KeyScript;
using Keys = std::vector<std::string>;

namespace {

Settings parsed(std::string_view json) {
    return Settings::parse(std::as_bytes(std::span(json)));
}

KeyScript script(std::string_view text) {
    return KeyScript::parse(std::as_bytes(std::span(text)));
}

} // namespace

TEST_CASE("Settings") {
    SUBCASE("have a key list for every action") {
        const Settings settings;
        CHECK(settings.keys.size() == Settings::actions().size());
        for (const auto action : Settings::actions()) {
            CAPTURE(action);
            CHECK(settings.keys.contains(action));
        }
        CHECK(settings.keys.find("forward")->second == Keys{"W", "Up"});
        CHECK(settings.keys.find("quick_save")->second == Keys{"Insert"});
        CHECK(settings.keys.find("quick_load")->second == Keys{"Home"});
    }
    SUBCASE("come back from their JSON as they were") {
        Settings settings;
        settings.games = {.main = GameVersion::Steam, .folders = {"", odl::formats::path_of("/games/Épée \"2\"")}};
        settings.options.monster_difficulty = 3;
        settings.options.compass = false;
        settings.options.music_volume = 12;
        settings.display = {.fullscreen = true, .width = 1920, .height = 1080};
        settings.fixes.run_diagonally = true;
        settings.fixes.tilt_under_water = true;
        settings.fixes.damage_stops_healing = true;
        settings.fixes.goblin_mage_footsteps = true;
        settings.fixes.attacks_break_props = true;
        settings.rules = {{RuleGroup::Movement, GameVersion::Steam}, {RuleGroup::Loot, GameVersion::Collectors},
                          {RuleGroup::Music, GameVersion::Steam}, {RuleGroup::Survival, GameVersion::Steam},
                          {RuleGroup::Healing, GameVersion::Collectors}};
        settings.ui.skin = UiSkin::Steam;
        settings.ui.parts = {{UiRole::Vitals, UiSkin::Collectors},
                             {UiRole::SavedGames, UiSkin::Plain},
                             {UiRole::MainMenu, UiSkin::Plain},
                             {UiRole::Breath, UiSkin::Custom},
                             {UiRole::Compass, UiSkin::Collectors},
                             {UiRole::MessageBox, UiSkin::Plain}};
        settings.keys["use"] = {"E"};
        settings.keys["camera"] = {};
        const auto json = settings.serialize();
        CHECK(parsed(json) == settings);
        // The JSON lists the keys in the order of the actions, for a person who reads the file.
        CHECK(json.find("\"forward\"") < json.find("\"back\""));
        CHECK(json.find("\"options\"") < json.find("\"keys\""));
    }
    SUBCASE("keep what a file leaves out") {
        CHECK(parsed("{}") == Settings());
        const auto settings = parsed(R"({"options": {"gamma": 60}, "keys": {"jump": ["J"]}})");
        CHECK(settings.options.gamma == 60);
        CHECK(settings.options.view_distance == Settings().options.view_distance);
        CHECK(settings.keys.find("jump")->second == Keys{"J"});
        CHECK(settings.keys.find("forward")->second == Keys{"W", "Up"});
        CHECK(settings.keys.find("cycle_target")->second == Keys{"Tab"});
        CHECK(!settings.fixes.run_diagonally);
        CHECK(!settings.fixes.tilt_under_water);
        CHECK(!settings.fixes.damage_stops_healing);
        CHECK(!settings.fixes.goblin_mage_footsteps);
        CHECK(!settings.fixes.attacks_break_props);
        CHECK(parsed(R"({"fixes": {"run_diagonally": true}})").fixes.run_diagonally);
        CHECK(parsed(R"({"fixes": {}})") == Settings());
        CHECK(parsed(R"({"ui": {}})") == Settings());
        CHECK(parsed(R"({"rules": {}})") == Settings());
        CHECK(parsed(R"({"games": {"steam": "/steam"}})").games ==
              odl::data::Games{.main = GameVersion::Collectors, .folders = {"", "/steam"}});
        CHECK(parsed(R"({"rules": {"encounters": "collectors", "conversation": "steam"}})").rules ==
              odl::data::RuleChoice{{RuleGroup::Encounters, GameVersion::Collectors},
                                    {RuleGroup::Conversation, GameVersion::Steam}});
        CHECK(parsed(R"({"display": {"fullscreen": true}})").display.width == Settings().display.width);
        const auto ui = parsed(R"({"ui": {"parts": {"new_character": "collectors", "main_menu": "steam"}}})").ui;
        CHECK(!ui.skin);
        CHECK(ui.parts == std::map<UiRole, UiSkin>{{UiRole::NewCharacter, UiSkin::Collectors},
                                                   {UiRole::MainMenu, UiSkin::Steam}});
        CHECK(parsed(R"({"ui": {"skin": "plain"}})").ui.skin == UiSkin::Plain);
    }
    SUBCASE("have no key that does two things by default, but V, which does one in each version") {
        CHECK(Settings().keys["mouse_page"] == Settings().keys["classes_and_skills"]);
        std::set<std::string> taken;
        for (const auto& [action, keys] : Settings().keys) {
            if (action == "mouse_page") {
                continue;
            }
            CAPTURE(action);
            CHECK(std::ranges::all_of(keys, [&](const auto& key) { return taken.insert(key).second; }));
        }
        CHECK(Settings().keys["quick_slot_1"] == Keys{"1"});
        CHECK(Settings().keys["quick_slot_12"] == Keys{"="});
        CHECK(Settings().keys["quick_slot_13"] == Keys{"F1"});
        CHECK(Settings().keys["quick_slot_24"] == Keys{"F12"});
    }
    SUBCASE("give the quick slots F5 and F9 when the file is older than them") {
        auto old = parsed(R"({"keys": {"quick_save": ["F5"], "quick_load": ["F9"], "use": ["E"]}})");
        CHECK(old.keys["use"] == Keys{"E"});
        old.keys["use"] = Settings().keys["use"];
        CHECK(old == Settings());
        // What the player has chosen stays.
        auto chosen = parsed(R"({"keys": {"quick_save": ["F6"], "quick_load": ["F9", "Home"]}})");
        CHECK(chosen.keys["quick_save"] == Keys{"F6"});
        CHECK(chosen.keys["quick_load"] == Keys{"F9", "Home"});
        chosen.keys["quick_save"] = {"F5"};
        CHECK(parsed(chosen.serialize()) == chosen);
    }
    SUBCASE("give the windows their keys when the file is older than these actions") {
        auto old = parsed(R"({"keys": {"use": ["E"], "cast": ["L"]}})");
        CHECK(old.keys["quest_log"] == Keys{"L"});
        CHECK(old.keys["inventory"] == Keys{"I"});
        CHECK(old.keys["spellbook"] == Keys{"B"});
        CHECK(old.keys["character"] == Keys{"C"});
        CHECK(old.keys["classes_and_skills"] == Keys{"V"});
    }
    SUBCASE("bind a key in place of one of the first two, and take it from every other action") {
        Settings settings;
        auto& keys = settings.keys;
        CHECK(settings.bind("jump", 1, "X") == Keys{});
        CHECK(keys["jump"] == Keys{"Space", "X"});
        CHECK(settings.bind("jump", 0, "W") == Keys{"forward"});
        CHECK(keys["jump"] == Keys{"W", "X"});
        CHECK(keys["forward"] == Keys{"Up"});
        // An action with one key gets a second, and one without any its first.
        CHECK(settings.bind("cast", 1, "T") == Keys{});
        CHECK(keys["cast"] == Keys{"R", "T"});
        keys["cast"].clear();
        settings.bind("cast", 1, "T");
        CHECK(keys["cast"] == Keys{"T"});
        // Its own key moves, and the third one stays.
        keys["use"] = {"E", "G", "left shift"};
        CHECK(settings.bind("use", 1, "E") == Keys{});
        CHECK(keys["use"] == Keys{"E", "left shift"});
        CHECK(settings.bind("block", 0, "Left Shift") == Keys{"use"});
        CHECK(keys["use"] == Keys{"E"});

        CHECK(settings.bind("classes_and_skills", 0, "N") == Keys{});
        CHECK(settings.bind("classes_and_skills", 0, "V") == Keys{});
        CHECK(keys["mouse_page"] == Keys{"V"});
        CHECK(settings.bind("menu", 0, "V") == Keys{"classes_and_skills", "mouse_page"});
        CHECK(keys["mouse_page"].empty());
    }
    SUBCASE("refuse a file that is not theirs") {
        CHECK_THROWS_WITH_AS(parsed(R"({"keys": {"fly": ["F"]}})"), "settings: no action is called fly", FormatError);
        CHECK_THROWS_WITH_AS(parsed(R"({"ui": {"skin": "wow"}})"), "settings: no skin is called wow", FormatError);
        CHECK_THROWS_WITH_AS(parsed(R"({"ui": {"parts": {"minimap": "steam"}}})"),
                             "settings: no part of the UI is called minimap", FormatError);
        CHECK_THROWS_WITH_AS(parsed(R"({"ui": {"parts": {"quests": "Steam"}}})"), "settings: no skin is called Steam",
                             FormatError);
        CHECK_THROWS_WITH_AS(parsed(R"({"rules": {"weather": "steam"}})"),
                             "settings: no group of rules is called weather", FormatError);
        CHECK_THROWS_WITH_AS(parsed(R"({"rules": {"loot": "custom"}})"),
                             "settings: no version of the game is called custom", FormatError);
        CHECK_THROWS_WITH_AS(parsed(R"({"games": {"main": "original"}})"),
                             "settings: no version of the game is called original", FormatError);
        for (const std::string json : {"", "{", "[]", "7", R"({"games": 3})", R"({"games": {"steam": 1}})",
                                       R"({"rules": []})", R"({"rules": {"loot": 1}})",
                                       R"({"keys": []})", R"({"keys": {"jump": "J"}})",
                                       R"({"ui": 3})", R"({"ui": {"skin": 7}})", R"({"ui": {"parts": {"quests": 1}}})",
                                       R"({"options": {"gamma": "bright"}})", R"({"options": 3})",
                                       R"({"fixes": {"run_diagonally": "yes"}})", R"({"fixes": []})",
                                       R"({"display": {"width": 0}})", R"({"display": {"height": 100000}})",
                                       R"({"display": {"width": -1}})", R"({"display": {"fullscreen": 1}})"}) {
            CAPTURE(json);
            CHECK_THROWS_AS(parsed(json), FormatError);
        }
    }
}

TEST_CASE("the keys of the game become those of the engine's actions") {
    using odl::importer::take_keys;
    SUBCASE("by what a command does in the Collector's Edition, whatever its name") {
        Settings settings;
        take_keys(settings,
                  script("bind e run_toggle\nbind K_NUMPAD8 +forward\nbind K_HOME +cam_swingleft\n"
                         "bind K_INS +cam_zoomin\nbind q quit_game\nbind K_TILDE +safemode_override\n"
                         "bind g +actionbutton\nbind h +blockbutton\nbind x attack_mode\nbind z swap_weapon\n"
                         "bind j split_party\nbind m cam_toggle\nbind K_QUESTION devstats\nbind y cam_move\n"
                         "bind u realtime_turnbase\nbind i group_party\nbind o cam_swinglock\nbind t mouse_menu\n"),
                  false);
        CHECK(settings.keys["inventory"] == Keys{"U"});
        CHECK(settings.keys["character"] == Keys{"I"});
        CHECK(settings.keys["quest_log"] == Keys{"O"});
        CHECK(settings.keys["spellbook"] == Settings().keys["spellbook"]);
        CHECK(settings.keys["classes_and_skills"] == Settings().keys["classes_and_skills"]);
        CHECK(settings.keys["mouse_page"] == Keys{"M"});
        CHECK(settings.keys["help"] == Keys{"/"});
        CHECK(settings.keys["mouse_y_lock"] == Keys{"Y"});
        CHECK(settings.keys["swap_weapon"] == Keys{"X"});
        CHECK(settings.keys["ready_spell"] == Keys{"J"});
        CHECK(settings.keys["use"] == Keys{"E"});
        CHECK(settings.keys["attack"] == Keys{"G"});
        CHECK(settings.keys["block"] == Keys{"H"});
        CHECK(settings.keys["forward"] == Keys{"Keypad 8"});
        CHECK(settings.keys["camera_nearer"] == Keys{"Home"});
        CHECK(settings.keys["menu"] == Keys{"Q"});
        CHECK(settings.keys["camera"] == Keys{"`"});
        // The imported file binds no key to these actions.
        CHECK(settings.keys["back"] == Settings().keys["back"]);
        CHECK(settings.keys["camera_farther"] == Settings().keys["camera_farther"]);
    }
    SUBCASE("by what a command does in the Steam release") {
        Settings settings;
        take_keys(settings,
                  script("bind e object_action\nbind K_DEL +cam_zoomin\nbind K_ESCAPE game_menu\n"
                         "bind K_LSHIFT run_toggle\nbind K_LCONTROL +safemode_override\nbind K_END +cam_swingright\n"
                         "bind K_NUMPAD1 +actionbutton\nbind K_LSHIFT +blockbutton\nbind z swap_weapon\n"
                         "bind t target_cycle\nbind m cam_toggle\nbind u mouse_menu\nbind i equip_page\n"
                         "bind o quest_log\nbind p magic_display\nbind j pcstat_page\n"),
                  true);
        CHECK(settings.keys["inventory"] == Keys{"U"});
        CHECK(settings.keys["character"] == Keys{"I"});
        CHECK(settings.keys["quest_log"] == Keys{"O"});
        CHECK(settings.keys["spellbook"] == Keys{"P"});
        CHECK(settings.keys["classes_and_skills"] == Keys{"J"});
        CHECK(settings.keys["mouse_page"] == Settings().keys["mouse_page"]);
        CHECK(settings.keys["cycle_target"] == Keys{"T"});
        CHECK(settings.keys["swap_weapon"] == Keys{"Z"});
        CHECK(settings.keys["use"] == Keys{"E"});
        CHECK(settings.keys["attack"] == Keys{"Keypad 1"});
        // In the Steam release the command toggles a mode and no key holds the guard up.
        CHECK(settings.keys["block"] == Settings().keys["block"]);
        CHECK(settings.keys["camera_nearer"] == Keys{"Delete"});
        CHECK(settings.keys["menu"] == Keys{"Escape"});
        CHECK(settings.keys["camera"] == Settings().keys["camera"]);
        CHECK(settings.keys["camera_farther"] == Settings().keys["camera_farther"]);
    }
    SUBCASE("all the keys of an action, and none of the mouse") {
        Settings settings;
        take_keys(settings, script("bind w +forward\nbind K_UP +forward\nbind MOUSE2 +forward\nbind MOUSE1 jump\n"),
                  false);
        CHECK(settings.keys["forward"] == Keys{"W", "Up"});
        CHECK(settings.keys["jump"] == Settings().keys["jump"]);
    }
    SUBCASE("every key the game can name is one of SDL's, but the buttons of the mouse") {
        for (const auto* name : {"K_TILDE", "K_QUESTION", "K_ENTER", "K_DIVIDE", "K_RALT", "K_F12", "K_DECIMAL", "0"}) {
            CAPTURE(name);
            CHECK(odl::importer::sdl_key_name(*odl::formats::key_code(name)));
        }
        CHECK(!odl::importer::sdl_key_name(*odl::formats::key_code("MOUSE3")));
    }
}

TEST_CASE("the settings are made of the game's own files") {
    using odl::importer::import_settings;
    const TemporaryDirectory game;
    CHECK(import_settings(game.path, false) == Settings());
    Settings steam_settings;
    steam_settings.options.target_cone = true;
    steam_settings.options.mouse_y_sensitivity = 50;
    steam_settings.options.music_volume = 50;
    CHECK(import_settings(game.path, true) == steam_settings);

    ByteBuilder options;
    for (const std::uint32_t value : {0U, 1U, 0U, 1U, 50U, 25U, 0U, 0U, 0U, 50U, 3U, 25U, 1U, 0U, 50U, 100U, 100U, 5U,
                                      100U, 100U, 100U}) {
        options.u32(value);
    }
    odl::formats::write_file(game.path / "GameOpt.DAT", options.bytes);
    odl::formats::write_file(game.path / "DEFAULT.KBD", ByteBuilder().text("bind e \"run_toggle\"\r\n").bytes);
    const auto settings = import_settings(game.path, false);
    CHECK(settings.options.monster_difficulty == 0);
    CHECK(settings.options.width == 1024);
    CHECK(settings.options.music_volume == 5);
    CHECK(settings.keys.find("use")->second == Keys{"E"});
    // The Steam release has its options in another file.
    CHECK(import_settings(game.path, true).options == steam_settings.options);

    odl::formats::write_file(game.path / "GameOpt.DAT", ByteBuilder().fill(10, 0).bytes);
    CHECK_THROWS_AS(import_settings(game.path, false), FormatError);
}

TEST_CASE("the settings file") {
    using odl::importer::settings_in;
    const TemporaryDirectory game;
    const TemporaryDirectory player;
    const auto file = player.path / "settings.json";
    const auto imported = player.path / "imported";
    std::filesystem::create_directory(imported);
    const auto bind_use_to = [&](std::string_view key) {
        odl::formats::write_file(game.path / "default.kbd",
                                 ByteBuilder().text("bind " + std::string(key) + " run_toggle\n").bytes);
    };
    const auto use_keys = [&] { return settings_in(file, game.path, false).keys["use"]; };
    bind_use_to("e");

    SUBCASE("is made of the game's keys once, and then left alone") {
        CHECK(use_keys() == Keys{"E"});
        bind_use_to("u");
        CHECK(use_keys() == Keys{"E"});
        std::filesystem::remove(file);
        CHECK(use_keys() == Keys{"U"});
    }
    SUBCASE("is moved out of the import folder") {
        odl::formats::write_file(imported / "settings.json", ByteBuilder().text(R"({"keys": {"use": ["Q"]}})").bytes);
        CHECK(use_keys() == Keys{"Q"});
        CHECK(std::filesystem::exists(file));
        CHECK(!std::filesystem::exists(imported / "settings.json"));
    }
    SUBCASE("comes before one in the import folder") {
        CHECK(use_keys() == Keys{"E"});
        odl::formats::write_file(imported / "settings.json", ByteBuilder().text(R"({"keys": {"use": ["Q"]}})").bytes);
        CHECK(use_keys() == Keys{"E"});
        CHECK(std::filesystem::exists(imported / "settings.json"));
    }
}
