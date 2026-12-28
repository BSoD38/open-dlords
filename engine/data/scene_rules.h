#pragma once

#include "engine/data/source_id.h"
#include "engine/formats/data_tables.h"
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

// What an event has act on a member of the party who stands in it.
struct Hazard {
    // A PoolKind or a FireKind.
    std::uint8_t kind = 0;
    // Of the poison.
    std::uint8_t level = 0;
    // Milliseconds from one time that it acts on a member to the next.
    std::uint32_t interval = 0;
    formats::Dice harm;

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
    std::uint16_t way = 0;
    std::uint16_t arrival = 0;

    bool operator==(const DoorSounds&) const = default;
};

// The places of the chessmen of segment 45, from the origin of its first level.
struct ChessPuzzle {
    static constexpr std::size_t men = 4;
    static constexpr std::size_t squares_per_man = 4;

    std::array<formats::Vec3, men> men_start;
    std::array<formats::Vec3, 8> party_start;
    std::array<std::array<formats::Vec3, squares_per_man>, men> squares;

    bool operator==(const ChessPuzzle&) const = default;
};

// The tables that the instructions of the events and the screen of a trap go by, which the
// importer takes from the game executable.
struct SceneRules {
    static constexpr std::string_view file_name = "scene_rules.odl";
    static constexpr std::size_t trap_effects = 14;
    static constexpr std::size_t symbols = 9;
    static constexpr std::size_t symbols_per_effect = 5;
    static constexpr std::size_t max_rows = 256;
    static constexpr std::uint16_t last_sound = 1023;

    SourceId source;
    std::vector<Hazard> pools;
    std::vector<Hazard> fires;
    // The symbols that a trap of each effect asks for, a bit for each. Effect 0 is a lock, which has none
    // of its own.
    std::array<std::uint16_t, trap_effects> trap_symbols{};
    std::vector<BeamKind> beams;
    // By the row that an instruction names. Row 0 is silent.
    std::vector<DoorSounds> door_sounds;
    ChessPuzzle chess;

    static SceneRules parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
    // Throws a FormatError for a table that makes no sense.
    void require_sense() const;

    bool operator==(const SceneRules&) const = default;
};

} // namespace odl::data
