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

// A point that the game works out for a prop of one kind when it makes the prop. Lengths are in
// world units.
struct PropAnchor {
    // The prop's record of D6PROP.DAT.
    std::uint16_t kind = 0;
    // The point is at `of_bone` times the position of a bone of the prop's model plus `of_prop`
    // times the prop's position, offset by the rest. An empty name asks for no bone.
    std::string bone;
    float of_bone = 0;
    float of_prop = 0;
    // In world space, Y up.
    formats::Vec3 offset;
    // Along the up axis, for each unit of the kind's height.
    float rise_by_height = 0;
    // With `a` the prop's Y angle: `ahead` along (sin a, 0, cos a), `aside` along (cos a, 0, -sin a).
    float ahead = 0;
    float aside = 0;

    bool operator==(const PropAnchor&) const = default;
};

// A light that the game gives a prop of one kind, at an anchor, when it makes the prop.
struct PropLight : PropAnchor {
    // Given only when the kind's record names an emitter.
    bool with_emitter = false;
    std::array<std::uint8_t, 3> colour{};
    // Linear attenuation: full intensity at the light, none at this distance from it.
    float range = 0;
    // Baked once into the lightmap of the level's walls around the prop, where the others light
    // the objects near them for as long as the prop is there.
    bool on_walls = false;

    bool operator==(const PropLight&) const = default;
};

// How the game makes the emitter that the record of a kind of prop names by a number.
struct PropEmitterSetup {
    // Of the kinds of emitter of the effect table.
    std::uint16_t kind = 0;
    float scale = 1.0F;
    // Each the number of an effect texture, in place of the kind's texture of that place.
    std::array<std::optional<std::uint16_t>, 3> textures{};

    bool operator==(const PropEmitterSetup&) const = default;
};

// The lights and the emitters of props and the kinds of prop that take light in a way of their
// own, which the importer takes from the game executable.
struct PropLightTable {
    static constexpr std::string_view file_name = "prop_lights.odl";
    static constexpr std::size_t max_lights = 4096;
    static constexpr std::size_t max_bone_length = 31;
    static constexpr std::size_t max_kinds = 4096;
    static constexpr std::size_t max_emitter_setups = 255;
    // The game's are 4 at most. An emitter's numbers at its scale have to stay integers.
    static constexpr float max_emitter_scale = 100.0F;

    SourceId source;
    // By kind, those of one kind in the order the game makes them.
    std::vector<PropLight> lights;
    // The light factors the game gives an object, unless it is a prop of a kind below.
    LightFactors usual;
    // The kinds of prop that the game lights by the light factors of their models where there is
    // no terrain, in ascending order.
    std::vector<std::uint16_t> lit_by_their_models;
    // The kinds that get no specular highlight there, in ascending order. None is in both lists.
    std::vector<std::uint16_t> without_specular;
    // The same two lists for where there is terrain, where the game goes by other kinds.
    std::vector<std::uint16_t> outdoors_lit_by_their_models;
    std::vector<std::uint16_t> outdoors_without_highlight;
    // Where the emitter is of a prop whose record names one, for the kinds that have it elsewhere
    // than at the prop's position: in ascending order of their kinds, one for a kind.
    std::vector<PropAnchor> emitter_anchors;
    // By the number that a record names an emitter with, from 1.
    std::vector<PropEmitterSetup> emitter_setups;

    // The lights of a kind, those it has only with an emitter among them when `has_emitter`.
    std::vector<PropLight> of(std::uint16_t kind, bool has_emitter) const;
    // The light factors of a prop where there is no terrain, and where there is.
    LightFactors factors_of(std::uint16_t kind, const Model& model) const;
    LightFactors outdoor_factors_of(std::uint16_t kind, const Model& model) const;
    PropAnchor emitter_anchor(std::uint16_t kind) const;
    // Nothing for a number that names no emitter.
    std::optional<PropEmitterSetup> emitter_setup(int number) const;

    static bool valid_light(const PropLight& light);
    static bool valid_factors(const LightFactors& factors);
    static PropLightTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
