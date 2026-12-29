#pragma once

#include "engine/formats/vec3.h"
#include "engine/terrain/ground_light.h"
#include "engine/terrain/object_light.h"

#include <array>

namespace odl::terrain {

// The light that each member of the party carries over the overworld (1.5C `0043a030`, Steam
// `00446970`). Lengths are in world units.
struct PartyLight {
    // Out of 255.
    std::array<float, 3> colour{};
    float ground_radius = 0;
    float object_range = 0;
    // Whether `light_source_tint` is blended into the colour by the hour, more strongly the closer
    // to midnight. The objects then receive half of the colour.
    bool by_the_hour = false;

    // The light's colour at an hour of the day, from 0 to 24.
    std::array<float, 3> colour_at(float hour) const;
    // The light on the ground, ahead of the member, who stands at `feet` and faces along (sin
    // heading, 0, cos heading).
    GroundLight on_ground(const formats::Vec3& feet, float heading, float hour) const;
    // A special light on the surrounding objects: above the member's head, offset to the side of
    // the direction to the camera position `camera`.
    ObjectLight on_objects(const formats::Vec3& feet, const formats::Vec3& camera, float hour) const;
};

inline constexpr PartyLight collectors_party_light{{255.0F, 224.0F, 180.0F}, 10432.0F, 10432.0F, false};
inline constexpr PartyLight steam_party_light{{255.0F, 224.0F, 224.0F}, 12288.0F, 9216.0F, true};

} // namespace odl::terrain
