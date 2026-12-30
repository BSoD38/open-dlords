#include <doctest/doctest.h>

#include "engine/ui/status_bar.h"

#include <cstddef>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Sprite;

namespace {

// Invented sizes. The frames of the hit points are textures 10 to 50.
ui::StatusBar status_bar() {
    ui::StatusBar bar;
    bar.background = {3, 200.0F, 80.0F};
    for (std::size_t i = 0; i < bar.hit_points.size(); ++i) {
        bar.hit_points[i] = {static_cast<std::uint32_t>(10 + i), 128.0F, 8.0F};
    }
    return bar;
}

std::vector<Sprite> sprites_of(int points, int most_points, double seconds = 0.0, float screen_height = 600.0F) {
    std::vector<Sprite> sprites;
    status_bar().add(sprites, points, most_points, seconds, screen_height);
    return sprites;
}

} // namespace

TEST_CASE("the status bar of the Collector's Edition is its background and, over it, as much of the bar of the hit "
          "points as the member has of them") {
    const Sprite background{3, {0, 0, 200, 80}, {0, 0, 200, 80}, Filter::Nearest};
    SUBCASE("a full bar is 126 pixels long, and one of half the hit points 64") {
        CHECK(sprites_of(40, 40) ==
              std::vector<Sprite>{background, {10, {0, 0, 126, 8}, {47, 26, 126, 8}, Filter::Nearest}});
        CHECK(sprites_of(20, 40).back() == Sprite{10, {0, 0, 64, 8}, {47, 26, 64, 8}, Filter::Nearest});
        // 124 times 1 over 3 is 41 and a third.
        CHECK(sprites_of(1, 3).back().source.width == 43.0F);
    }
    SUBCASE("the bar is no longer for more hit points than the most, and is not there for less than a pixel of it") {
        CHECK(sprites_of(90, 40).back().source.width == 126.0F);
        CHECK(sprites_of(0, 40) == std::vector<Sprite>{background});
        CHECK(sprites_of(-5, 40) == std::vector<Sprite>{background});
        CHECK(sprites_of(1, 200) == std::vector<Sprite>{background});
        CHECK(sprites_of(5, 0) == std::vector<Sprite>{background});
    }
    SUBCASE("the bar shows the next of its 41 frames every 76 thousandths of a second, and starts again") {
        CHECK(sprites_of(40, 40, 0.07).back().texture == 10);
        CHECK(sprites_of(40, 40, 0.08).back().texture == 11);
        CHECK(sprites_of(40, 40, 40 * 0.076 + 0.01).back().texture == 50);
        CHECK(sprites_of(40, 40, 41 * 0.076 + 0.01).back().texture == 10);
    }
    SUBCASE("it is scaled by the height of the screen over 600, and filtered when that is not a whole number") {
        CHECK(sprites_of(20, 40, 0.0, 1200.0F) ==
              std::vector<Sprite>{{3, {0, 0, 200, 80}, {0, 0, 400, 160}, Filter::Nearest},
                                  {10, {0, 0, 64, 8}, {94, 52, 128, 16}, Filter::Nearest}});
        const auto on_a_low_screen = sprites_of(20, 40, 0.0, 300.0F);
        CHECK(on_a_low_screen.back() == Sprite{10, {0, 0, 64, 8}, {23.5F, 13, 32, 4}, Filter::Linear});
        CHECK(on_a_low_screen.front().filter == Filter::Linear);
    }
    SUBCASE("the frames are files of the game numbered from 0") {
        CHECK(ui::StatusBar::hit_point_frame_file(0) == "interface/Bar_HAnim_v2/Bar_HAnim0000.bmp");
        CHECK(ui::StatusBar::hit_point_frame_file(40) == "interface/Bar_HAnim_v2/Bar_HAnim0040.bmp");
    }
}
