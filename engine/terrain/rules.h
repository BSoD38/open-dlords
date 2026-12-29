#pragma once

#include <cstddef>

namespace odl::terrain {

// The drawing values of the overworld that differ between the two releases.
struct Rules {
    // How far a tile's texture coordinates stay from the edges of its texture (1.5C `00536760`,
    // Steam `00566cb0`).
    float texture_inset;
    // The light on the ground without daylight, and what full daylight adds to it, out of 255 (1.5C
    // `0051ac40`, Steam `0053e960`).
    float night_light;
    float daylight_gain;
    float red_sky_light;
    // Whether the sunlight on an object is blended with a sky blue, more strongly the closer the
    // hour is to midnight (Steam `004a4800`).
    bool sky_lights_objects;
    // How far the wind sways the ground cover, in world units (1.5C `0052afa0`, Steam
    // `0054fcd0`), and how many sprites of it a cell of 4,096 units holds (1.5C `005112f0`,
    // Steam `00532f80`).
    float cover_sway;
    std::size_t cover_per_cell;
    // Whether a light source tints the ground and its cover a pale blue, more weakly the closer the
    // hour is to noon (Steam `005612a0`, `00566cb0`). When false, it raises the ground's shade and
    // shows the ground's own colour (1.5C `0052f350`, `00536760`).
    bool light_sources_tint;
    // Special cases of the scenery routine (Steam `00563820`). A tree's collision radius is its
    // kind's radius times its scale times `tree_widening`, when that is larger than the kind's
    // radius. 0 means trees are never widened. `halves_a_place` creates the props of one area at
    // half scale.
    float tree_widening;
    bool halves_a_place;
    // While the camera is under water: `fog_end_under_water` is where the ground fog ends, and
    // `device_fog_under_water` how far Direct3D's fog reaches on either side of the camera. At 0,
    // Direct3D's fog runs from the camera to half the segment's own end distance (1.5C `00442b90`,
    // Steam `00451a40`).
    float fog_end_under_water;
    float device_fog_under_water;
};

inline constexpr Rules collectors_rules{1.0F / 512.0F, 96.0F, 160.0F, 96.0F, false, 256.0F,
                                        49,            false, 0.0F,   false, 640.0F, 7072.0F};
inline constexpr Rules steam_rules{1.0F / 32.0F, 144.0F, 112.0F, 128.0F, true,    128.0F,
                                   100,          true,   0.9F,   true,   1728.0F, 0.0F};

} // namespace odl::terrain
