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

// A light of a level as it lights the objects there, in level units.
struct PointLight {
    formats::Vec3 position;
    // Linear attenuation: full intensity at the light, none at this distance from it.
    float range = 0;
    Colour colour{1.0F, 1.0F, 1.0F};
    // A light of the level's files lights only what it has line of sight to. One that a prop
    // carries lights through walls.
    bool occluded_by_walls = true;
    // The game keeps a special light on an object besides the others, as the main one, and
    // gives the object a specular highlight from it. The party's light is one.
    bool special = false;

    bool operator==(const PointLight&) const = default;
};

std::vector<PointLight> point_lights(const formats::LevelLights& lights);

// Gives the world-space position of a bone of a prop's model, in world units, if the model has it.
using BonePosition = std::function<std::optional<formats::Vec3>(std::string_view bone)>;

// The lights that the game gives a prop of `kind` when it makes the prop (`0050e7e0`), as `table`
// has them: those that light the objects near the prop. A light at a bone that the prop's model
// does not have is skipped.
std::vector<PointLight> carried_lights(const data::PropLightTable& table, const PlacedProp& prop,
                                       const formats::PropRecord& kind, const BonePosition& bone_position);

// Likewise the lights that the game bakes into the walls' lightmaps around the prop when it makes it.
std::vector<WallLight> wall_lights(const data::PropLightTable& table, const PlacedProp& prop,
                                   const formats::PropRecord& kind, const BonePosition& bone_position);

// The particle emitter that the game gives a prop when it makes the prop.
struct CarriedEmitter {
    // In world units.
    formats::Vec3 position;
    data::PropEmitterSetup setup;

    bool operator==(const CarriedEmitter&) const = default;
};

// Nothing for a prop whose kind names no emitter that `table` has, for one whose emitter is
// stopped, and for an emitter at a bone that the prop's model does not have.
std::optional<CarriedEmitter> carried_emitter(const data::PropLightTable& table, const PlacedProp& prop,
                                              const formats::PropRecord& kind, const BonePosition& bone_position);

// Line of sight: whether no solid of the level lies between two points. `placements[i]` is the
// transform of model i of the level; a model without one is where the file has it, a door shut.
bool has_line_of_sight(const formats::LevelBsp& bsp, const formats::Vec3& from, const formats::Vec3& to,
                       std::span<const ModelPlacement> placements = {});

// Line trace: the point where the line from one point to another first hits a solid of the
// level, or `to` when it hits nothing.
formats::Vec3 trace(const formats::LevelBsp& bsp, const formats::Vec3& from, const formats::Vec3& to,
                    std::span<const ModelPlacement> placements = {});

// Traces as `trace` does, faster when each line lies near the one before: it tests only the
// models of the level around them. The level and the placements must outlive it unchanged.
class NearbyTrace {
public:
    NearbyTrace(const formats::LevelBsp& bsp, std::span<const ModelPlacement> placements)
        : bsp_(&bsp), placements_(placements) {}

    formats::Vec3 operator()(const formats::Vec3& from, const formats::Vec3& to);

private:
    const formats::LevelBsp* bsp_;
    std::span<const ModelPlacement> placements_;
    // The box of the lines that the models in `nearby_` are enough for.
    formats::Vec3 low_;
    formats::Vec3 high_;
    std::vector<std::size_t> nearby_;
    bool looked_ = false;
};

// What a light with linear attenuation gives at the centre of an object it reaches.
struct LightAtCentre {
    // At least the shortest range that a light is summed with.
    float range = 0;
    Colour colour{};
    // The length of the colour, by which the game picks an object's lights.
    float strength = 0;
};

std::optional<LightAtCentre> light_at(const formats::Vec3& position, float range, const Colour& colour,
                                      const formats::Vec3& centre, float radius, float min_range);

// The lighting of one object in a level, to be summed as docs/systems/model-drawing.md has it.
struct ObjectLighting {
    struct Light {
        // Index into the level's lights.
        std::size_t source = 0;
        float range = 0;
        // What the object takes of the light at the light's full intensity.
        Colour colour{};

        bool operator==(const Light&) const = default;
    };

    // The main light first.
    std::vector<Light> lights;
    Colour ambient{};
    // The colour of the object's specular highlight from the main light: zero unless that light
    // is a special one.
    Colour specular{};

    bool operator==(const ObjectLighting&) const = default;
};

// The game lights an object by the most intense lights that are in range of it and have line of
// sight to its centre, and by a special light besides.
inline constexpr std::size_t max_lights_per_object = 2;

// Selects the lights of an object by its bounding sphere, as the game does before it draws the
// object. Among lights of equal intensity the earlier of the level comes first. Of the special
// lights the most intense is kept as such.
ObjectLighting lighting_of(std::span<const PointLight> lights, const formats::LevelBsp& bsp,
                           const formats::Vec3& centre, float radius, const data::LightFactors& factors,
                           std::span<const ModelPlacement> placements = {});

// The same once the lights of a frame have joined those of the level, of which `chosen` is what
// `lighting_of` gave the object. A source past the level's lights is one of `of_the_frame`,
// counted from the level's last.
ObjectLighting lighting_with(std::span<const PointLight> of_the_frame, std::span<const PointLight> lights,
                             const ObjectLighting& chosen, const formats::LevelBsp& bsp, const formats::Vec3& centre,
                             float radius, const data::LightFactors& factors,
                             std::span<const ModelPlacement> placements = {});

} // namespace odl::level
