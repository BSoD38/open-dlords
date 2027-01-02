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

// A light of a level as it affects the objects there, in level units.
struct PointLight {
    formats::Vec3 position;
    // Linear attenuation: full intensity at the light, none at this distance from it.
    float range = 0;
    Colour colour{1.0F, 1.0F, 1.0F};
    // A light of the level's files only lights what it has line of sight to. A light that a prop carries passes
    // through walls.
    bool occluded_by_walls = true;
    // The game keeps an object's special light apart from the others, as the main light, and gives the object a
    // specular highlight from it. The player's light is special.
    bool special = false;

    bool operator==(const PointLight&) const = default;
};

std::vector<PointLight> point_lights(const formats::LevelLights& lights);

// Returns the world position of a bone of a prop's model, in world units, or nothing when the model has no such bone.
using BonePosition = std::function<std::optional<formats::Vec3>(std::string_view bone)>;

// The lights that the game gives a prop of `kind` when it creates the prop (`0050e7e0`), from `table`: those that
// light the objects near the prop. A light at a bone that the prop's model does not have is skipped.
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
    // The object number of the prop that carries it, for one that was placed by hand on the overworld.
    std::uint32_t object = 0;

    bool operator==(const CarriedEmitter&) const = default;
};

// The emitter that a prop carries. Empty when the prop's kind names no emitter in `table`, or places it
// at a bone that the prop's model does not have. With `PlacedProp::emitter_stopped`, the emitter stays
// off until an event starts it.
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

// Same as `trace`, but faster when each line lies near the previous one: it tests only the level models around the
// lines. The level and the placements must outlive it and not change.
class NearbyTrace {
public:
    NearbyTrace(const formats::LevelBsp& bsp, std::span<const ModelPlacement> placements)
        : bsp_(&bsp), placements_(placements) {}

    formats::Vec3 operator()(const formats::Vec3& from, const formats::Vec3& to);

private:
    const formats::LevelBsp* bsp_;
    std::span<const ModelPlacement> placements_;
    // The models in `nearby_` are sufficient for lines inside this box.
    formats::Vec3 low_;
    formats::Vec3 high_;
    std::vector<std::size_t> nearby_;
    bool looked_ = false;
};

// What a light with linear attenuation contributes at the centre of an object that it reaches.
struct LightAtCentre {
    // At least the minimum range that a light is summed with.
    float range = 0;
    Colour colour{};
    // The length of the colour vector, which the game uses to pick an object's lights.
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
        // The light's contribution to the object at the light's full intensity.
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

// A light in range of an object's bounding sphere, and how much of it gets past the walls.
struct InReach {
    // Index into the lights given.
    std::size_t source = 0;
    // 1 with line of sight to the object's centre, 0 without.
    float share = 1.0F;

    bool operator==(const InReach&) const = default;
};

std::vector<InReach> lights_in_reach(std::span<const PointLight> lights, const formats::LevelBsp& bsp,
                                     const formats::Vec3& centre, float radius,
                                     std::span<const ModelPlacement> placements = {});

// Moves each share from its value in `before` towards its value in `now`, at a rate of the full range in
// `seconds_to_fade`, because a wall can block a light from one moment to the next. A light that is not in `before`
// keeps its share: it has just come into range, where it is dim.
inline constexpr float seconds_to_fade = 0.4F;
void fade(std::vector<InReach>& now, std::span<const InReach> before, float seconds);

// What an object takes of a special main light: of its colour, and of the ambient light that another main light
// would add. The player character takes less of the light and all of the ambient light (1.5C `00482b50`, Steam
// `0049a130`).
struct ShareOfSpecialLight {
    float light_factor = 1.0F;
    float ambient_factor = 0.7F;
};
constexpr ShareOfSpecialLight share_of_special_light(bool is_player) {
    return is_player ? ShareOfSpecialLight{0.7F, 1.0F} : ShareOfSpecialLight{};
}

// The lighting of an object from all the lights in reach, sorted by intensity at its centre, strongest first. The
// main light, the strongest special light if there is one, comes before all others. `is_player`: see
// `share_of_special_light`.
ObjectLighting lighting_by(std::span<const InReach> in_reach, std::span<const PointLight> lights,
                           const formats::Vec3& centre, float radius, const data::LightFactors& factors,
                           bool is_player = false);

ObjectLighting lighting_of(std::span<const PointLight> lights, const formats::LevelBsp& bsp,
                           const formats::Vec3& centre, float radius, const data::LightFactors& factors,
                           std::span<const ModelPlacement> placements = {});

} // namespace odl::level
