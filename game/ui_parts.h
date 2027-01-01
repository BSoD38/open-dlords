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
    // It can also show a game that is played by the rules of the other version.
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
        {UiRole::Vitals, UiSkin::Steam, false},
        {UiRole::Breath, UiSkin::Steam, false, UiRole::Vitals},
        {UiRole::Lock, UiSkin::Collectors, true},
        {UiRole::Lock, UiSkin::Steam, true},
        {UiRole::Character, UiSkin::Collectors, false},
        {UiRole::Inventory, UiSkin::Steam, false},
        {UiRole::Character, UiSkin::Steam, false},
        {UiRole::Inventory, UiSkin::Collectors, false},
        {UiRole::Notices, UiSkin::Steam, false},
        {UiRole::Notices, UiSkin::Collectors, true},
        {UiRole::OverheadTexts, UiSkin::Collectors, true},
        {UiRole::OverheadTexts, UiSkin::Steam, false},
        {UiRole::Conversation, UiSkin::Collectors, true},
        {UiRole::Conversation, UiSkin::Steam, false},
        {UiRole::Quests, UiSkin::Collectors, true},
        {UiRole::Quests, UiSkin::Steam, false},
        {UiRole::SavedGames, UiSkin::Collectors, false},
        {UiRole::SavedGames, UiSkin::Steam, false},
        {UiRole::Compass, UiSkin::Collectors, true},
        {UiRole::MessageBox, UiSkin::Collectors, true},
        {UiRole::MessageBox, UiSkin::Steam, false},
    });
    std::array<UiPart, odl::data::ui_role_count + built.size()> parts{};
    for (std::size_t i = 0; i < odl::data::ui_role_count; ++i) {
        parts[i] = {static_cast<UiRole>(i), UiSkin::Plain, true};
    }
    parts[static_cast<std::size_t>(UiRole::Compass)] = {UiRole::Compass, UiSkin::Steam, false};
    std::ranges::copy(built, parts.begin() + odl::data::ui_role_count);
    return parts;
}();

// The skin that shows `role`. It is the first of these that `built` has a part of for the game in play: the skin that
// `asked` names for the role, the skin that it names for all roles, the skin of the version in play, the skin of the
// other version, the plain window. Nothing when no part can show the role. A custom part is shown only when it is
// asked for, and a part that is drawn on another one only when that one is shown.
// The Steam skin is drawn with art that only the Steam version has, so the Collector's Edition never gets it.
inline std::optional<odl::data::UiSkin> ui_skin_of(odl::data::UiRole role, const odl::data::UiChoice& asked,
                                                   bool is_steam_version, std::span<const UiPart> built = ui_parts) {
    using odl::data::UiSkin;
    const auto own = is_steam_version ? UiSkin::Steam : UiSkin::Collectors;
    const auto other = is_steam_version ? UiSkin::Collectors : UiSkin::Steam;
    const auto can_show = [&](UiSkin skin) {
        return std::ranges::any_of(built, [&](const UiPart& part) {
            return part.role == role && part.skin == skin &&
                   (skin == own || (part.either_rules && skin != UiSkin::Steam)) &&
                   (!part.on || ui_skin_of(*part.on, asked, is_steam_version, built) == skin);
        });
    };
    const auto for_role = asked.parts.find(role);
    const std::array<std::optional<UiSkin>, 5> wanted{
        for_role != asked.parts.end() ? std::optional(for_role->second) : std::nullopt, asked.skin, own, other,
        UiSkin::Plain};
    const auto first = std::ranges::find_if(wanted, [&](const auto& skin) { return skin && can_show(*skin); });
    return first != wanted.end() ? *first : std::nullopt;
}
