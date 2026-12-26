#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/vec3.h"
#include "engine/level/doors.h"
#include "engine/level/lighting.h"

#include <cstddef>
#include <span>

namespace odl::level {

// The point `distance` away from another along (sin heading, 0, cos heading).
formats::Vec3 towards(const formats::Vec3& from, float heading, float distance);
// Where the light of a party member is for the objects around, when nothing is in its way: a step
// to the side of the direction from the head to the camera.
formats::Vec3 beside_the_head(const formats::Vec3& head, const formats::Vec3& camera, float distance);

// A light that the game applies to the walls around it for one frame (`0044e500`), in level units.
struct MovingLight {
    formats::Vec3 position;
    float radius = 0;
    // What a wall gets back of the range it loses by the light's distance from its plane.
    float extra = 0;
    Colour colour{};

    // What a point of a face takes of the light, as docs/systems/level-drawing.md has it: the
    // face shows it wherever it exceeds the face's own light. `plane` and `axes` are those of
    // the face, transformed as the face's model is.
    Colour on(const formats::LevelBsp::Plane& plane, const formats::LightmapAxes& axes,
              const formats::Vec3& point) const;

    bool operator==(const MovingLight&) const = default;
};

// The game keeps no more of them for a frame.
inline constexpr std::size_t max_moving_lights = 31;

// The light that each member of the party carries through a level (`0043a030`).
struct PartyLight {
    static constexpr float radius = 384.0F;
    // The game takes one of this many intensities anew for every frame.
    static constexpr unsigned flickers = 8;

    Colour colour{};

    // The light on the walls: in front of the member, who is at `feet` and faces along
    // (sin heading, 0, cos heading), and no farther than the level's solids let it.
    MovingLight on_walls(const formats::LevelBsp& bsp, const formats::Vec3& feet, float heading, unsigned flicker,
                         std::span<const ModelPlacement> placements = {}) const;
    // The light on the objects around, a special one: over the member's head and a step to the
    // side of the direction to `camera`, the camera position.
    PointLight on_objects(const formats::LevelBsp& bsp, const formats::Vec3& feet, const formats::Vec3& camera,
                          std::span<const ModelPlacement> placements = {}) const;
};

// The releases differ in the light's colour alone.
inline constexpr PartyLight collectors_party_light{{1.0F, 224.0F / 255.0F, 180.0F / 255.0F}};
inline constexpr PartyLight steam_party_light{{1.0F, 224.0F / 255.0F, 224.0F / 255.0F}};

} // namespace odl::level
