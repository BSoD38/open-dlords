#pragma once

#include "engine/data/prop_light_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/vec3.h"
#include "engine/level/doors.h"
#include "engine/level/props.h"
#include "engine/level/wall_light.h"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace odl::level {

// Red, green and blue, 1 being full.
using Colour = std::array<float, 3>;

// A light of a level as it lights what stands there, in level units.
struct PointLight {
    formats::Vec3 position;
    // Its strength falls evenly from full at the light to nothing this far from it.
    float range = 0;
    Colour colour{1.0F, 1.0F, 1.0F};
    // A light of the level's files lights only what it sees. One that a prop carries lights
    // through walls.
    bool hidden_by_walls = true;
    // The game keeps a special light on a thing besides the others, as the main one, and has
    // the thing mirror it. The party's light is one.
    bool special = false;

    bool operator==(const PointLight&) const = default;
};

std::vector<PointLight> point_lights(const formats::LevelLights& lights);

// Gives where a bone of a prop's model is in the world, in world units, if the model has it.
using BonePlace = std::function<std::optional<formats::Vec3>(std::string_view bone)>;

// The lights that the game gives a prop of `kind` when it makes the prop (`0050e7e0`), as `table`
// has them: those that light the things near the prop. A light at a bone that the prop's model
// does not have is left out.
std::vector<PointLight> carried_lights(const data::PropLightTable& table, const PlacedProp& prop,
                                       const formats::PropRecord& kind, const BonePlace& bone_place);

// Likewise the lights that the game paints on the walls around the prop when it makes it.
std::vector<WallLight> wall_lights(const data::PropLightTable& table, const PlacedProp& prop,
                                   const formats::PropRecord& kind, const BonePlace& bone_place);

// Whether nothing solid of the level stands between two points. `placements[i]` is where model i
// of the level stands; a model without one stands as the file has it, a door shut.
bool sees(const formats::LevelBsp& bsp, const formats::Vec3& from, const formats::Vec3& to,
          std::span<const ModelPlacement> placements = {});

// How far a straight way from one point to another gets before it meets something solid of the
// level: `to` when nothing stands between.
formats::Vec3 reached(const formats::LevelBsp& bsp, const formats::Vec3& from, const formats::Vec3& to,
                      std::span<const ModelPlacement> placements = {});

// The light on one thing in a level, to be summed as docs/systems/model-drawing.md has it.
struct ObjectLighting {
    struct Light {
        // Which of the level's lights.
        std::size_t source = 0;
        float range = 0;
        // What the thing takes of the light where the light is at full strength.
        Colour colour{};

        bool operator==(const Light&) const = default;
    };

    // The main light first.
    std::vector<Light> lights;
    Colour ambient{};
    // What the thing adds where it mirrors the main light towards the eye: nothing unless that
    // light is a special one.
    Colour highlight{};

    bool operator==(const ObjectLighting&) const = default;
};

// The game lights a thing by the strongest lights that reach it and see its centre, and by a
// special light besides.
inline constexpr std::size_t lights_on_a_thing = 2;

// Chooses the lights of a thing the game takes for a ball, as the game does before it draws the
// thing. Among lights of one strength the earlier of the level comes first. Of the special
// lights the strongest is kept as such.
ObjectLighting lighting_of(std::span<const PointLight> lights, const formats::LevelBsp& bsp,
                           const formats::Vec3& centre, float radius, const data::LightFactors& factors,
                           std::span<const ModelPlacement> placements = {});

} // namespace odl::level
