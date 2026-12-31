#include "engine/ui/atlas.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace odl::ui {

using formats::FormatError;
using formats::Image;

Atlas pack(std::span<const Image> images) {
    std::size_t cell_width = 0;
    std::size_t cell_height = 0;
    for (const auto& image : images) {
        if (image.rgba.size() != std::size_t{4} * image.width * image.height) {
            throw FormatError("atlas: an image without all of its pixels");
        }
        cell_width = std::max<std::size_t>(cell_width, image.width);
        cell_height = std::max<std::size_t>(cell_height, image.height);
    }
    const auto columns = static_cast<std::size_t>(std::ceil(std::sqrt(static_cast<double>(images.size()))));
    const auto rows = columns == 0 ? 0 : (images.size() + columns - 1) / columns;
    if (columns * cell_width > Image::max_dimension || rows * cell_height > Image::max_dimension) {
        throw FormatError("atlas: images that do not fit in one");
    }
    Atlas atlas;
    auto& sheet = atlas.image;
    sheet.width = static_cast<std::uint32_t>(columns * cell_width);
    sheet.height = static_cast<std::uint32_t>(rows * cell_height);
    sheet.has_alpha = true;
    sheet.rgba.resize(std::size_t{4} * sheet.width * sheet.height);
    const std::span<std::byte> texels(sheet.rgba);
    for (std::size_t i = 0; i < images.size(); ++i) {
        const auto& image = images[i];
        const std::size_t left = i % columns * cell_width;
        const std::size_t top = i / columns * cell_height;
        const std::size_t row_size = std::size_t{4} * image.width;
        for (std::size_t row = 0; row < image.height; ++row) {
            std::ranges::copy(std::span(image.rgba).subspan(row * row_size, row_size),
                              texels.subspan(4 * ((top + row) * sheet.width + left)).begin());
        }
        atlas.places.push_back({static_cast<float>(left), static_cast<float>(top), static_cast<float>(image.width),
                                static_cast<float>(image.height)});
    }
    return atlas;
}

} // namespace odl::ui
