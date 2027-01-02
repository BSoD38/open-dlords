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
enum FireKind : std::uint8_t { FireBurns, FireHeals, UnlimitedFireRange, FirePoisons, FireKills, fire_kinds };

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
    formats::Vec3 top_exit;

    bool is_plausible() const;
    bool operator==(const Ladder&) const = default;
};

// A door, a gate or a stair that has a text of its own, which says where it leads.
struct Passage {
    std::uint8_t segment = 0;
    // On the overworld the number of a placement.
    formats::SceneObjectId prop;
    // Of D6STRING.DAT.
    std::uint16_t string = 0;

    bool is_plausible() const;
    bool operator==(const Passage&) const = default;
};

// A prop that spins for as long as a state flag of its segment is set. It speeds up, slows down, stops on a quarter
// turn and stays open for a while: then it can be used, and it launches an effect from each of its sockets.
struct Spinner {
    static constexpr std::size_t max_sockets = 3;

    std::uint8_t segment = 0;
    formats::SceneObjectId prop;
    // A state flag of the segment. With 0 the prop always spins.
    std::uint8_t flag = 0;
    // What it launches: the kind of effect, the sound of MONSOUND.DAT and the first number of the spell's record, each
    // 0 for none.
    std::uint8_t effect = 0;
    std::uint16_t sound = 0;
    std::uint16_t spell = 0;
    // In milliseconds: it spins for `spin_time` and for up to `extra_spin_time` more, and is open for `open_time`.
    std::uint32_t spin_time = 0;
    std::uint32_t extra_spin_time = 0;
    std::uint32_t open_time = 0;
    // In units of angle a second, 1024 to a full turn.
    float top_speed = 0;
    // Numbers of `AttachmentTable::sockets`, 0 for none.
    std::array<std::uint8_t, max_sockets> sockets{};

    bool is_plausible() const;
    bool operator==(const Spinner&) const = default;
};

// A box that moves the player whose feet are in it: docs/systems/force-areas.md.
struct ForceArea {
    enum class Kind : std::uint8_t {
        // Carries the player to `waypoint` at `speed`.
        Carry = 1,
        // Throws the player to `waypoint` at `speed` with `sound`, also after the player has left the box.
        Throw,
        // The fall of the player speeds up sooner.
        Downdraft,
        // Turns the player round the middle of the box and drives the player out of it, within `radius` of that middle.
        Whirl,
        // Pulls the player to `point`, whose height counts from the feet of the player, ever faster.
        Pull,
        // Pushes the player away from `point`, within `radius` of it.
        Repel,
    };

    std::uint8_t segment = 0;
    // From 1, and `formats::SceneBounds::terrain` on the overworld.
    std::int16_t level = formats::SceneBounds::terrain;
    Kind kind = Kind::Carry;
    // From the origin of the level.
    formats::Vec3 min;
    formats::Vec3 max;
    // The id of a waypoint of the level.
    std::uint16_t waypoint = 0;
    // Of MONSOUND.DAT, 0 for none.
    std::uint16_t sound = 0;
    // In world units a second. Whirl: units of angle a second, 1024 to a full turn. Whirl and Repel reach twice this
    // at their middle. Pull: what its speed gains in two seconds.
    float speed = 0;
    float radius = 0;
    formats::Vec3 point{};

    bool is_plausible() const;
    bool operator==(const ForceArea&) const = default;
};

// A prop that takes a player to another of its kind: docs/systems/moon-bridge.md.
struct MoonBridge {
    static constexpr std::uint8_t rune_count = 9;

    std::uint8_t segment = 0;
    // From 1, and `formats::SceneBounds::terrain` on the overworld.
    std::int16_t level = formats::SceneBounds::terrain;
    // A state flag of segment 0: nobody arrives at the bridge while the flag is set. 0 for none.
    std::uint8_t blocking_flag = 0;
    // On the overworld the number of a placement.
    formats::SceneObjectId prop;
    // Each below `rune_count`: chosen in this order, the three runes lead to the bridge.
    std::array<std::uint8_t, 3> runes{};
    // Of D6ITEMS.DAT, 0 for none: a player who carries the item learns the bridge at any other bridge.
    std::uint16_t teaching_item = 0;
    // Where a player arrives, from the origin of the level.
    formats::Vec3 arrival;

    bool is_plausible() const;
    bool operator==(const MoonBridge&) const = default;
};

// Tables used by event instructions, by the trap screen, by ladders, by the names of passages, by the props that
// spin, by the areas that move the player and by the Moon Bridges. The importer takes them from the game executable.
struct SceneRules {
    static constexpr std::string_view file_name = "scene_rules.odl";
    static constexpr std::size_t trap_effects = 14;
    static constexpr std::size_t symbols = 9;
    static constexpr std::size_t symbols_per_effect = 5;
    static constexpr std::size_t max_rows = 256;
    static constexpr std::uint16_t last_sound = 1023;
    static constexpr std::size_t other_passage_strings = 6;
    // A byte of the character has one bit for each: `rules::MoonBridgeChoice::known_bridges_quest`.
    static constexpr std::size_t max_moon_bridges = 8;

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
    std::vector<Spinner> spinners;
    std::vector<ForceArea> force_areas;
    std::vector<MoonBridge> moon_bridges;

    static SceneRules parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
    // Throws a FormatError for an invalid table.
    void require_sense() const;

    bool operator==(const SceneRules&) const = default;
};

} // namespace odl::data
