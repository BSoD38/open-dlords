#pragma once

#include "engine/data/settings.h"

// Whether the rules of `group` can be those of `wanted` in a game of the version `in_play`. `has_both` is whether the
// player has given the folder of the other version too.
// The encounter tables of the Collector's Edition are part of its rules, and are imported from it. Those of Steam stay
// out of a game of the Collector's Edition, where their numbers are those of other monsters.
// Only Steam has the tracks of its music, and both have the theme of the Collector's Edition.
constexpr bool can_use_rules(odl::data::RuleGroup group, odl::data::GameVersion wanted, odl::data::GameVersion in_play,
                             bool has_both) {
    using odl::data::GameVersion;
    if (wanted == in_play || has_both) {
        return true;
    }
    switch (group) {
    case odl::data::RuleGroup::Encounters: return wanted == GameVersion::Steam;
    case odl::data::RuleGroup::Music: return wanted == GameVersion::Collectors;
    default: return true;
    }
}

// The version whose rules `group` goes by: the one that the player asks for if it can, or else the one in play.
inline odl::data::GameVersion rules_of(odl::data::RuleGroup group, const odl::data::RuleChoice& asked,
                                       odl::data::GameVersion in_play, bool has_both) {
    const auto wanted = asked.find(group);
    return wanted != asked.end() && can_use_rules(group, wanted->second, in_play, has_both) ? wanted->second : in_play;
}
