#pragma once

#include "engine/data/settings.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>

// A part of the UI that is built: `role` in the look of `skin`.
struct UiPart {
    odl::data::UiRole role;
    odl::data::UiSkin skin;
    // It can also show a game of the other version, by the rules of that one.
    bool either_rules = false;
    // The role whose part of the same skin it is drawn on. It is not shown without that part.
    std::optional<odl::data::UiRole> on{};
};

// Every part that is built: docs/systems/ui/README.md. Each role but the compass has a plain part. The Collector's
// Edition shows nothing of the breath, which is its part for it, and Steam shows the breath on its player frame.
// Steam's part for the compass shows nothing either.
inline constexpr auto ui_parts = [] {
    using odl::data::UiRole;
    using odl::data::UiSkin;
    constexpr auto built = std::to_array<UiPart>({
        {UiRole::Vitals, UiSkin::Collectors, true},
        {UiRole::Breath, UiSkin::Collectors, false},
        {UiRole::Breath, UiSkin::Custom, true},
        {UiRole::Vitals, UiSkin::Steam, true},
        {UiRole::Breath, UiSkin::Steam, true, UiRole::Vitals},
        {UiRole::Lock, UiSkin::Collectors, true},
        {UiRole::Lock, UiSkin::Steam, true},
        {UiRole::MoonBridge, UiSkin::Collectors, true},
        {UiRole::MoonBridge, UiSkin::Steam, true},
        {UiRole::Character, UiSkin::Collectors, false},
        {UiRole::Inventory, UiSkin::Steam, false},
        {UiRole::Character, UiSkin::Steam, false},
        {UiRole::Inventory, UiSkin::Collectors, false},
        {UiRole::Notices, UiSkin::Steam, true},
        {UiRole::Notices, UiSkin::Collectors, true},
        {UiRole::OverheadTexts, UiSkin::Collectors, true},
        {UiRole::OverheadTexts, UiSkin::Steam, true},
        {UiRole::Conversation, UiSkin::Collectors, true},
        {UiRole::Conversation, UiSkin::Steam, true},
        {UiRole::Loot, UiSkin::Steam, false},
        {UiRole::Spells, UiSkin::Steam, false},
        {UiRole::Quests, UiSkin::Collectors, true},
        {UiRole::Quests, UiSkin::Steam, true},
        {UiRole::SavedGames, UiSkin::Collectors, false},
        {UiRole::SavedGames, UiSkin::Steam, false},
        {UiRole::MainMenu, UiSkin::Collectors, true},
        {UiRole::MainMenu, UiSkin::Steam, true},
        {UiRole::NewCharacter, UiSkin::Collectors, false},
        {UiRole::NewCharacter, UiSkin::Steam, false},
        {UiRole::Options, UiSkin::Collectors, false},
        {UiRole::Options, UiSkin::Steam, false},
        {UiRole::Compass, UiSkin::Collectors, true},
        {UiRole::MessageBox, UiSkin::Collectors, true},
        {UiRole::MessageBox, UiSkin::Steam, true},
    });
    std::array<UiPart, odl::data::ui_role_count + built.size()> parts{};
    for (std::size_t i = 0; i < odl::data::ui_role_count; ++i) {
        parts[i] = {static_cast<UiRole>(i), UiSkin::Plain, true};
    }
    parts[static_cast<std::size_t>(UiRole::Compass)] = {UiRole::Compass, UiSkin::Steam, false};
    std::ranges::copy(built, parts.begin() + odl::data::ui_role_count);
    return parts;
}();

// The same of the screen that loads a game, which goes with the menu in play of the role `SavedGames`. That of the
// Collector's Edition has pages, so that it can show the saved games of either version.
inline constexpr auto load_screen_parts = std::to_array<UiPart>({
    {odl::data::UiRole::SavedGames, odl::data::UiSkin::Plain, true},
    {odl::data::UiRole::SavedGames, odl::data::UiSkin::Collectors, true},
    {odl::data::UiRole::SavedGames, odl::data::UiSkin::Steam, false},
});

// The skin that shows `role`. It is the first of these that `built` has a part of for the game in play: the skin that
// `asked` names for the role, the skin that it names for all roles, the skin of the version in play, the skin of the
// other version, the plain window. Nothing when no part can show the role. A custom part is shown only when it is
// asked for, and a part that is drawn on another one only when that one is shown.
// The Steam skin is drawn with art that only the Steam version has, so the Collector's Edition gets it only when the
// player has given the folders of both (`has_both_versions`).
inline std::optional<odl::data::UiSkin> ui_skin_of(odl::data::UiRole role, const odl::data::UiChoice& asked,
                                                   bool is_steam_version, bool has_both_versions = false,
                                                   std::span<const UiPart> built = ui_parts) {
    using odl::data::UiSkin;
    const auto own = is_steam_version ? UiSkin::Steam : UiSkin::Collectors;
    const auto other = is_steam_version ? UiSkin::Collectors : UiSkin::Steam;
    const auto can_show = [&](UiSkin skin) {
        return std::ranges::any_of(built, [&](const UiPart& part) {
            return part.role == role && part.skin == skin &&
                   (skin == own || (part.either_rules && (skin != UiSkin::Steam || has_both_versions))) &&
                   (!part.on || ui_skin_of(*part.on, asked, is_steam_version, has_both_versions, built) == skin);
        });
    };
    const auto for_role = asked.parts.find(role);
    const std::array<std::optional<UiSkin>, 5> wanted{
        for_role != asked.parts.end() ? std::optional(for_role->second) : std::nullopt, asked.skin, own, other,
        UiSkin::Plain};
    const auto first = std::ranges::find_if(wanted, [&](const auto& skin) { return skin && can_show(*skin); });
    return first != wanted.end() ? *first : std::nullopt;
}
