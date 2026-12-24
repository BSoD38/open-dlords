#pragma once

#include "engine/formats/picture.h"

#include <cstdint>
#include <vector>

namespace odl::formats {

// The picture and each smaller level below it, down to one pixel, each a mean of the level above.
std::vector<Picture> mip_levels(const Picture& picture);

// The levels of a picture that is drawn only where its alpha is `reference` of 255 or more, as
// leaves are. A level's colour is the mean of the level above by how much of each pixel shows.
// Its alpha is the mean, scaled where that is needed for as large a share of the level to be
// drawn as of the picture: far away the picture then covers what it covers near by.
std::vector<Picture> cutout_levels(const Picture& picture, std::uint8_t reference);

} // namespace odl::formats
