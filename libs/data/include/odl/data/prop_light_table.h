#pragma once

#include "odl/data/source_id.h"
#include "odl/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// A light that the game gives a prop of one kind when it makes the prop. Lengths are in world
// units.
struct PropLight {
    // The prop's record of D6PROP.DAT.
    std::uint16_t kind = 0;
    // Given only when the kind's record names an emitter.
    bool with_emitter = false;
    // The light is at `of_bone` of where a bone of the prop's model is and `of_prop` of where the
    // prop stands, moved by the rest. An empty name asks for no bone.
    std::string bone;
    float of_bone = 0;
    float of_prop = 0;
    // Along the axes of the world, Y upright.
    formats::Vec3 offset;
    // Upright, for each unit of the kind's height.
    float rise_by_height = 0;
    // With `a` the prop's Y angle: `ahead` along (sin a, 0, cos a), `aside` along (cos a, 0, -sin a).
    float ahead = 0;
    float aside = 0;
    std::array<std::uint8_t, 3> colour{};
    // The light falls evenly from full where it is to nothing this far from it.
    float range = 0;
    // Painted once on the walls of the level around the prop, where the others light the things
    // near them for as long as the prop is there.
    bool on_walls = false;

    bool operator==(const PropLight&) const = default;
};

// The lights of props, which the importer takes from the game executable.
struct PropLightTable {
    static constexpr std::string_view file_name = "prop_lights.odl";
    static constexpr std::size_t max_lights = 4096;
    static constexpr std::size_t max_bone_length = 31;

    SourceId source;
    // By kind, those of one kind in the order the game makes them.
    std::vector<PropLight> lights;

    // The lights of a kind, those it has only with an emitter among them when `has_emitter`.
    std::vector<PropLight> of(std::uint16_t kind, bool has_emitter) const;

    static bool valid_light(const PropLight& light);
    static PropLightTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
