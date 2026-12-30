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

TEST_CASE("the member frame of Steam has a small bar of how far the member is from its level to the next one") {
    const auto with = [](int experience) {
        return sprites_of({.experience = experience, .experience_of_level = 1000, .experience_of_next_level = 3000});
    };
    SUBCASE("it is 38 pixels long when full, and is cut on the right") {
        CHECK(with(3000) == std::vector<Sprite>{frame, {7, {328, 158, 38, 11}, {37, 117, 38, 11}, Filter::Linear}});
        CHECK(with(2000).back() == Sprite{7, {328, 158, 19, 11}, {37, 117, 19, 11}, Filter::Linear});
        // 38 times 500 over 2000 is 9 and a half.
        CHECK(with(1500).back().source.width == 9.0F);
    }
    SUBCASE("it is no longer for more experience than the next level asks, and not there for less than a pixel") {
        CHECK(with(9000) == with(3000));
        CHECK(with(1052) == std::vector<Sprite>{frame});
        CHECK(with(1053).size() == 2);
        CHECK(with(400) == std::vector<Sprite>{frame});
    }
    SUBCASE("it is not there when the next level asks for no more than the level") {
        CHECK(sprites_of({.experience = 50, .experience_of_level = 40, .experience_of_next_level = 40}) ==
              std::vector<Sprite>{frame});
    }
    SUBCASE("it comes after the bars of the hit points and of the mana") {
        const auto sprites = sprites_of({.hit_points = 5, .most_hit_points = 5, .mana = 2, .most_mana = 2,
                                         .experience = 5, .experience_of_next_level = 10});
        REQUIRE(sprites.size() == 4);
        CHECK(sprites[3].source == ui::Rect{328, 158, 19, 11});
    }
}

TEST_CASE("the member frame of Steam has an icon while the member is poisoned and one while it is afraid, in a row "
          "that ends 259 pixels across") {
    const Sprite drop{7, {455, 160, 13, 18}, {246, 73, 13, 18}, Filter::Linear};
    CHECK(sprites_of({.poisoned = true}) == std::vector<Sprite>{frame, drop});
    CHECK(sprites_of({.afraid = true}) ==
          std::vector<Sprite>{frame, {7, {410, 160, 17, 17}, {242, 73, 17, 17}, Filter::Linear}});
    // The skull is 3 pixels to the left of the drop.
    CHECK(sprites_of({.poisoned = true, .afraid = true}) ==
          std::vector<Sprite>{frame, drop, {7, {410, 160, 17, 17}, {226, 73, 17, 17}, Filter::Linear}});
    // After the bar of the experience.
    CHECK(sprites_of({.experience = 1, .experience_of_next_level = 1, .poisoned = true}).back() == drop);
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
