#pragma once

#include <cstddef>

namespace odl::terrain {

// Where the two releases draw the overworld differently.
struct Rules {
    // How far a tile's texture coordinates stay from the edges of its picture (1.5C `00536760`,
    // Steam `00566cb0`).
    float texture_inset;
    // What lights the ground without daylight, and what full daylight adds to it, of 255
    // (1.5C `0051ac40`, Steam `0053e960`).
    float night_light;
    float daylight_gain;
    float red_sky_light;
    // Whether the light of the day on a thing is mixed with a blue of the sky, the more the
    // nearer the hour is to midnight (Steam `004a4800`).
    bool sky_lights_things;
    // How far the wind sways the ground cover, in world units (1.5C `0052afa0`, Steam
    // `0054fcd0`), and how many sprites of it a square of 4,096 units holds (1.5C `005112f0`,
    // Steam `00532f80`).
    float cover_sway;
    std::size_t cover_in_a_square;
};

inline constexpr Rules collectors_rules{1.0F / 512.0F, 96.0F, 160.0F, 96.0F, false, 256.0F, 49};
inline constexpr Rules steam_rules{1.0F / 32.0F, 144.0F, 112.0F, 128.0F, true, 128.0F, 100};

} // namespace odl::terrain
