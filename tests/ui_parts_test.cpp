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
    // Invented. Only the Collector's Edition's vitals and loot can show the rules of the other version.
    const std::array<UiPart, 7> built{{
        {Role::Vitals, Skin::Plain, true},
        {Role::Vitals, Skin::Collectors, true},
        {Role::Vitals, Skin::Steam, false},
        {Role::Character, Skin::Plain, true},
        {Role::Character, Skin::Collectors, false},
        {Role::Loot, Skin::Plain, true},
        {Role::Loot, Skin::Collectors, true},
    }};
    const auto skin = [&](Role role, const UiChoice& asked, bool is_steam_version) {
        return ui_skin_of(role, asked, is_steam_version, built);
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
    SUBCASE("is none for a role that no part shows") {
        CHECK(!skin(Role::Quests, {}, true));
        CHECK(!skin(Role::Quests, asking(Skin::Plain), false));
    }
}

TEST_CASE("of the parts that are built, the Collector's Edition has its own for the vitals") {
    CHECK(ui_skin_of(Role::Vitals, {}, false) == Skin::Collectors);
    CHECK(ui_skin_of(Role::Vitals, asking(Skin::Plain), false) == Skin::Plain);
    CHECK(ui_skin_of(Role::Loot, {}, false) == Skin::Plain);
    // It is not said to show a game by the rules of Steam.
    CHECK(ui_skin_of(Role::Vitals, {}, true) == Skin::Plain);
    CHECK(ui_skin_of(Role::Vitals, asking(Skin::Collectors), true) == Skin::Plain);
}

TEST_CASE("every role of the UI has a part that shows it in both versions, whatever the player asks for") {
    for (std::size_t i = 0; i < odl::data::ui_role_count; ++i) {
        CAPTURE(i);
        const auto role = static_cast<Role>(i);
        for (const auto& asked : {UiChoice(), asking(Skin::Collectors), asking(Skin::Steam)}) {
            CHECK(ui_skin_of(role, asked, false).has_value());
            CHECK(ui_skin_of(role, asked, true).has_value());
        }
    }
}
