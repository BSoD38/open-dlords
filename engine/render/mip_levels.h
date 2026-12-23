#pragma once

#include "engine/formats/picture.h"

#include <vector>

namespace odl::render {

// The picture and each smaller level below it, down to one pixel, each a mean of the level above.
std::vector<formats::Picture> mip_levels(const formats::Picture& picture);

} // namespace odl::render
