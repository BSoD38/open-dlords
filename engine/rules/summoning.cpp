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
    int loyal_seconds;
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
constexpr std::size_t body_checked_spell = 132;
constexpr std::size_t single_summon_body_type = 116;

// 1.5C `0041c680`.
double scaled(double value, double share_per_level, const Summoner& by) {
    const double more = by.above < 0 ? value / 10.0 : share_per_level;
    return by.factor * std::max(value + by.above * more, value / 10.0);
}

const Kind* kind_of(std::size_t spell) {
    const auto kind = std::ranges::find(kinds, spell, &Kind::spell);
    return kind != kinds.end() ? &*kind : nullptr;
}

int count_range(const Kind& kind, const Summoner& by) {
    return kind.spell == body_checked_spell && by.body_type == single_summon_body_type ? 1 : kind.more;
}

double steam_player_seconds(const Kind& kind, const Summoner& by) {
    constexpr double stay_per_level = 6.0;
    return scaled(kind.steam_seconds, stay_per_level, by);
}

} // namespace

std::optional<SummoningRange> steam_summoning_range(std::size_t spell, const Summoner& by) {
    const auto* kind = kind_of(spell);
    if (kind == nullptr) {
        return std::nullopt;
    }
    auto who = by;
    who.above = std::max(by.above, 0);
    return SummoningRange{kind->count, kind->count + count_range(*kind, by) - 1,
                          static_cast<float>(steam_player_seconds(*kind, who))};
}

std::optional<Summoning> summoning(bool steam_version, std::size_t spell, const Summoner& by,
                                   std::minstd_rand& random) {
    constexpr int max_own_for_several = 8;
    constexpr int max_side_for_several = 14;
    constexpr int max_own = 11;
    constexpr int max_side = 17;
    constexpr double stay_per_level = 60.0;
    constexpr double loyalty_per_level = 75.0;
    const auto* kind = kind_of(spell);
    if (kind == nullptr || (!steam_version && kind->seconds == 0)) {
        return std::nullopt;
    }
    auto who = by;
    who.above = steam_version || !by.is_player ? std::max(by.above, 0) : by.above;
    who.factor = by.is_player ? by.factor : 1.0F;

    Summoning made{.monster = kind->monster};
    const int drawn = kind->count + below(random, count_range(*kind, by));
    made.count = steam_version ? drawn : static_cast<int>(scaled(drawn, kind->step / 10.0, who));
    if (by.own > max_own_for_several || by.has_player_side > max_side_for_several) {
        made.count = 1;
    }
    if (made.count < 1 || by.own > max_own || by.has_player_side > max_side) {
        return std::nullopt;
    }
    if (!by.is_player) {
        made.seconds = static_cast<float>(steam_version ? kind->steam_seconds : kind->seconds);
    } else {
        made.seconds = static_cast<float>(steam_version ? steam_player_seconds(*kind, who)
                                                        : scaled(kind->seconds, stay_per_level, who));
    }
    if (!steam_version && by.is_player && kind->loyal_seconds > 0) {
        made.loyal_seconds = static_cast<float>(scaled(kind->loyal_seconds, loyalty_per_level, who));
    }
    if (steam_version) {
        // shortcut: rounded to a whole tenth, which is how the strength of a creature is saved; save the exact value
        // once a twentieth of a creature's strength matters.
        made.stronger =
            static_cast<int>(std::lround(who.factor * static_cast<float>(who.above) * (by.is_player ? 1.0F : 0.5F)));
    }
    return made;
}

bool roll_escape(std::minstd_rand& random) { return below(random, 10) == 0; }

} // namespace odl::rules
