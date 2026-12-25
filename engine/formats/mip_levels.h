#pragma once

#include "engine/formats/image.h"

#include <cstdint>
#include <vector>

namespace odl::formats {

// The image and its mip levels down to one pixel, each a 2x2 box filter of the level above.
std::vector<Image> mip_levels(const Image& image);

// The mip levels of an alpha-tested image, drawn only where its alpha is `reference` of 255 or
// more, as leaves are. A level's colour is the alpha-weighted mean of the level above. Its alpha
// is the mean, scaled where needed to preserve the alpha-test coverage of the image: far away
// the image then covers what it covers near by.
std::vector<Image> alpha_tested_mip_levels(const Image& image, std::uint8_t reference);

} // namespace odl::formats
