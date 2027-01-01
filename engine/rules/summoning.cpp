#include "engine/rules/summoning.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace odl::rules {

namespace {

// `count` + random below `more`. Each level above the spell adds `step` tenths in the Collector's Edition.
struct Kind {
    std::size_t spell;
    std::uint16_t monster;
    int count;
    int more;
    int step;
    // Of the Collector's Edition, and of the Steam version. 0 where the spell does not exist.
    int seconds;
    int steam_seconds;
    // 0 for those that never break free. In the Steam version none does.
    int loyal_for;
};

constexpr std::array<Kind, 19> kinds{{
    {6, 444, 2, 3, 5, 120, 180, 0},
    {17, 727, 2, 3, 5, 240, 180, 0},
    {47, 728, 1, 2, 5, 180, 180, 0},
    {50, 729, 1, 1, 1, 300, 180, 0},
    {55, 730, 1, 1, 1, 360, 180, 300},
    {58, 732, 1, 1, 1, 420, 180, 0},
    {61, 731, 1, 1, 1, 480, 180, 420},
    {64, 733, 1, 1, 1, 540, 180, 360},
    {66, 734, 1, 1, 1, 600, 180, 480},
    {69, 735, 1, 1, 1, 420, 180, 300},
    {99, 736, 1, 1, 1, 300, 60, 0},
    {102, 802, 1, 1, 1, 0, 60, 0},
    {103, 737, 1, 1, 1, 300, 180, 0},
    {130, 540, 3, 3, 6, 120, 120, 0},
    {131, 387, 3, 4, 7, 120, 120, 0},
    {132, 464, 1, 2, 1, 120, 120, 0},
    {133, 710, 1, 1, 1, 240, 240, 0},
    {139, 461, 2, 2, 2, 180, 180, 0},
    {141, 802, 1, 1, 1, 360, 180, 300},
}};
constexpr std::size_t spell_that_minds_the_body = 132;
constexpr std::size_t body_type_that_summons_one = 116;

// 1.5C `0041c680`.
double scaled(double value, double for_a_level, const Summoner& by) {
    const double more = by.above < 0 ? value / 10.0 : for_a_level;
    return by.factor * std::max(value + by.above * more, value / 10.0);
}

const Kind* kind_of(std::size_t spell) {
    const auto kind = std::ranges::find(kinds, spell, &Kind::spell);
    return kind != kinds.end() ? &*kind : nullptr;
}

int more_of(const Kind& kind, const Summoner& by) {
    return kind.spell == spell_that_minds_the_body && by.body_type == body_type_that_summons_one ? 1 : kind.more;
}

double steam_seconds_for_a_player(const Kind& kind, const Summoner& by) {
    constexpr double stay_for_a_level = 6.0;
    return scaled(kind.steam_seconds, stay_for_a_level, by);
}

} // namespace

std::optional<SummoningRange> steam_summoning_range(std::size_t spell, const Summoner& by) {
    const auto* kind = kind_of(spell);
    if (kind == nullptr) {
        return std::nullopt;
    }
    auto who = by;
    who.above = std::max(by.above, 0);
    return SummoningRange{kind->count, kind->count + more_of(*kind, by) - 1,
                          static_cast<float>(steam_seconds_for_a_player(*kind, who))};
}

std::optional<Summoning> summoning(bool steam_version, std::size_t spell, const Summoner& by,
                                   std::minstd_rand& random) {
    constexpr int own_before_one_comes = 8;
    constexpr int all_before_one_comes = 14;
    constexpr int own_before_none_comes = 11;
    constexpr int all_before_none_comes = 17;
    constexpr double stay_for_a_level = 60.0;
    constexpr double loyalty_for_a_level = 75.0;
    const auto* kind = kind_of(spell);
    if (kind == nullptr || (!steam_version && kind->seconds == 0)) {
        return std::nullopt;
    }
    auto who = by;
    who.above = steam_version || !by.is_player ? std::max(by.above, 0) : by.above;
    who.factor = by.is_player ? by.factor : 1.0F;

    Summoning made{.monster = kind->monster};
    const int drawn = kind->count + below(random, more_of(*kind, by));
    made.count = steam_version ? drawn : static_cast<int>(scaled(drawn, kind->step / 10.0, who));
    if (by.own > own_before_one_comes || by.of_players > all_before_one_comes) {
        made.count = 1;
    }
    if (made.count < 1 || by.own > own_before_none_comes || by.of_players > all_before_none_comes) {
        return std::nullopt;
    }
    if (!by.is_player) {
        made.seconds = static_cast<float>(steam_version ? kind->steam_seconds : kind->seconds);
    } else {
        made.seconds = static_cast<float>(steam_version ? steam_seconds_for_a_player(*kind, who)
                                                        : scaled(kind->seconds, stay_for_a_level, who));
    }
    if (!steam_version && by.is_player && kind->loyal_for > 0) {
        made.loyal_for = static_cast<float>(scaled(kind->loyal_for, loyalty_for_a_level, who));
    }
    if (steam_version) {
        // shortcut: rounded to a whole tenth, which is how the strength of a creature is saved; save the exact value
        // once a twentieth of a creature's strength matters.
        made.stronger =
            static_cast<int>(std::lround(who.factor * static_cast<float>(who.above) * (by.is_player ? 1.0F : 0.5F)));
    }
    return made;
}

bool breaks_free(std::minstd_rand& random) { return below(random, 10) == 0; }

} // namespace odl::rules
