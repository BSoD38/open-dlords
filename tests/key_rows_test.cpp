#include "engine/ui/keys_page.h"
#include "game/key_rows.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <set>
#include <string>
#include <vector>

using odl::data::Settings;

namespace {

std::set<std::string> actions_without_a_row(bool steam_version) {
    std::set<std::string> left(Settings::actions().begin(), Settings::actions().end());
    for (const auto& command : key_commands(steam_version)) {
        CAPTURE(command.label);
        CAPTURE(command.own_label);
        CHECK((command.label == 0) != command.own_label.empty());
        CHECK((command.action.empty() || left.erase(command.action) == 1));
    }
    return left;
}

} // namespace

TEST_CASE("the keys pages list the 30 commands of the game, and then actions of this engine") {
    const auto collectors = key_commands(false);
    CHECK(collectors.size() == odl::ui::KeysPage::row_count);
    for (std::uint32_t row = 0; row < 30; ++row) {
        CHECK(collectors[row].label == 4200 + row);
    }
    const auto steam = key_commands(true);
    std::set<std::uint32_t> labels;
    std::ranges::transform(steam.begin(), steam.begin() + 30, std::inserter(labels, labels.end()), &KeyCommand::label);
    CHECK(labels.size() == 30);
    CHECK(*labels.begin() == 4200);
    CHECK(*labels.rbegin() == 4232);

    auto left = actions_without_a_row(false);
    std::erase_if(left, [](const std::string& action) { return action.starts_with("quick_slot_"); });
    CHECK(left == std::set<std::string>{"classes_and_skills", "cycle_target", "quick_load", "spellbook"});
    CHECK(actions_without_a_row(true) == std::set<std::string>{"help", "mouse_page", "mouse_y_lock", "ready_spell"});
}

TEST_CASE("the keys pages have a short name for a key, and take those of their version") {
    CHECK(short_key_name("Left Shift") == "LSHIFT");
    CHECK(short_key_name("Keypad 4") == "PAD_4");
    CHECK(short_key_name("F12") == "F12");
    CHECK(short_key_name("W") == "W");
    CHECK(short_key_name("Pause") == "Pause");
    for (const bool steam_version : {false, true}) {
        CAPTURE(steam_version);
        for (const auto& [action, keys] : default_keys(steam_version)) {
            for (const auto& key : keys) {
                CAPTURE(key);
                CHECK(can_be_bound(SDL_GetScancodeFromName(key.c_str()), steam_version));
            }
        }
        for (int code = 0; code < SDL_SCANCODE_COUNT; ++code) {
            const auto key = static_cast<SDL_Scancode>(code);
            CAPTURE(code);
            CHECK((!can_be_bound(key, steam_version) || SDL_GetScancodeFromName(SDL_GetScancodeName(key)) == key));
        }
        CHECK(can_be_bound(SDL_SCANCODE_CAPSLOCK, steam_version) == steam_version);
        CHECK(!can_be_bound(SDL_SCANCODE_BACKSPACE, steam_version));
        CHECK(!can_be_bound(SDL_SCANCODE_PAUSE, steam_version));
    }
    CHECK(default_keys(false).at("inventory") == std::vector<std::string>{"E"});
    CHECK(default_keys(true).at("use") == std::vector<std::string>{"E"});
}
