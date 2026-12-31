#include <doctest/doctest.h>

#include "engine/ui/status_bar.h"

#include <cstddef>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Sprite;
using Member = ui::StatusBar::Member;

namespace {

// Invented sizes. The frames of the hit points are textures 10 to 50, those of the experience 60 to 76, and the
// font of the name is texture 8.
ui::StatusBar status_bar() {
    ui::StatusBar bar;
    bar.background = {3, 200.0F, 80.0F};
    for (std::size_t i = 0; i < bar.hit_points.size(); ++i) {
        bar.hit_points[i] = {static_cast<std::uint32_t>(10 + i), 128.0F, 8.0F};
    }
    for (std::size_t i = 0; i < bar.experience.size(); ++i) {
        bar.experience[i] = {static_cast<std::uint32_t>(60 + i), 128.0F, 8.0F};
    }
    bar.poison = {4, 15.0F, 15.0F};
    bar.portraits = {{30, {5, 35.0F, 48.0F}}, {32, {6, 35.0F, 48.0F}}};
    // 'A' moves the pen by 10, 'b' and 'e' with an acute accent by 8 and 'c' by 7.
    bar.name_font.texture = 8;
    bar.name_font.glyphs['A'] = {{0, 0, 10, 12}, 10.0F};
    bar.name_font.glyphs['b'] = {{10, 0, 9, 12}, 8.0F};
    bar.name_font.glyphs['c'] = {{20, 0, 7, 12}, 7.0F};
    bar.name_font.glyphs[0xE9] = {{30, 0, 8, 12}, 8.0F};
    return bar;
}

std::vector<Sprite> sprites_of(const Member& member, double seconds = 0.0, float screen_height = 600.0F) {
    std::vector<Sprite> sprites;
    status_bar().add(sprites, member, seconds, screen_height);
    return sprites;
}

// A member of a body type that has no portrait, with nothing but its hit points.
std::vector<Sprite> sprites_of(int points, int most_points, double seconds = 0.0, float screen_height = 600.0F) {
    return sprites_of(Member{.hit_points = points, .most_hit_points = most_points}, seconds, screen_height);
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

TEST_CASE("the status bar has a second bar under the first for how far the experience of the member is from the "
          "total of its level to that of the next") {
    const auto experience = [](int had, int of_level, int of_next_level, double seconds = 0.0) {
        return sprites_of(Member{.experience = had,
                                 .experience_of_level = of_level,
                                 .experience_of_next_level = of_next_level},
                          seconds);
    };
    // Half of the way from 2,000 to 6,000.
    CHECK(experience(4000, 2000, 6000).back() == Sprite{60, {0, 0, 64, 8}, {47, 39, 64, 8}, Filter::Nearest});
    CHECK(experience(6000, 2000, 6000).back().source.width == 126.0F);
    SUBCASE("it is full for a member that has yet to level up, and not there at the start of a level") {
        CHECK(experience(50000, 2000, 6000).back().source.width == 126.0F);
        CHECK(experience(2000, 2000, 6000).size() == 1);
        CHECK(experience(2032, 2000, 6000).size() == 1);
        CHECK(experience(2033, 2000, 6000).back().source.width == 3.0F);
        CHECK(experience(1000, 2000, 6000).size() == 1);
    }
    SUBCASE("it is not there when the next level asks for no more than this one") {
        CHECK(experience(4000, 2000, 2000).size() == 1);
        CHECK(experience(4000, 6000, 2000).size() == 1);
    }
    SUBCASE("experience in the thousands of millions is not too much for it") {
        CHECK(experience(2'000'000'000, 0, 2'100'000'000).back().source.width == 120.0F);
    }
    SUBCASE("it shows the next of its 17 frames every 76 thousandths of a second") {
        CHECK(experience(4000, 2000, 6000, 0.08).back().texture == 61);
        CHECK(experience(4000, 2000, 6000, 16 * 0.076 + 0.01).back().texture == 76);
        CHECK(experience(4000, 2000, 6000, 17 * 0.076 + 0.01).back().texture == 60);
    }
}

TEST_CASE("the status bar has the name of the member, centred on 114 pixels from its left and cut to 122 pixels") {
    const auto name = [](std::string_view text, float screen_height = 600.0F) {
        auto sprites = sprites_of(Member{.name = text}, 0.0, screen_height);
        // Without the background.
        sprites.erase(sprites.begin());
        return sprites;
    };
    CHECK(name("Ab") == std::vector<Sprite>{{8, {0, 0, 10, 12}, {105, 6, 10, 12}, Filter::Nearest},
                                            {8, {10, 0, 9, 12}, {115, 6, 9, 12}, Filter::Nearest}});
    CHECK(name("").empty());
    SUBCASE("half of a width that is odd is rounded down") {
        CHECK(name("c").front().target == ui::Rect{111, 6, 7, 12});
        CHECK(name("Ac").front().target.x == 106.0F);
    }
    SUBCASE("of a name that is too long, the first letters that fit are centred") {
        // Twelve of them are 120 pixels long, and thirteen 130.
        const auto cut = name("AAAAAAAAAAAAAbc");
        CHECK(cut.size() == 12);
        CHECK(cut.front().target.x == 54.0F);
        CHECK(cut.back().target.x == 164.0F);
        // 120 of 'A' and 'c' are longer than 122, and nothing after it is tried.
        CHECK(name("AAAAAAAAAAAAcb").size() == 12);
    }
    SUBCASE("a letter outside ASCII, in UTF-8, is one glyph, and a name is not cut inside it") {
        const Sprite accented{8, {30, 0, 8, 12}, {115, 6, 8, 12}, Filter::Nearest};
        CHECK(name("A\xC3\xA9") ==
              std::vector<Sprite>{{8, {0, 0, 10, 12}, {105, 6, 10, 12}, Filter::Nearest}, accented});
        // Eleven 'A' and the letter are 118 pixels long.
        const auto cut = name("AAAAAAAAAAA\xC3\xA9" "A");
        CHECK(cut.size() == 12);
        CHECK(cut.back().source == accented.source);
    }
    SUBCASE("it is scaled with the bar") {
        CHECK(name("Ab", 1200.0F) == std::vector<Sprite>{{8, {0, 0, 10, 12}, {210, 12, 20, 24}, Filter::Nearest},
                                                         {8, {10, 0, 9, 12}, {230, 12, 18, 24}, Filter::Nearest}});
        CHECK(name("Ab", 900.0F).front() == Sprite{8, {0, 0, 10, 12}, {157.5F, 9, 15, 18}, Filter::Linear});
    }
}

TEST_CASE("the status bar has the portrait of the body type of the member, and a drop while it is poisoned") {
    const Member member{.name = "A",
                        .hit_points = 40,
                        .most_hit_points = 40,
                        .experience = 4000,
                        .experience_of_level = 2000,
                        .experience_of_next_level = 6000,
                        .poisoned = true,
                        .body_type = 32};
    // In the order in which they are drawn.
    CHECK(sprites_of(member, 0.0, 1200.0F) ==
          std::vector<Sprite>{{3, {0, 0, 200, 80}, {0, 0, 400, 160}, Filter::Nearest},
                              {6, {0, 0, 35, 48}, {12, 12, 70, 96}, Filter::Nearest},
                              {8, {0, 0, 10, 12}, {218, 12, 20, 24}, Filter::Nearest},
                              {10, {0, 0, 126, 8}, {94, 52, 252, 16}, Filter::Nearest},
                              {60, {0, 0, 64, 8}, {94, 78, 128, 16}, Filter::Nearest},
                              {4, {0, 0, 15, 15}, {314, 60, 30, 30}, Filter::Nearest}});
    CHECK(sprites_of(Member{.body_type = 30}).back().texture == 5);
    CHECK(sprites_of(Member{.body_type = 49}).size() == 1);
    CHECK(sprites_of(Member{.poisoned = true}).back() == Sprite{4, {0, 0, 15, 15}, {157, 30, 15, 15}, Filter::Nearest});
    CHECK(ui::StatusBar::experience_frame_file(16) == "interface/Bar_XPAnim_v2/Bar_XPAnim0016.bmp");
    CHECK(ui::StatusBar::portrait_file(30) == "interface/Portrait/Port_PC30.bmp");
    CHECK(ui::StatusBar::portrait_file(5) == "interface/Portrait/Port_PC05.bmp");
}
