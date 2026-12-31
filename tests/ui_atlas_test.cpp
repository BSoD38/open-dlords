#include <doctest/doctest.h>

#include "engine/formats/byte_reader.h"
#include "engine/ui/atlas.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ui = odl::ui;
using odl::formats::FormatError;
using odl::formats::Image;

namespace {

// Every byte of the image is `value`.
Image filled(std::uint32_t width, std::uint32_t height, std::uint8_t value) {
    return {width, height, false, std::vector(std::size_t{4} * width * height, std::byte{value})};
}

std::uint8_t byte_at(const Image& image, std::size_t x, std::size_t y) {
    return std::to_integer<std::uint8_t>(image.rgba[4 * (y * image.width + x) + 3]);
}

} // namespace

TEST_CASE("an atlas has each image at the top left of a cell of a grid, the cells as large as the largest image") {
    const std::vector<Image> images{filled(3, 2, 10), filled(2, 5, 20), filled(1, 1, 30), filled(3, 5, 40),
                                    filled(2, 2, 50)};
    const auto atlas = ui::pack(images);
    // Five images take three columns and two rows of cells that are 3 by 5.
    CHECK(atlas.image.width == 9);
    CHECK(atlas.image.height == 10);
    CHECK(atlas.image.has_alpha);
    REQUIRE(atlas.image.rgba.size() == 4 * 9 * 10);
    CHECK(atlas.places == std::vector<ui::Rect>{{0, 0, 3, 2}, {3, 0, 2, 5}, {6, 0, 1, 1}, {0, 5, 3, 5}, {3, 5, 2, 2}});
    for (std::size_t i = 0; i < images.size(); ++i) {
        CAPTURE(i);
        const auto& place = atlas.places[i];
        const auto left = static_cast<std::size_t>(place.x);
        const auto top = static_cast<std::size_t>(place.y);
        const auto value = static_cast<std::uint8_t>(10 * (i + 1));
        CHECK(byte_at(atlas.image, left, top) == value);
        CHECK(byte_at(atlas.image, left + images[i].width - 1, top + images[i].height - 1) == value);
    }
    SUBCASE("a cell shows nothing beside a smaller image, and neither does a cell without an image") {
        CHECK(byte_at(atlas.image, 0, 2) == 0);
        CHECK(byte_at(atlas.image, 5, 0) == 0);
        CHECK(byte_at(atlas.image, 7, 0) == 0);
        CHECK(byte_at(atlas.image, 6, 1) == 0);
        CHECK(byte_at(atlas.image, 5, 7) == 0);
        CHECK(byte_at(atlas.image, 8, 9) == 0);
    }
    SUBCASE("no images make an atlas without a pixel") {
        const auto empty = ui::pack({});
        CHECK(empty.image.width == 0);
        CHECK(empty.image.rgba.empty());
        CHECK(empty.places.empty());
    }
    SUBCASE("it takes no image without all of its pixels, and no images that do not fit in one") {
        auto short_of_a_pixel = images;
        short_of_a_pixel[1].rgba.resize(4 * 2 * 5 - 4);
        CHECK_THROWS_WITH_AS(ui::pack(short_of_a_pixel), "atlas: an image without all of its pixels", FormatError);
        const std::vector<Image> wide(5, filled(Image::max_dimension / 2, 1, 0));
        CHECK_THROWS_WITH_AS(ui::pack(wide), "atlas: images that do not fit in one", FormatError);
    }
}
