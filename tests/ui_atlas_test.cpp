#include <doctest/doctest.h>

#include "engine/formats/byte_reader.h"
#include "engine/ui/art.h"
#include "engine/ui/atlas.h"
#include "engine/ui/item_icons.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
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
        auto missing_pixel = images;
        missing_pixel[1].rgba.resize(4 * 2 * 5 - 4);
        CHECK_THROWS_WITH_AS(ui::pack(missing_pixel), "atlas: an image without all of its pixels", FormatError);
        const std::vector<Image> wide(5, filled(Image::max_dimension / 2, 1, 0));
        CHECK_THROWS_WITH_AS(ui::pack(wide), "atlas: images that do not fit in one", FormatError);
    }
}

TEST_CASE("the icons of Steam's items are on three pages, 252 to a page in rows of 18, each 52 by 52 and 54 from the "
          "next") {
    using odl::ui::Rect;
    using odl::ui::SteamItemIcons;
    CHECK(SteamItemIcons::page_file(0) == "interface_DL2012/ICONS_DL2012_MASTER_V0_Page_1.bmp");
    CHECK(SteamItemIcons::page_file(2) == "interface_DL2012/ICONS_DL2012_MASTER_V0_Page_3.bmp");
    const auto first = SteamItemIcons::place(0);
    CHECK(first.page == 0);
    CHECK(first.source == Rect{2, 2, 52, 52});
    CHECK(SteamItemIcons::place(17).source == Rect{920, 2, 52, 52});
    CHECK(SteamItemIcons::place(18).source == Rect{2, 56, 52, 52});
    CHECK(SteamItemIcons::place(251).page == 0);
    CHECK(SteamItemIcons::place(251).source == Rect{920, 704, 52, 52});
    CHECK(SteamItemIcons::place(252).page == 1);
    CHECK(SteamItemIcons::place(252).source == Rect{2, 2, 52, 52});
    // The last icon that an item names.
    CHECK(SteamItemIcons::place(670).page == 2);
    CHECK(SteamItemIcons::place(670).source == Rect{218, 488, 52, 52});
}

TEST_CASE("a texture that adds its light has each colour multiplied by its alpha, and no alpha") {
    Image image{2, 1, true, {}};
    for (const int byte : {200, 100, 50, 128, 200, 100, 50, 0}) {
        image.rgba.push_back(static_cast<std::byte>(byte));
    }
    ui::premultiply_to_add(image);
    std::vector<int> bytes;
    for (const auto byte : image.rgba) {
        bytes.push_back(std::to_integer<int>(byte));
    }
    CHECK(bytes == std::vector{100, 50, 25, 0, 0, 0, 0, 0});
}

TEST_CASE("what is drawn alone is cut out by how much of black and of white shows through it") {
    // Opaque, nothing, and a half that lets half of the white through.
    const auto pixels = [](std::array<std::uint8_t, 12> bytes) {
        Image image{3, 1, false, {}};
        for (const auto value : bytes) {
            image.rgba.push_back(std::byte{value});
        }
        return image;
    };
    const auto cut = ui::cut_out(pixels({200, 100, 0, 255, 0, 0, 0, 255, 50, 40, 30, 255}),
                                 pixels({200, 100, 0, 255, 255, 255, 255, 255, 177, 167, 157, 255}));
    CHECK(cut.has_alpha);
    CHECK(cut.rgba == pixels({200, 100, 0, 255, 0, 0, 0, 0, 50, 40, 30, 128}).rgba);
    CHECK_THROWS_AS(ui::cut_out(filled(2, 1, 0), filled(1, 2, 0)), std::invalid_argument);
}

TEST_CASE("an icon in grey is three quarters as bright, and its edge of 4 texels keeps its colours") {
    auto page = filled(110, 56, 0);
    for (std::size_t at = 0; at < page.rgba.size(); at += 4) {
        page.rgba[at] = std::byte{200};
        page.rgba[at + 1] = std::byte{100};
        page.rgba[at + 2] = std::byte{0};
        page.rgba[at + 3] = std::byte{255};
    }
    const auto grey = odl::ui::SteamItemIcons::greyed(page);
    const auto colour = [&](std::size_t x, std::size_t y) {
        const std::size_t at = (y * grey.width + x) * 4;
        return std::array{std::to_integer<int>(grey.rgba[at]), std::to_integer<int>(grey.rgba[at + 1]),
                          std::to_integer<int>(grey.rgba[at + 2]), std::to_integer<int>(grey.rgba[at + 3])};
    };
    constexpr std::array original_pixel{200, 100, 0, 255};
    constexpr std::array in_grey{75, 75, 75, 255};
    CHECK(colour(5, 20) == original_pixel);
    CHECK(colour(6, 5) == original_pixel);
    CHECK(colour(6, 6) == in_grey);
    CHECK(colour(49, 49) == in_grey);
    CHECK(colour(50, 49) == original_pixel);
    CHECK(colour(59, 20) == original_pixel);
    CHECK(colour(60, 20) == in_grey);
}
