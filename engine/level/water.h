#pragma once

#include "engine/formats/image.h"

#include <array>
#include <cstdint>
#include <vector>

namespace odl::level {

// The du/dv bump map that perturbs the game's water: for each texel of a height map, how much
// higher the texel to its left is than the one to its right, then the one above it than the one
// below, as the game makes it of `waterart/WaterbumpB01.bmp` (`00402f80`). The height map wraps
// at its edges, and a difference is truncated to the eight bits of a signed byte.
struct WaveBumpMap {
    static constexpr std::uint32_t max_dimension = formats::Image::max_dimension;

    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::int8_t> slopes; // (du, dv) for each texel, in rows from the top

    static WaveBumpMap from_heights(const formats::IndexedImage& heights);

    bool operator==(const WaveBumpMap&) const = default;
};

struct WaterTextures {
    // The texture the water reflects, one of the images of the game's `waterart` folder. Its
    // alpha is the intensity of the water's specular highlight.
    formats::Image reflection;
    WaveBumpMap bump_map;
};

// How the game's water animates with its clock (`00403390`).
struct WaterMotion {
    // How far the wave bump map has scrolled over the water, in UV units.
    std::array<float, 2> scroll{};
    // The cosine and sine of the angle the wave bump map's (du, dv) are rotated by.
    std::array<float, 2> rotation{1.0F, 0.0F};

    static WaterMotion at(double seconds);
};

} // namespace odl::level
