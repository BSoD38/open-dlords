#pragma once

#include "engine/formats/image.h"

#include <cstdint>
#include <vector>

namespace odl::formats {

// The image and its mip levels down to one pixel, each a 2x2 box filter of the level above.
std::vector<Image> mip_levels(const Image& image);

// The mip levels of an alpha-tested image, which is drawn only where its alpha is at least `reference` out of 255, as
// leaves are. A level's colour is the alpha-weighted mean of the level above. Its alpha is the mean, scaled where
// needed to preserve the alpha-test coverage of the image, so that the image covers as much far away as it does up
// close.
std::vector<Image> alpha_tested_mip_levels(const Image& image, std::uint8_t reference);

} // namespace odl::formats
