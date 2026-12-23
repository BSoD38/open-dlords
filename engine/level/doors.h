#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::level {

// A turning door's place counts this many to a full turn.
inline constexpr float door_places_per_turn = 1024.0F;
// An event gives a door's speed as what the door moves in this long (`0045ae10`).
inline constexpr float seconds_per_door_speed = 0.035F;

// Where a model of a level stands: a point p of the file is at turn · p + shift. The turn is a
// rotation.
struct ModelPlacement {
    std::array<float, 9> turn{1.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 1.0F}; // by rows
    formats::Vec3 shift;

    formats::Vec3 placed(const formats::Vec3& in_the_file) const;
    formats::Vec3 in_the_file(const formats::Vec3& placed) const;

    bool operator==(const ModelPlacement&) const = default;
};

// A model of a level that the game's events move.
struct Door {
    enum class Kind : std::uint8_t { Sliding = 1, Turning = 2 };

    std::uint32_t model = 0;
    // What an event names the door by, together with the level's slot in its segment.
    std::uint32_t id = 0;
    Kind kind = Kind::Sliding;
    // 0, 1 or 2 for x, y or z: what the door slides along or turns about.
    std::uint8_t axis = 0;
    // The door's place when it is open, its place when shut being 0: in level units along the
    // axis for a door that slides, in 1024ths of a turn about it for one that turns.
    float open_at = 0;
    // A point of the line that a turning door turns about.
    formats::Vec3 hinge;

    // Such a door has no open and no shut: whichever it is moved towards, it turns on the one
    // way and its place stays within one turn.
    bool turns_without_end() const;
    // The place of a door that was at `place` and has moved by `amount`, which is not negative.
    float nearer_open(float place, float amount) const;
    float nearer_shut(float place, float amount) const;

    ModelPlacement placement(float place) const;

    bool operator==(const Door&) const = default;
};

// The doors of a level in the order of its entities: as in the game, every entity that names a
// model. Throws a FormatError when one lacks what the game reads of it or holds what the game
// cannot use.
std::vector<Door> doors_of(const formats::LevelBsp& bsp);

// Where every model of a level stands when `places[i]` is the place of `doors[i]`.
std::vector<ModelPlacement> placements(const formats::LevelBsp& bsp, std::span<const Door> doors,
                                       std::span<const float> places);

} // namespace odl::level
