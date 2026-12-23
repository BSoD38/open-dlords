#pragma once

#include "engine/formats/picture.h"

#include <array>
#include <cstdint>
#include <vector>

namespace odl::level {

// What ripples the game's water: for each pixel of a picture of heights, how much higher the
// pixel to its left is than the one to its right, then the one above it than the one below, as
// the game makes it of `waterart/WaterbumpB01.bmp` (`00402f80`). The picture goes round at its
// edges, and a difference is cut to the eight bits of a signed byte.
struct WavePicture {
    static constexpr std::uint32_t max_side = formats::Picture::max_side;

    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::int8_t> slopes; // two for each pixel, by rows from the top

    static WavePicture from_heights(const formats::IndexedPicture& heights);

    bool operator==(const WavePicture&) const = default;
};

struct WaterPictures {
    // What the water mirrors, one of the pictures of the game's `waterart` folder. Its alpha is
    // how much the water glints.
    formats::Picture mirrored;
    WavePicture waves;
};

// How the game's water moves with its clock (`00403390`).
struct WaterMotion {
    // How far the wave picture has slid over the water, in sides of the picture.
    std::array<float, 2> slide{};
    // The cosine and sine of the angle the slopes of the wave picture are turned by.
    std::array<float, 2> turn{1.0F, 0.0F};

    static WaterMotion at(double seconds);
};

} // namespace odl::level
