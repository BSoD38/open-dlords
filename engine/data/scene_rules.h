#pragma once

#include "engine/data/source_id.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/scene_tables.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

enum PoolKind : std::uint8_t { PoolHeals, PoolHurts, PoolPoisons, pool_kinds };
enum FireKind : std::uint8_t { FireBurns, FireHeals, FireBurnsAtAnyDistance, FirePoisons, FireKills, fire_kinds };

// A damaging or healing area effect that an event applies to a player character standing in it.
struct Hazard {
    // A PoolKind or a FireKind.
    std::uint8_t kind = 0;
    // The level of the poison.
    std::uint8_t level = 0;
    // Milliseconds between two applications to a player.
    std::uint32_t interval = 0;
    formats::Dice damage;

    bool operator==(const Hazard&) const = default;
};

struct BeamKind {
    float half_width = 0;
    std::array<std::uint8_t, 3> colour{};
    std::uint8_t opacity = 0;

    bool operator==(const BeamKind&) const = default;
};

// Numbers of MONSOUND.DAT, 0 for none.
struct DoorSounds {
    std::uint16_t moving = 0;
    std::uint16_t arrival = 0;

    bool operator==(const DoorSounds&) const = default;
};

// The chessmen puzzle of segment 45: positions relative to the origin of its first level.
struct ChessPuzzle {
    static constexpr std::size_t men = 4;
    static constexpr std::size_t squares_per_man = 4;

    std::array<formats::Vec3, men> men_start;
    std::array<formats::Vec3, 8> party_start;
    std::array<std::array<formats::Vec3, squares_per_man>, men> squares;

    bool operator==(const ChessPuzzle&) const = default;
};

// A ladder that a player climbs. Each place is that of the player's feet, from the origin of the level. On the
// overworld the heights count from the first prop.
struct Ladder {
    std::uint8_t segment = 0;
    // The props that are the ladder.
    std::vector<formats::SceneObjectId> props;
    // Straight below `top`.
    formats::Vec3 bottom;
    formats::Vec3 top;
    // Where the player stands once it has left the ladder at its top.
    formats::Vec3 beside_the_top;

    bool makes_sense() const;
    bool operator==(const Ladder&) const = default;
};

// A door, a gate or a stair that has a text of its own, which says where it leads.
struct Passage {
    std::uint8_t segment = 0;
    // On the overworld the number of a placement.
    formats::SceneObjectId prop;
    // Of D6STRING.DAT.
    std::uint16_t string = 0;

    bool makes_sense() const;
    bool operator==(const Passage&) const = default;
};

// Tables used by event instructions, by the trap screen, by ladders and by the names of passages. The importer takes
// them from the game executable.
struct SceneRules {
    static constexpr std::string_view file_name = "scene_rules.odl";
    static constexpr std::size_t trap_effects = 14;
    static constexpr std::size_t symbols = 9;
    static constexpr std::size_t symbols_per_effect = 5;
    static constexpr std::size_t max_rows = 256;
    static constexpr std::uint16_t last_sound = 1023;
    static constexpr std::size_t other_passage_strings = 6;

    SourceId source;
    std::vector<Hazard> pools;
    std::vector<Hazard> fires;
    // The symbols that each trap effect requires, one bit each. Effect 0 is a lock, which has none of its own.
    std::array<std::uint16_t, trap_effects> trap_symbols{};
    std::vector<BeamKind> beams;
    // Indexed by the row that an instruction names. Row 0 is silent.
    std::vector<DoorSounds> door_sounds;
    ChessPuzzle chess;
    std::vector<Ladder> ladders;
    std::vector<Passage> passages;
    // The strings of D6STRING.DAT that replace those of some passages by the flags of their segment, from number 1:
    // docs/formats/tables/scene-tables.md.
    std::array<std::uint16_t, other_passage_strings> other_strings_of_passages{};

    static SceneRules parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
    // Throws a FormatError for an invalid table.
    void require_sense() const;

    bool operator==(const SceneRules&) const = default;
};

} // namespace odl::data
