#include "engine/rules/encounters.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace odl::rules {

namespace {

constexpr int hard = 2;
constexpr int hardest = 3;
constexpr std::int16_t body_type_of_the_rat = 21;

bool one_in(std::minstd_rand& random, int chances) { return below(random, chances) == 0; }

// The member's level is below the one at which the overworld stops sparing it.
bool is_spared(std::uint8_t segment, const Party& party) {
    return segment == data::EncounterTable::overworld_segment && party.level < 3;
}

} // namespace

data::SegmentEncounters Encounters::timing(data::SegmentEncounters of_segment) const {
    struct Added {
        std::int32_t wait, way, wait_after_fight, rest;
    };
    constexpr std::array<Added, 3> by_frequency{{{5000, 5120, 120000, 120000}, {}, {-2000, -3072, -60000, -60000}}};
    const auto& added = by_frequency[static_cast<std::size_t>(std::clamp(frequency_, 0, 2))];
    of_segment.wait += added.wait;
    of_segment.way += added.way;
    of_segment.wait_after_fight += added.wait_after_fight;
    of_segment.rest += added.rest;
    return of_segment;
}

bool Encounters::starts(std::uint8_t segment, bool with_terrain, const Party& party, int about, int fighting,
                        float since_rest, std::minstd_rand& random) const {
    if (about >= most_about || (is_spared(segment, party) && fighting > party.level)) {
        return false;
    }
    if (fighting > 0 && !one_in(random, (8 - party.members) * fighting)) {
        return false;
    }
    return static_cast<int>(since_rest) >= below(random, with_terrain ? (15 - party.members) * 4 : 35);
}

bool Encounters::minds_water(std::uint8_t segment) const {
    constexpr std::array<std::uint8_t, 6> segments{0, 44, 45, 47, 48, 49};
    return std::ranges::find(segments, segment) != segments.end() || (steam_version_ && segment == 1);
}

bool Encounters::brings_nearer(std::uint8_t segment, const formats::MonsterRecord& kind) const {
    return (kind.flags & formats::MonsterRecord::HidesInTheGround) != 0 && segment <= (steam_version_ ? 3 : 0);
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

Encounters::Plan Encounters::plan(std::uint8_t segment, const Party& party, const formats::MonsterRecord& first,
                                  bool for_an_event, int count, std::minstd_rand& random) const {
    Plan plan;
    plan.strength = one_in(random, 3) ? 0 : 1;
    if (one_in(random, 10) || (for_an_event && below(random, 100) > 90)) {
        ++plan.strength;
    }
    // shortcut: the creatures that members summoned add a third of their number in the Collector's Edition; count
    // them once members can summon.
    const int size = party.members + (steam_version_ && party.level > 4 && one_in(random, 5) ? 1 : 0);
    if (size > 1) {
        plan.strength += below(random, 2);
    }
    for (const int larger_than : {2, 4}) {
        if (size > larger_than && one_in(random, 2)) {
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
    if (is_spared(segment, party)) {
        const int most = party.level + below(random, 2) + std::max(party.experience / 500, 0) +
                         below(random, party.members) + (difficulty_ >= hard ? 1 : 0);
        plan.limit = std::clamp(most, 1, most_at_once);
    }
    if (first.body_type == body_type_of_the_rat && plan.limit < most_at_once) {
        ++plan.limit;
    }
    return plan;
}

int Encounters::group(const formats::MonsterRecord& kind, int strength, int members, std::minstd_rand& random) const {
    int size = roll(kind.group, random);
    if (kind.group.count * kind.group.sides + kind.group.base > 1 && strength > 1) {
        size += 1 + below(random, strength);
        if (strength > 2) {
            size += below(random, members + strength);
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
    const auto other = kind.companions[1] != 0 && one_in(random, 2) ? kind.companions[1] : kind.companions[0];
    return static_cast<std::uint16_t>(std::max<std::int16_t>(other, 0));
}

} // namespace odl::rules
