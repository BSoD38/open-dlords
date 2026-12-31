#pragma once

#include "engine/formats/image.h"
#include "engine/ui/sprite.h"

#include <span>
#include <vector>

namespace odl::ui {

// Images side by side in one, for one texture to hold them all.
struct Atlas {
    formats::Image image;
    // Where each of the images is in `image`, in their order.
    std::vector<Rect> places;
};

// Puts each image at the top left of a cell of a grid with as many columns as rows, or one row less. A cell is as
// large as the largest image, and shows nothing beside a smaller one. Throws a FormatError for images that do not
// fit in one.
Atlas pack(std::span<const formats::Image> images);

} // namespace odl::ui
