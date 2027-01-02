#include "engine/rules/encounters.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace odl::rules {

namespace {

constexpr int hard = 2;
constexpr int hardest = 3;
constexpr std::int16_t rat_body_type = 21;

bool is_one_in(std::minstd_rand& random, int chances) { return below(random, chances) == 0; }

// The player's level is below the one at which the overworld stops sparing it.
bool is_spared(std::uint8_t segment, const Players& players) {
    return segment == data::EncounterTable::overworld_segment && players.level < 3;
}

} // namespace

data::SegmentEncounters Encounters::timing(data::SegmentEncounters timing_settings) const {
    struct Added {
        std::int32_t wait, distance, wait_after_fight, rest;
    };
    constexpr std::array<Added, 3> by_frequency{{{5000, 5120, 120000, 120000}, {}, {-2000, -3072, -60000, -60000}}};
    const auto& added = by_frequency[static_cast<std::size_t>(std::clamp(frequency_, 0, 2))];
    timing_settings.wait += added.wait;
    timing_settings.distance += added.distance;
    timing_settings.wait_after_fight += added.wait_after_fight;
    timing_settings.rest += added.rest;
    return timing_settings;
}

bool Encounters::starts(std::uint8_t segment, bool with_terrain, const Players& players, int about, int fighting,
                        float since_rest, std::minstd_rand& random) const {
    if (about >= max_active || (is_spared(segment, players) && fighting > players.level)) {
        return false;
    }
    if (fighting > 0 && !is_one_in(random, (8 - players.count) * fighting)) {
        return false;
    }
    return static_cast<int>(since_rest) >= below(random, with_terrain ? (15 - players.count) * 4 : 35);
}

bool Encounters::distinguishes_water(std::uint8_t segment) const {
    constexpr std::array<std::uint8_t, 6> segments{0, 44, 45, 47, 48, 49};
    return std::ranges::find(segments, segment) != segments.end() || (steam_version_ && segment == 1);
}

bool Encounters::is_spawned_nearer(std::uint8_t segment, const formats::MonsterRecord& kind) const {
    return (kind.flags & formats::MonsterRecord::HidesUnderground) != 0 && segment <= (steam_version_ ? 3 : 0);
}

std::uint16_t Encounters::monster(const data::EncounterTable& tables, std::uint8_t table, std::uint8_t segment,
                                  bool in_water, std::minstd_rand& random) const {
    const auto column = data::EncounterTable::column_for(below(random, 100));
    if (in_water) {
        const auto& rows = tables.water_tables[data::EncounterTable::water_table_of(segment)];
        return rows[static_cast<std::size_t>(below(random, static_cast<int>(rows.size())))][column];
    }
    if (table == 0 || table >= tables.tables.size()) {
        return 0;
    }
    const auto& rows = tables.tables[table];
    return rows[static_cast<std::size_t>(below(random, static_cast<int>(rows.size())))][column];
}

Encounters::Plan Encounters::plan(std::uint8_t segment, const Players& players, const formats::MonsterRecord& first,
                                  bool is_for_event, int count, std::minstd_rand& random) const {
    Plan plan;
    plan.strength = is_one_in(random, 3) ? 0 : 1;
    if (is_one_in(random, 10) || (is_for_event && below(random, 100) > 90)) {
        ++plan.strength;
    }
    const int more = steam_version_ ? (players.level > 4 && is_one_in(random, 5) ? 1 : 0) : players.summoned / 3;
    const int size = players.count + more;
    if (size > 1) {
        plan.strength += below(random, 2);
    }
    for (const int group_limit : {2, 4}) {
        if (size > group_limit && is_one_in(random, 2)) {
            plan.strength += below(random, 2);
        }
    }
    if (difficulty_ < 1) {
        plan.strength /= 2;
    } else {
        plan.strength += (difficulty_ >= hard ? 1 : 0) + (steam_version_ && difficulty_ >= hardest ? 1 : 0);
    }
    if (count > 0) {
        plan.limit = count + (count > 1 ? below(random, size) : 0);
        plan.counted = true;
        return plan;
    }
    if (is_spared(segment, players)) {
        const int max_count = players.level + below(random, 2) + std::max(players.experience / 500, 0) +
                              below(random, players.count) + (difficulty_ >= hard ? 1 : 0);
        plan.limit = std::clamp(max_count, 1, max_per_encounter);
    }
    if (first.body_type == rat_body_type && plan.limit < max_per_encounter) {
        ++plan.limit;
    }
    return plan;
}

int Encounters::group(const formats::MonsterRecord& kind, int strength, int players, std::minstd_rand& random) const {
    int size = roll(kind.group, random);
    if (kind.group.count * kind.group.sides + kind.group.base > 1 && strength > 1) {
        size += 1 + below(random, strength);
        if (strength > 2) {
            size += below(random, players + strength);
        }
    }
    return size;
}

std::optional<std::uint16_t> Encounters::companion(const formats::MonsterRecord& kind, int strength, int groups,
                                                   std::minstd_rand& random) const {
    const int chance = kind.companion_chance == 0 || kind.companion_chance == 100
                           ? kind.companion_chance
                           : kind.companion_chance + (strength - groups) * 10;
    if (below(random, 100) >= chance) {
        return std::nullopt;
    }
    const auto other = kind.companions[1] != 0 && is_one_in(random, 2) ? kind.companions[1] : kind.companions[0];
    return static_cast<std::uint16_t>(std::max<std::int16_t>(other, 0));
}

} // namespace odl::rules
