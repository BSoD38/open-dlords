#pragma once

#include "engine/formats/picture.h"

#include <vector>

namespace odl::formats {

// The picture and each smaller level below it, down to one pixel, each a mean of the level above.
std::vector<Picture> mip_levels(const Picture& picture);

} // namespace odl::formats
