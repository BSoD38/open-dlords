#include <doctest/doctest.h>

#include "game/ui_parts.h"

#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <utility>

namespace {

using odl::data::UiChoice;
using Role = odl::data::UiRole;
using Skin = odl::data::UiSkin;

UiChoice asking(std::optional<Skin> for_all, std::map<Role, Skin> parts = {}) {
    return {for_all, std::move(parts)};
}

} // namespace

TEST_CASE("the skin of a part of the UI") {
    // Invented. Only the Collector's Edition's vitals and loot can show the rules of the other version, and
    // Steam's notices are drawn on Steam's vitals.
    const std::array<UiPart, 9> built{{
        {Role::Notices, Skin::Plain, true},
        {Role::Notices, Skin::Steam, false, Role::Vitals},
        {Role::Vitals, Skin::Plain, true},
        {Role::Vitals, Skin::Collectors, true},
        {Role::Vitals, Skin::Steam, false},
        {Role::Character, Skin::Plain, true},
        {Role::Character, Skin::Collectors, false},
        {Role::Loot, Skin::Plain, true},
        {Role::Loot, Skin::Collectors, true},
    }};
    const auto skin = [&](Role role, const UiChoice& asked, bool is_steam_version) {
        return ui_skin_of(role, asked, is_steam_version, false, built);
    };
    SUBCASE("is that of the version in play while the player asks for no other") {
        CHECK(skin(Role::Vitals, {}, false) == Skin::Collectors);
        CHECK(skin(Role::Vitals, {}, true) == Skin::Steam);
    }
    SUBCASE("is the one that the player asks for, for the role before for all roles") {
        CHECK(skin(Role::Vitals, asking(Skin::Collectors), true) == Skin::Collectors);
        CHECK(skin(Role::Vitals, asking(Skin::Plain), false) == Skin::Plain);
        CHECK(skin(Role::Vitals, asking(Skin::Collectors, {{Role::Vitals, Skin::Plain}}), true) == Skin::Plain);
        CHECK(skin(Role::Loot, asking(Skin::Plain, {{Role::Vitals, Skin::Steam}}), true) == Skin::Plain);
    }
    SUBCASE("is never one whose part cannot show the rules in play") {
        CHECK(skin(Role::Character, {}, false) == Skin::Collectors);
        CHECK(skin(Role::Character, asking(Skin::Collectors), true) == Skin::Plain);
    }
    SUBCASE("is never Steam's in the Collector's Edition") {
        CHECK(skin(Role::Vitals, asking(Skin::Steam), false) == Skin::Collectors);
    }
    SUBCASE("is the other version's before the plain window when the version in play has none") {
        CHECK(skin(Role::Loot, {}, true) == Skin::Collectors);
        CHECK(skin(Role::Loot, asking(Skin::Steam), true) == Skin::Collectors);
        CHECK(skin(Role::Character, {}, true) == Skin::Plain);
    }
    SUBCASE("is not that of a part that is drawn on another one, unless that one is shown") {
        CHECK(skin(Role::Notices, {}, true) == Skin::Steam);
        CHECK(skin(Role::Notices, asking({}, {{Role::Vitals, Skin::Collectors}}), true) == Skin::Plain);
        CHECK(skin(Role::Notices, asking(Skin::Plain, {{Role::Notices, Skin::Steam}}), true) == Skin::Plain);
        CHECK(skin(Role::Notices, asking(Skin::Plain, {{Role::Notices, Skin::Steam}, {Role::Vitals, Skin::Steam}}),
                   true) == Skin::Steam);
        CHECK(skin(Role::Notices, {}, false) == Skin::Plain);
    }
    SUBCASE("is none for a role that no part shows") {
        CHECK(!skin(Role::Quests, {}, true));
        CHECK(!skin(Role::Quests, asking(Skin::Plain), false));
    }
}

TEST_CASE("of the parts that are built, the vitals have that of the version in play, and the Collector's Edition's "
          "in a game of Steam for who asks") {
    CHECK(ui_skin_of(Role::Vitals, {}, false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Vitals, {}, true) == Skin::Steam);
    CHECK(ui_skin_of(Role::Vitals, asking(Skin::Collectors), true) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Vitals, asking(Skin::Steam), false) == Skin::Collectors);
    for (const bool is_steam_version : {false, true}) {
        CAPTURE(is_steam_version);
        CHECK(ui_skin_of(Role::Vitals, asking(Skin::Plain), is_steam_version) == Skin::Plain);
        // The Collector's Edition has no window of its own for a body or for the spells, and none of Steam's art.
        for (const auto role : {Role::Loot, Role::Spells}) {
            CHECK(ui_skin_of(role, {}, is_steam_version) == (is_steam_version ? Skin::Steam : Skin::Plain));
            CHECK(ui_skin_of(role, asking(Skin::Collectors), is_steam_version) ==
                  (is_steam_version ? Skin::Steam : Skin::Plain));
            CHECK(ui_skin_of(role, asking(Skin::Plain), is_steam_version) == Skin::Plain);
        }
    }
}

TEST_CASE("of the parts that are built, the breath has a custom one in a game of either version, for who asks") {
    for (const bool is_steam_version : {false, true}) {
        CAPTURE(is_steam_version);
        CHECK(ui_skin_of(Role::Breath, asking({}, {{Role::Breath, Skin::Custom}}), is_steam_version) == Skin::Custom);
        // Asked for all roles, it is there for the one role that has it.
        CHECK(ui_skin_of(Role::Breath, asking(Skin::Custom), is_steam_version) == Skin::Custom);
        CHECK(ui_skin_of(Role::Vitals, asking(Skin::Custom), is_steam_version) ==
              (is_steam_version ? Skin::Steam : Skin::Collectors));
        CHECK(ui_skin_of(Role::Breath, asking(Skin::Plain), is_steam_version) == Skin::Plain);
    }
    // Unasked, the Collector's Edition shows nothing of the breath, as the game.
    CHECK(ui_skin_of(Role::Breath, {}, false) == Skin::Collectors);
}

TEST_CASE("of the parts that are built, the breath has Steam's in a game of Steam, with Steam's player frame alone") {
    CHECK(ui_skin_of(Role::Breath, {}, true) == Skin::Steam);
    CHECK(ui_skin_of(Role::Breath, asking(Skin::Steam), true) == Skin::Steam);
    // Without the frame it has the plain line.
    CHECK(ui_skin_of(Role::Breath, asking({}, {{Role::Vitals, Skin::Collectors}}), true) == Skin::Plain);
    CHECK(ui_skin_of(Role::Breath, asking({}, {{Role::Vitals, Skin::Plain}}), true) == Skin::Plain);
    CHECK(ui_skin_of(Role::Breath, asking(Skin::Collectors), true) == Skin::Plain);
    CHECK(ui_skin_of(Role::Breath, asking(Skin::Steam), false) == Skin::Collectors);
}

TEST_CASE("of the parts that are built, a lock or a trap has the screen of the version in play, the screen of the "
          "Collector's Edition in a game of Steam for who asks, and the plain window for who asks") {
    CHECK(ui_skin_of(Role::Lock, {}, false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Lock, {}, true) == Skin::Steam);
    CHECK(ui_skin_of(Role::Lock, asking(Skin::Collectors), true) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Lock, asking({}, {{Role::Lock, Skin::Collectors}}), true) == Skin::Collectors);
    // An install of the Collector's Edition has none of Steam's art.
    CHECK(ui_skin_of(Role::Lock, asking(Skin::Steam), false) == Skin::Collectors);
    for (const bool is_steam_version : {false, true}) {
        CAPTURE(is_steam_version);
        CHECK(ui_skin_of(Role::Lock, asking(Skin::Plain), is_steam_version) == Skin::Plain);
        CHECK(ui_skin_of(Role::Lock, asking({}, {{Role::Lock, Skin::Plain}}), is_steam_version) == Skin::Plain);
    }
}

TEST_CASE("of the parts that are built, the main menu has that of the version in play, and that of the other version "
          "or the plain window for who asks") {
    CHECK(ui_skin_of(Role::MainMenu, {}, false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::MainMenu, {}, true) == Skin::Steam);
    CHECK(ui_skin_of(Role::MainMenu, asking(Skin::Collectors), true) == Skin::Collectors);
    CHECK(ui_skin_of(Role::MainMenu, asking(Skin::Steam), false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::MainMenu, asking(Skin::Steam), false, true) == Skin::Steam);
    for (const bool is_steam_version : {false, true}) {
        CHECK(ui_skin_of(Role::MainMenu, asking(Skin::Plain), is_steam_version) == Skin::Plain);
    }
}

TEST_CASE("of the parts that are built, a new character and the options have the part of the version in play alone, "
          "and the plain window for who asks") {
    for (const bool is_steam_version : {false, true}) {
        CAPTURE(is_steam_version);
        const auto own = is_steam_version ? Skin::Steam : Skin::Collectors;
        const auto other = is_steam_version ? Skin::Collectors : Skin::Steam;
        for (const auto role : {Role::NewCharacter, Role::Options}) {
            CHECK(ui_skin_of(role, {}, is_steam_version) == own);
            CHECK(ui_skin_of(role, asking(other), is_steam_version, true) == own);
            CHECK(ui_skin_of(role, asking(Skin::Plain), is_steam_version) == Skin::Plain);
        }
    }
}

TEST_CASE("of the parts that are built, the character has the part of the version in play alone, and the plain window "
          "for who asks") {
    CHECK(ui_skin_of(Role::Character, {}, false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Character, asking(Skin::Plain), false) == Skin::Plain);
    CHECK(ui_skin_of(Role::Character, asking(Skin::Steam), false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Character, {}, true) == Skin::Steam);
    CHECK(ui_skin_of(Role::Character, asking(Skin::Plain), true) == Skin::Plain);
    CHECK(ui_skin_of(Role::Character, asking(Skin::Collectors), true) == Skin::Steam);
}

TEST_CASE("of the parts that are built, the notices have that of the version in play, the Collector's Edition's in a "
          "game of Steam for who asks, and the plain lines for who asks") {
    CHECK(ui_skin_of(Role::Notices, {}, false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Notices, {}, true) == Skin::Steam);
    CHECK(ui_skin_of(Role::Notices, asking({}, {{Role::Notices, Skin::Collectors}}), true) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Notices, asking(Skin::Steam), false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Notices, asking(Skin::Plain), false) == Skin::Plain);
    CHECK(ui_skin_of(Role::Notices, asking(Skin::Plain), true) == Skin::Plain);
}

TEST_CASE("of the parts that are built, the compass is the Collector's Edition's, which a game of Steam has for who "
          "asks") {
    CHECK(ui_skin_of(Role::Compass, {}, false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Compass, asking(Skin::Plain), false) == Skin::Collectors);
    // Steam's part shows nothing.
    CHECK(ui_skin_of(Role::Compass, {}, true) == Skin::Steam);
    CHECK(ui_skin_of(Role::Compass, asking(Skin::Plain), true) == Skin::Steam);
    CHECK(ui_skin_of(Role::Compass, asking(Skin::Collectors), true) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Compass, asking({}, {{Role::Compass, Skin::Collectors}}), true) == Skin::Collectors);
}

TEST_CASE("of the parts that are built, the message box has that of the version in play, the Collector's Edition's in a "
          "game of Steam for who asks, and the plain window for who asks") {
    CHECK(ui_skin_of(Role::MessageBox, {}, false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::MessageBox, {}, true) == Skin::Steam);
    CHECK(ui_skin_of(Role::MessageBox, asking(Skin::Collectors), true) == Skin::Collectors);
    CHECK(ui_skin_of(Role::MessageBox, asking(Skin::Steam), false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::MessageBox, asking(Skin::Plain), false) == Skin::Plain);
    CHECK(ui_skin_of(Role::MessageBox, asking(Skin::Plain), true) == Skin::Plain);
}

TEST_CASE("of the parts that are built, the quests and a conversation have that of the version in play, the "
          "Collector's Edition's in a game of Steam for who asks, and the plain window for who asks") {
    for (const auto role : {Role::Quests, Role::Conversation}) {
        CAPTURE(static_cast<int>(role));
        for (const bool is_steam_version : {false, true}) {
            CAPTURE(is_steam_version);
            CHECK(ui_skin_of(role, asking(Skin::Collectors), is_steam_version) == Skin::Collectors);
            CHECK(ui_skin_of(role, asking(Skin::Plain), is_steam_version) == Skin::Plain);
        }
        CHECK(ui_skin_of(role, {}, false) == Skin::Collectors);
        CHECK(ui_skin_of(role, {}, true) == Skin::Steam);
        CHECK(ui_skin_of(role, asking(Skin::Steam), false) == Skin::Collectors);
    }
}

TEST_CASE("of the parts that are built, the saved games have that of the version in play alone, and the plain window for "
          "who asks") {
    CHECK(ui_skin_of(Role::SavedGames, {}, false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::SavedGames, {}, true) == Skin::Steam);
    CHECK(ui_skin_of(Role::SavedGames, asking(Skin::Steam), false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::SavedGames, asking(Skin::Collectors), true) == Skin::Steam);
    CHECK(ui_skin_of(Role::SavedGames, asking(Skin::Plain), false) == Skin::Plain);
    CHECK(ui_skin_of(Role::SavedGames, asking(Skin::Plain), true) == Skin::Plain);
}

TEST_CASE("the load screen of the Collector's Edition is there in a game of Steam too, for who asks, and that of Steam "
          "only in its own") {
    const auto skin = [](const UiChoice& asked, bool is_steam_version) {
        return ui_skin_of(Role::SavedGames, asked, is_steam_version, true, load_screen_parts);
    };
    CHECK(skin({}, false) == Skin::Collectors);
    CHECK(skin({}, true) == Skin::Steam);
    CHECK(skin(asking(Skin::Steam), false) == Skin::Collectors);
    CHECK(skin(asking(Skin::Collectors), true) == Skin::Collectors);
    CHECK(skin(asking(Skin::Plain), true) == Skin::Plain);
}

TEST_CASE("with the folders of both versions, a game of the Collector's Edition has the parts of Steam that can show it, "
          "for who asks") {
    const auto skin = [](Role role, const UiChoice& asked) { return ui_skin_of(role, asked, false, true); };
    for (const auto role : {Role::Vitals, Role::Breath, Role::Lock, Role::Notices, Role::OverheadTexts,
                            Role::Conversation, Role::Quests, Role::MessageBox}) {
        CAPTURE(static_cast<int>(role));
        CHECK(skin(role, {}) == Skin::Collectors);
        CHECK(skin(role, asking(Skin::Steam)) == Skin::Steam);
        CHECK(ui_skin_of(role, asking(Skin::Steam), false, false) == Skin::Collectors);
    }
    CHECK(skin(Role::Vitals, asking({}, {{Role::Vitals, Skin::Steam}})) == Skin::Steam);
    // Without the frame that it is drawn on.
    CHECK(skin(Role::Breath, asking({}, {{Role::Breath, Skin::Steam}})) == Skin::Collectors);
    // These go by rules that the Collector's Edition does not have, and the compass of Steam shows nothing.
    for (const auto role : {Role::Inventory, Role::Character, Role::SavedGames, Role::Compass}) {
        CAPTURE(static_cast<int>(role));
        CHECK(skin(role, asking(Skin::Steam)) == Skin::Collectors);
    }
}

TEST_CASE("every role of the UI has a part that shows it in both versions, whatever the player asks for") {
    for (std::size_t i = 0; i < odl::data::ui_role_count; ++i) {
        CAPTURE(i);
        const auto role = static_cast<Role>(i);
        for (const auto& asked : {UiChoice(), asking(Skin::Collectors), asking(Skin::Steam), asking(Skin::Custom)}) {
            CHECK(ui_skin_of(role, asked, false).has_value());
            CHECK(ui_skin_of(role, asked, true).has_value());
        }
    }
}

TEST_CASE("of the parts that are built, the pack has that of the version in play, and the plain window for who asks") {
    CHECK(ui_skin_of(Role::Inventory, {}, false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Inventory, {}, true) == Skin::Steam);
    CHECK(ui_skin_of(Role::Inventory, asking(Skin::Steam), false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Inventory, asking(Skin::Collectors), true) == Skin::Steam);
    for (const bool is_steam_version : {false, true}) {
        CAPTURE(is_steam_version);
        CHECK(ui_skin_of(Role::Inventory, asking({}, {{Role::Inventory, Skin::Plain}}), is_steam_version) ==
              Skin::Plain);
    }
}
