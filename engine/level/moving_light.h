#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/vec3.h"
#include "engine/level/doors.h"
#include "engine/level/lighting.h"

#include <cstddef>
#include <span>

namespace odl::level {

// The point `distance` away from `from` along (sin heading, 0, cos heading).
formats::Vec3 towards(const formats::Vec3& from, float heading, float distance);
// The position of a player character's light for lighting objects, when nothing is in the way: at `distance` from the
// head, turned a little to the side of the direction to the camera.
formats::Vec3 player_light_position(const formats::Vec3& head, const formats::Vec3& camera, float distance);

// A light that the game applies to the walls around it for one frame (`0044e500`), in level units.
struct MovingLight {
    formats::Vec3 position;
    float radius = 0;
    // How much of the range lost to the light's distance from a wall's plane is given back to that wall.
    float extra = 0;
    Colour colour{};

    // The light's contribution at a point of a face, as described in docs/systems/level-drawing.md: the face shows it
    // wherever it is brighter than the face's own light. `plane` and `axes` are the face's, transformed like the
    // face's model.
    Colour on(const formats::LevelBsp::Plane& plane, const formats::LightmapAxes& axes,
              const formats::Vec3& point) const;

    bool operator==(const MovingLight&) const = default;
};

// The maximum number of moving lights the game keeps for a frame.
inline constexpr std::size_t max_moving_lights = 31;

// The light that each player character carries through a level (`0043a030`).
struct PlayerLight {
    static constexpr float radius = 384.0F;
    // The game picks one of this many intensities for every frame.
    static constexpr unsigned flickers = 8;

    Colour colour{};

    // The light on the walls: in front of the player, who is at `feet` and faces along (sin heading, 0, cos heading),
    // and no farther than the level's solids let it.
    MovingLight on_walls(const formats::LevelBsp& bsp, const formats::Vec3& feet, float heading, unsigned flicker,
                         std::span<const ModelPlacement> placements = {}) const;
    // The light on the objects around, which is a special light: above the player's head and a little to the side of
    // the direction to the camera position `camera`.
    PointLight on_objects(const formats::LevelBsp& bsp, const formats::Vec3& feet, const formats::Vec3& camera,
                          std::span<const ModelPlacement> placements = {}) const;
};

// The releases differ in the light's colour alone.
inline constexpr PlayerLight collectors_player_light{{1.0F, 224.0F / 255.0F, 180.0F / 255.0F}};
inline constexpr PlayerLight steam_player_light{{1.0F, 224.0F / 255.0F, 224.0F / 255.0F}};

} // namespace odl::level
