#include <doctest/doctest.h>

#include "engine/ui/compass.h"
#include "ui_sprites.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Sprite;

namespace {

// Invented art in the sizes of the game's. Needle n is texture 10 + n.
ui::Compass compass() {
    ui::Compass made;
    made.dial = {3, 64, 64};
    for (std::size_t i = 0; i < made.needles.size(); ++i) {
        made.needles[i] = {static_cast<std::uint32_t>(10 + i), 32, 32};
    }
    return made;
}

std::vector<Sprite> sprites_of(float heading, float screen_width = 800, float screen_height = 600) {
    std::vector<Sprite> sprites;
    compass().add(sprites, heading, screen_width, screen_height);
    return sprites;
}

std::uint32_t needle_of(float heading) { return sprites_of(heading).back().texture - 10; }

} // namespace

TEST_CASE("the compass is a dial at the top right of the screen with a needle over its middle") {
    const auto made = compass();
    CHECK(sprites_of(0) == std::vector<Sprite>{whole(made.dial, 735, 1), whole(made.needles[0], 751, 17)});
    SUBCASE("it is scaled by the height of the screen over 600, and stays at the right edge") {
        CHECK(sprites_of(0, 2000, 1200) ==
              std::vector<Sprite>{{3, {0, 0, 64, 64}, {1870, 2, 128, 128}, Filter::Nearest},
                                  {10, {0, 0, 32, 32}, {1902, 34, 64, 64}, Filter::Nearest}});
        CHECK(sprites_of(0, 1200, 900) ==
              std::vector<Sprite>{{3, {0, 0, 64, 64}, {1102.5F, 1.5F, 96, 96}, Filter::Linear},
                                  {10, {0, 0, 32, 32}, {1126.5F, 25.5F, 48, 48}, Filter::Linear}});
    }
    SUBCASE("its art is files of the game numbered from 0") {
        CHECK(ui::Compass::needle_file(0) == "compass/DLCompass0000.bmp");
        CHECK(ui::Compass::needle_file(31) == "compass/DLCompass0031.bmp");
    }
}

TEST_CASE("the compass has the needle that is nearest to the heading") {
    CHECK(needle_of(0) == 0);
    CHECK(needle_of(256) == 8);
    CHECK(needle_of(512) == 16);
    CHECK(needle_of(768) == 24);
    SUBCASE("halfway between two it is the next one") {
        CHECK(needle_of(15.9F) == 0);
        CHECK(needle_of(16) == 1);
        CHECK(needle_of(47.9F) == 1);
        CHECK(needle_of(48) == 2);
    }
    SUBCASE("it goes on over north") {
        CHECK(needle_of(1007.9F) == 31);
        CHECK(needle_of(1008) == 0);
        CHECK(needle_of(1023.9F) == 0);
        CHECK(needle_of(1024) == 0);
        CHECK(needle_of(1024 + 256) == 8);
    }
    SUBCASE("a negative heading is that much before north") {
        CHECK(needle_of(-16) == 0);
        CHECK(needle_of(-16.1F) == 31);
        CHECK(needle_of(-256) == 24);
        CHECK(needle_of(-1024 - 256) == 24);
    }
}
