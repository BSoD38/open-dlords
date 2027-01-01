#include <doctest/doctest.h>

#include "byte_builder.h"
#include "engine/formats/byte_reader.h"
#include "engine/ui/pointer_animation.h"
#include "engine/ui/pointer_file.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using odl::ui::pointer_scale;
using odl::ui::PointerAnimation;
using odl::ui::PointerFile;

namespace {

// A bitmap of 24 bits, one pixel high: a pixel of `red` and, in a wider one, pure green after it.
std::vector<std::byte> bitmap(std::int32_t width, std::uint8_t red) {
    ByteBuilder file;
    file.text("BM").u32(0).u32(0).u32(54);
    file.u32(40).i32(width).i32(1).u16(1).u16(24).fill(24, 0);
    file.u8(0).u8(0).u8(red);
    for (std::int32_t x = 1; x < width; ++x) {
        file.u8(0).u8(255).u8(0);
    }
    return file.pad_to(54 + (static_cast<std::size_t>(width) * 3 + 3) / 4 * 4).bytes;
}

// An invented pointer `HAND.PTR` of three images, 2 by 1.
PointerFile read(std::string_view text, std::map<std::string, std::vector<std::byte>, std::less<>> images = {
                                            {"interface/MPointers/HAND00.bmp", bitmap(2, 10)},
                                            {"interface/MPointers/HAND01.bmp", bitmap(2, 20)},
                                            {"interface/MPointers/HAND02.bmp", bitmap(2, 30)},
                                        }) {
    images["interface/MPointers/HAND.PTR"] = ByteBuilder().text(text).bytes;
    return PointerFile::read("HAND.PTR", [&](std::string_view path) {
        const auto found = images.find(path);
        if (found == images.end()) {
            throw std::runtime_error("no such file");
        }
        return found->second;
    });
}

std::size_t image_after(PointerAnimation& animation, float seconds) {
    animation.advance(seconds);
    return animation.image();
}

} // namespace

TEST_CASE("a pointer of the mouse is a text that names its images, and pure green shows nothing in them") {
    const auto file = read("HAND\r\n1\r\n0\r\n3\r\n2\r\n1\r\n2\r\n250\r\n");
    CHECK(file.hot_x == 1);
    CHECK(file.hot_y == 0);
    CHECK(file.at_rest == 2);
    CHECK(file.seconds_per_image == 0.25F);
    REQUIRE(file.images.size() == 3);
    CHECK(file.images[0].width == 2);
    CHECK(file.images[0].height == 1);
    CHECK(file.images[2].rgba == ByteBuilder().u8(30).u8(0).u8(0).u8(255).u32(0).bytes);

    SUBCASE("without images for rest all of them repeat") {
        CHECK(read("HAND 0 0 3 2 1 0 100").at_rest == 3);
    }
    SUBCASE("a hot spot outside the images is their corner") {
        const auto outside = read("HAND 2 -1 3 2 1 2 100");
        CHECK(outside.hot_x == 0);
        CHECK(outside.hot_y == 0);
    }
}

TEST_CASE("a pointer of the mouse that makes no sense is refused") {
    const auto refused = [](std::string_view text) {
        CAPTURE(text);
        CHECK_THROWS_AS(read(text), odl::formats::FormatError);
    };
    SUBCASE("cut off") {
        const std::string_view whole = "HAND\r\n0\r\n0\r\n3\r\n2\r\n1\r\n2\r\n";
        for (std::size_t length = 0; length <= whole.size(); ++length) {
            refused(whole.substr(0, length));
        }
    }
    SUBCASE("with nonsense for a number") {
        refused("HAND 0 0 3 wide 1 2 100");
        refused("HAND 0 0 0 2 1 0 100");
        refused("HAND 0 0 -3 2 1 2 100");
        refused("HAND 0 0 49 2 1 2 100");
        refused("HAND 0 0 3 0 1 2 100");
        refused("HAND 0 0 3 33 1 2 100");
        refused("HAND 0 0 3 2 -1 2 100");
        refused("HAND 0 0 3 2 33 2 100");
        refused("HAND 0 0 3 2 1 4 100");
        refused("HAND 0 0 3 2 1 -1 100");
        refused("HAND 0 0 3 2 1 2 0");
        refused("HAND 0 0 3 2 1 2 99999999999");
    }
    SUBCASE("with an image of another size, one that is cut off or one that is not there") {
        constexpr const char* text = "HAND 0 0 1 2 1 1 100";
        const auto with = [&](std::vector<std::byte> image) {
            return read(text, {{"interface/MPointers/HAND00.bmp", std::move(image)}});
        };
        CHECK_NOTHROW(with(bitmap(2, 10)));
        CHECK_THROWS_AS(with(bitmap(3, 10)), odl::formats::FormatError);
        auto cut = bitmap(2, 10);
        cut.resize(56);
        CHECK_THROWS_AS(with(cut), odl::formats::FormatError);
        CHECK_THROWS_WITH(read(text, {}), "no such file");
    }
}

TEST_CASE("the pointer of the mouse repeats its images at rest, and shows the others once after a press") {
    // Three images at rest and three for a press, a quarter of a second each.
    PointerAnimation animation(6, 3, 0.25F);
    CHECK(animation.image() == 0);
    CHECK(image_after(animation, 0.125F) == 0);
    CHECK(image_after(animation, 0.125F) == 1);
    CHECK(image_after(animation, 0.25F) == 2);
    CHECK(image_after(animation, 0.25F) == 0);
    CHECK(image_after(animation, 1.0F) == 1);

    animation.press();
    CHECK(animation.image() == 1);
    CHECK(image_after(animation, 0.125F) == 1);
    CHECK(image_after(animation, 0.125F) == 4);
    CHECK(image_after(animation, 0.25F) == 5);
    SUBCASE("then it goes on from the first") {
        CHECK(image_after(animation, 0.25F) == 0);
        CHECK(image_after(animation, 0.75F) == 0);
    }
    SUBCASE("another press starts them anew") {
        animation.press();
        CHECK(image_after(animation, 0.25F) == 4);
    }
}

TEST_CASE("a pointer of the mouse with images for rest alone goes on from the second after a press") {
    PointerAnimation animation(3, 3, 0.25F);
    CHECK(image_after(animation, 0.5F) == 2);
    animation.press();
    CHECK(image_after(animation, 0.25F) == 1);

    PointerAnimation still(1, 1, 0.25F);
    still.press();
    CHECK(image_after(still, 1.0F) == 0);
}

TEST_CASE("the pointer of the mouse grows by whole steps of 600 lines") {
    CHECK(pointer_scale(0) == 1);
    CHECK(pointer_scale(480) == 1);
    CHECK(pointer_scale(600) == 1);
    CHECK(pointer_scale(1080) == 1);
    CHECK(pointer_scale(1199) == 1);
    CHECK(pointer_scale(1200) == 2);
    CHECK(pointer_scale(2160) == 3);
}
