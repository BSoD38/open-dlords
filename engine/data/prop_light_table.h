#pragma once

#include "engine/data/model_table.h"
#include "engine/data/source_id.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// A point that the game computes for a prop of one kind when it spawns the prop. Lengths are in world units.
struct PropAnchor {
    // The prop's record number in D6PROP.DAT.
    std::uint16_t kind = 0;
    // The point is `bone_share` times the position of a bone of the prop's model, plus `prop_share` times the prop's
    // position, plus the offsets below. An empty `bone` means no bone.
    std::string bone;
    float bone_share = 0;
    float prop_share = 0;
    // In world space, Y up.
    formats::Vec3 offset;
    // Added along the up axis, per unit of the kind's height.
    float rise_by_height = 0;
    // With `a` the prop's Y angle: `ahead` along (sin a, 0, cos a), `aside` along (cos a, 0, -sin a).
    float ahead = 0;
    float aside = 0;

    bool operator==(const PropAnchor&) const = default;
};

// A light that the game creates at an anchor when it spawns a prop of one kind.
struct PropLight : PropAnchor {
    // Created only when the kind's record names an emitter.
    bool with_emitter = false;
    std::array<std::uint8_t, 3> colour{};
    // Linear attenuation: full intensity at the light, none at this distance from it.
    float range = 0;
    // True: baked once into the lightmap of the level's walls around the prop. False: lights nearby objects for as
    // long as the prop exists.
    bool on_walls = false;

    bool operator==(const PropLight&) const = default;
};

// How the game creates the emitter that a prop kind's record names by number.
struct PropEmitterSetup {
    // An emitter kind of the effect table.
    std::uint16_t kind = 0;
    float scale = 1.0F;
    // Effect texture numbers, each replacing the kind's texture in the same slot.
    std::array<std::optional<std::uint16_t>, 3> textures{};

    bool operator==(const PropEmitterSetup&) const = default;
};

// The lights and emitters of props, and the prop kinds with their own lighting rules. The importer takes them from
// the game executable.
struct PropLightTable {
    static constexpr std::string_view file_name = "prop_lights.odl";
    static constexpr std::size_t max_lights = 4096;
    static constexpr std::size_t max_bone_length = 31;
    static constexpr std::size_t max_kinds = 4096;
    static constexpr std::size_t max_emitter_setups = 255;
    // The game's scales are at most 4. The limit keeps an emitter's scaled values within integer range.
    static constexpr float max_emitter_scale = 100.0F;

    SourceId source;
    // Sorted by kind. The lights of one kind are in the order that the game creates them.
    std::vector<PropLight> lights;
    // The light factors of every object, except props of the kinds listed below.
    LightFactors usual;
    // The prop kinds that the game lights with their model's light factors where there is no terrain, in ascending
    // order.
    std::vector<std::uint16_t> model_lit_kinds;
    // The kinds that get no specular highlight there, in ascending order. None is in both lists.
    std::vector<std::uint16_t> without_specular;
    // The same two lists for places with terrain, where the game uses different kinds.
    std::vector<std::uint16_t> outdoor_model_lit_kinds;
    std::vector<std::uint16_t> outdoors_without_highlight;
    // Emitter positions for the kinds whose emitter is not at the prop's position. Ascending by kind, one per kind.
    std::vector<PropAnchor> emitter_anchors;
    // Indexed by the emitter number in a prop's record; numbers start at 1.
    std::vector<PropEmitterSetup> emitter_setups;

    // The lights of a kind. With `has_emitter`, this includes the lights that need an emitter.
    std::vector<PropLight> of(std::uint16_t kind, bool has_emitter) const;
    // The light factors of a prop where there is no terrain.
    LightFactors factors_of(std::uint16_t kind, const Model& model) const;
    PropAnchor emitter_anchor(std::uint16_t kind) const;
    // Empty for a number that names no emitter.
    std::optional<PropEmitterSetup> emitter_setup(int number) const;

    static bool valid_light(const PropLight& light);
    static bool valid_factors(const LightFactors& factors);
    static PropLightTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
