#pragma once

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
};

inline constexpr Rules collectors_rules{1.0F / 512.0F, 96.0F, 160.0F, 96.0F};
inline constexpr Rules steam_rules{1.0F / 32.0F, 144.0F, 112.0F, 128.0F};

} // namespace odl::terrain
