#pragma once

#include "engine/data/encounter_table.h"
#include "engine/data/segment_table.h"
#include "engine/formats/data_tables.h"

#include <cstdint>
#include <optional>
#include <random>

namespace odl::rules {

// The players as an encounter sees them: how many there are, and the level and experience of the one that it is for.
struct Players {
    int count = 1;
    int level = 1;
    std::int32_t experience = 0;
    // The creatures that they have summoned and that are still there.
    int summoned = 0;
};

// The rules of the creatures that the game spawns around the player, at random or for an event (1.5C `004653f0` and
// `00464540`, Steam `0047b810` and `0047a870`): docs/systems/random-encounters.md.
class Encounters {
public:
    // The most creatures spawned this way that are about at a time, and the most that a random encounter spawns.
    static constexpr int max_active = 25;
    static constexpr int max_per_encounter = 12;
    // A bystander starts no encounter while more bystanders than this are about.
    static constexpr int max_bystanders = 2;

    struct Plan {
        int strength = 0;
        // The number of creatures at which the encounter ends.
        int limit = max_per_encounter;
        // Whether `limit` is the count that an event asks for. Such an encounter goes on until that many are spawned.
        bool counted = false;
    };

    // `frequency` is the encounter option: 0 for fewer, 1 for the usual, 2 for more. `difficulty` is the monster
    // difficulty: 0 easy, 1 normal, 2 hard, 3 the hardest of the Steam version.
    explicit Encounters(bool steam_version, int frequency = 1, int difficulty = 1)
        : steam_version_(steam_version), frequency_(frequency), difficulty_(difficulty) {}

    // The settings of a segment with what the encounter option adds to each number.
    data::SegmentEncounters timing(data::SegmentEncounters timing_settings) const;
    // Whether a check starts an encounter. `about`: the creatures spawned this way that are there. `fighting`: those of
    // them that are no bystanders. `since_rest`: the seconds since the rest after the last encounter ran out.
    bool starts(std::uint8_t segment, bool with_terrain, const Players& players, int about, int fighting,
                float since_rest, std::minstd_rand& random) const;
    // Whether an encounter of this segment tells water from land.
    bool distinguishes_water(std::uint8_t segment) const;
    // Whether a monster that hides in the ground is put near the player in this segment.
    bool is_spawned_nearer(std::uint8_t segment, const formats::MonsterRecord& kind) const;
    // Draws the monster of a random encounter, 0 for none. `table` is the table of the place.
    std::uint16_t monster(const data::EncounterTable& tables, std::uint8_t table, std::uint8_t segment, bool in_water,
                          std::minstd_rand& random) const;
    // `first` is the monster of the first group. `count`: the creatures that an event asks for, 0 for no count.
    Plan plan(std::uint8_t segment, const Players& players, const formats::MonsterRecord& first, bool is_for_event,
              int count, std::minstd_rand& random) const;
    // How many creatures of a monster come in a group, the first included.
    int group(const formats::MonsterRecord& kind, int strength, int players, std::minstd_rand& random) const;
    // The monster of the group after the `groups` spawned so far, 0 where the record names none. Nothing when the
    // monster's chance for another group fails.
    std::optional<std::uint16_t> companion(const formats::MonsterRecord& kind, int strength, int groups,
                                           std::minstd_rand& random) const;

private:
    bool steam_version_;
    int frequency_;
    int difficulty_;
};

} // namespace odl::rules
