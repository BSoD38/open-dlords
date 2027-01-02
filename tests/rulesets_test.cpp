#include <doctest/doctest.h>

#include "game/rulesets.h"

using odl::data::GameVersion;
using odl::data::RuleChoice;
using odl::data::RuleGroup;

TEST_CASE("a group of rules goes by the version that the player asks for, if the game can") {
    constexpr auto collectors = GameVersion::Collectors;
    constexpr auto steam = GameVersion::Steam;
    for (const auto in_play : {collectors, steam}) {
        for (const auto group : {RuleGroup::Movement, RuleGroup::Survival, RuleGroup::Healing, RuleGroup::Encounters,
                                 RuleGroup::Locks, RuleGroup::Loot, RuleGroup::Conversation, RuleGroup::Music}) {
            CAPTURE(name_of(in_play));
            CAPTURE(name_of(group));
            CHECK(rules_of(group, {}, in_play, false) == in_play);
            CHECK(rules_of(group, {{group, in_play}}, in_play, false) == in_play);
            const auto other = in_play == steam ? collectors : steam;
            CHECK(rules_of(group, {{group, other}}, in_play, true) == other);
            const bool needs_both = group == (in_play == steam ? RuleGroup::Encounters : RuleGroup::Music);
            CHECK(rules_of(group, {{group, other}}, in_play, false) == (needs_both ? in_play : other));
        }
    }
    CHECK(rules_of(RuleGroup::Locks, {{RuleGroup::Loot, steam}}, collectors, true) == collectors);
}
