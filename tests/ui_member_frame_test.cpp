#include <doctest/doctest.h>

#include "engine/ui/member_frame.h"

#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Sprite;
using Member = ui::MemberFrame::Member;

namespace {

std::vector<Sprite> sprites_of(const Member& member, float screen_width = 1280.0F, float screen_height = 1024.0F) {
    std::vector<Sprite> sprites;
    ui::MemberFrame{{7, 512.0F, 512.0F}}.add(sprites, member, screen_width, screen_height);
    return sprites;
}

const Sprite frame{7, {9, 5, 275, 121}, {12, 16, 275, 121}, Filter::Linear};

} // namespace

TEST_CASE("the member frame of Steam is its frame and, over it, as much of the bars of the hit points and of the "
          "mana as the member has of each") {
    SUBCASE("a full bar is 152 pixels long") {
        CHECK(sprites_of({.hit_points = 40, .most_hit_points = 40, .mana = 9, .most_mana = 9}) ==
              std::vector<Sprite>{frame,
                                  {7, {328, 41, 152, 10}, {113, 70, 152, 10}, Filter::Linear},
                                  {7, {328, 55, 152, 10}, {113, 84, 152, 10}, Filter::Linear}});
    }
    SUBCASE("a bar is cut on the right, to a whole number of pixels") {
        const auto sprites = sprites_of({.hit_points = 20, .most_hit_points = 40, .mana = 1, .most_mana = 3});
        REQUIRE(sprites.size() == 3);
        CHECK(sprites[1] == Sprite{7, {328, 41, 76, 10}, {113, 70, 76, 10}, Filter::Linear});
        // 152 times 1 over 3 is 50 and two thirds.
        CHECK(sprites[2] == Sprite{7, {328, 55, 50, 10}, {113, 84, 50, 10}, Filter::Linear});
    }
    SUBCASE("a bar is no longer for more than the most, and is not there for less than a pixel of it") {
        CHECK(sprites_of({.hit_points = 90, .most_hit_points = 40, .mana = 30, .most_mana = 9}) ==
              sprites_of({.hit_points = 40, .most_hit_points = 40, .mana = 9, .most_mana = 9}));
        CHECK(sprites_of({.hit_points = 1, .most_hit_points = 153, .mana = -4, .most_mana = 9}) ==
              std::vector<Sprite>{frame});
        CHECK(sprites_of({.hit_points = 1, .most_hit_points = 152}).size() == 2);
    }
    SUBCASE("a member of the rules of the Collector's Edition, where the most mana is 0, has no bar of the mana") {
        CHECK(sprites_of({.hit_points = 5, .most_hit_points = 5, .mana = 3}).size() == 2);
        CHECK(sprites_of({}) == std::vector<Sprite>{frame});
    }
}

TEST_CASE("the member frame of Steam is laid out on a screen of 1280 by 1024 pixels") {
    const Member half{.hit_points = 20, .most_hit_points = 40};
    SUBCASE("a screen of 4:3 or narrower scales it across by its width and down by its height") {
        // Twice as large.
        CHECK(sprites_of(half, 2560.0F, 2048.0F) ==
              std::vector<Sprite>{{7, {9, 5, 275, 121}, {24, 32, 550, 242}, Filter::Linear},
                                  {7, {328, 41, 76, 10}, {226, 140, 152, 20}, Filter::Linear}});
        // 0.625 across and 0.75 down. Each side is rounded by itself: 12 across is 7.5, 275 across 171.875.
        CHECK(sprites_of(half, 800.0F, 768.0F) ==
              std::vector<Sprite>{{7, {9, 5, 275, 121}, {8, 12, 172, 91}, Filter::Linear},
                                  {7, {328, 41, 76, 10}, {71, 53, 48, 8}, Filter::Linear}});
    }
    SUBCASE("a wider screen scales it across as one of 4:3 of the same height, and keeps it at the left edge") {
        // 1440 pixels across take the 1280 of the layout, and 1080 down the 1024.
        CHECK(sprites_of(half, 1920.0F, 1080.0F) == sprites_of(half, 1440.0F, 1080.0F));
        CHECK(sprites_of(half, 1920.0F, 1080.0F).front().target == ui::Rect{14, 17, 309, 128});
    }
}
