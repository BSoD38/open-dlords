#include <doctest/doctest.h>

#include "engine/ui/player_frame.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Sprite;
using Player = ui::PlayerFrame::Player;

namespace {

// Invented fonts. In the font of the name, texture 8, 'A' moves the pen by 10 and 'b' by 7, and the top of 'A' is 9
// above the line and that of 'b' 6. In the font of the level, texture 9, a digit moves the pen by 5, is 6 wide and
// has its top 8 above the line.
ui::PlayerFrame player_frame() {
    ui::PlayerFrame made;
    made.texture = {7, 512.0F, 512.0F};
    made.class_icons = {6, 1024.0F, 768.0F};
    made.white = {5, 1.0F, 1.0F};
    made.name_font.texture = 8;
    made.name_font.glyphs['A'] = {{0, 0, 11, 9}, 10.0F, -9.0F};
    made.name_font.glyphs['b'] = {{20, 0, 8, 6}, 7.0F, -6.0F};
    made.level_font.texture = 9;
    for (int digit = 0; digit < 10; ++digit) {
        made.level_font.glyphs[static_cast<std::size_t>('0' + digit)] = {
            {static_cast<float>(digit * 6), 0, 6, 8}, 5.0F, -8.0F};
    }
    return made;
}

// With the sprites of the level, which every player has.
std::vector<Sprite> all_sprites_of(const Player& player, float screen_width = 1280.0F, float screen_height = 1024.0F) {
    std::vector<Sprite> sprites;
    player_frame().add(sprites, player, screen_width, screen_height);
    return sprites;
}

// A player of level 0, without the one sprite of its level.
std::vector<Sprite> sprites_of(const Player& player, float screen_width = 1280.0F, float screen_height = 1024.0F) {
    auto sprites = all_sprites_of(player, screen_width, screen_height);
    REQUIRE(!sprites.empty());
    CHECK(sprites.back().texture == 9);
    sprites.pop_back();
    return sprites;
}

const Sprite frame{7, {9, 5, 275, 121}, {12, 16, 275, 121}, Filter::Linear};

} // namespace

TEST_CASE("the player frame of Steam is its frame and, over it, as much of the bars of the hit points and of the "
          "mana as the player has of each") {
    SUBCASE("a full bar is 152 pixels long") {
        CHECK(sprites_of({.hit_points = 40, .max_hit_points = 40, .mana = 9, .max_mana = 9}) ==
              std::vector<Sprite>{frame,
                                  {7, {328, 41, 152, 10}, {113, 70, 152, 10}, Filter::Linear},
                                  {7, {328, 55, 152, 10}, {113, 84, 152, 10}, Filter::Linear}});
    }
    SUBCASE("a bar is cut on the right, to a whole number of pixels") {
        const auto sprites = sprites_of({.hit_points = 20, .max_hit_points = 40, .mana = 1, .max_mana = 3});
        REQUIRE(sprites.size() == 3);
        CHECK(sprites[1] == Sprite{7, {328, 41, 76, 10}, {113, 70, 76, 10}, Filter::Linear});
        // 152 times 1 over 3 is 50 and two thirds.
        CHECK(sprites[2] == Sprite{7, {328, 55, 50, 10}, {113, 84, 50, 10}, Filter::Linear});
    }
    SUBCASE("a bar is no longer for more than the most, and is not there for less than a pixel of it") {
        CHECK(sprites_of({.hit_points = 90, .max_hit_points = 40, .mana = 30, .max_mana = 9}) ==
              sprites_of({.hit_points = 40, .max_hit_points = 40, .mana = 9, .max_mana = 9}));
        CHECK(sprites_of({.hit_points = 1, .max_hit_points = 153, .mana = -4, .max_mana = 9}) ==
              std::vector<Sprite>{frame});
        CHECK(sprites_of({.hit_points = 1, .max_hit_points = 152}).size() == 2);
    }
    SUBCASE("a player of the rules of the Collector's Edition, where the most mana is 0, has no bar of the mana") {
        CHECK(sprites_of({.hit_points = 5, .max_hit_points = 5, .mana = 3}).size() == 2);
        CHECK(sprites_of({}) == std::vector<Sprite>{frame});
    }
}

TEST_CASE("the player frame of Steam has a small bar of how far the player is from its level to the next one") {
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
        const auto sprites = sprites_of({.hit_points = 5,
                                         .max_hit_points = 5,
                                         .mana = 2,
                                         .max_mana = 2,
                                         .experience = 5,
                                         .experience_of_next_level = 10});
        REQUIRE(sprites.size() == 4);
        CHECK(sprites[3].source == ui::Rect{328, 158, 19, 11});
    }
}

TEST_CASE("the player frame of Steam has an icon while the player is poisoned and one while it is afraid, in a row "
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

TEST_CASE("the player frame of Steam has the name of the player in white, with its middle 187 pixels across") {
    SUBCASE("each glyph stands on the line at 61 down") {
        // "Ab" is 17 wide, and half of that is 8.
        CHECK(sprites_of({.name = "Ab"}) == std::vector<Sprite>{frame,
                                                                  {8, {0, 0, 11, 9}, {179, 52, 11, 9}},
                                                                  {8, {20, 0, 8, 6}, {189, 55, 8, 6}}});
    }
    SUBCASE("it comes after the icons") {
        const auto sprites = sprites_of({.name = "A", .poisoned = true});
        REQUIRE(sprites.size() == 3);
        CHECK(sprites[1].texture == 7);
        CHECK(sprites[2] == Sprite{8, {0, 0, 11, 9}, {182, 52, 11, 9}});
    }
    SUBCASE("every word has a capital first and small letters after it") {
        using ui::PlayerFrame;
        CHECK(PlayerFrame::shown_name("brom") == "Brom");
        CHECK(PlayerFrame::shown_name("BROM THE bold") == "Brom The Bold");
        CHECK(PlayerFrame::shown_name("mac-ARTHUR o'NEIL 2nd") == "Mac-Arthur O'neil 2Nd");
        CHECK(PlayerFrame::shown_name(" 'tis") == " 'Tis");
        CHECK(PlayerFrame::shown_name("") == "");
        // The letters from U+00C0 on are capitals up to U+00DE and small ones up to U+00FF.
        CHECK(PlayerFrame::shown_name("\xC3\xA9L\xC3\x89"
                                      "A") == "\xC3\x89l\xC3\xA9"
                                              "a");
        // U+00DF and U+00FF are small letters without a capital.
        CHECK(PlayerFrame::shown_name("STRAU\xC3\x9F \xC3\xBFVES") == "Strau\xC3\x9F \xC3\xBFves");
        // U+0141 and U+0142, past the character codes of the game, are inside a word and keep their case.
        CHECK(PlayerFrame::shown_name("\xC5\x81UKASZ \xC5\x82"
                                      "EBA") == "\xC5\x81ukasz \xC5\x82"
                                                "eba");
        // "aB" is shown as "Ab".
        CHECK(sprites_of({.name = "aB"}) == sprites_of({.name = "Ab"}));
    }
}

TEST_CASE("the player frame of Steam has the level of the player as a number in white, with its middle 54 pixels "
          "across, on the line at 125 down") {
    const auto level_of = [](int level) {
        auto sprites = all_sprites_of({.level = level});
        sprites.erase(sprites.begin());
        return sprites;
    };
    // One digit is 5 wide, and half of that is 2.
    CHECK(level_of(7) == std::vector<Sprite>{{9, {42, 0, 6, 8}, {52, 117, 6, 8}}});
    CHECK(level_of(12) == std::vector<Sprite>{{9, {6, 0, 6, 8}, {49, 117, 6, 8}}, {9, {12, 0, 6, 8}, {54, 117, 6, 8}}});
    // After the name.
    const auto sprites = all_sprites_of({.name = "A", .level = 3});
    REQUIRE(sprites.size() == 3);
    CHECK(sprites[1].texture == 8);
    CHECK(sprites[2].texture == 9);
}

TEST_CASE("the player frame of Steam has the icon of a class of the player, at 75, 94 and 0.66 of its size") {
    using Classes = std::array<std::int8_t, 5>;
    using ui::PlayerFrame;
    SUBCASE("the class is the first one, unless the player has a third, a fourth or a fifth") {
        CHECK(PlayerFrame::shown_class(Classes{3, 0, 0, 0, 0}) == 3);
        CHECK(PlayerFrame::shown_class(Classes{3, 9, 0, 0, 0}) == 3);
        CHECK(PlayerFrame::shown_class(Classes{3, 9, 12, 0, 0}) == 12);
        CHECK(PlayerFrame::shown_class(Classes{3, 9, 0, 14, 0}) == 14);
        // The third comes before the fourth, and the fifth before all.
        CHECK(PlayerFrame::shown_class(Classes{3, 9, 12, 14, 0}) == 12);
        CHECK(PlayerFrame::shown_class(Classes{3, 9, 12, 14, 30}) == 30);
        CHECK(PlayerFrame::shown_class(Classes{3, 0, 0, 0, 30}) == 30);
    }
    SUBCASE("a class that the player is still on the quest for, below 0, does not count") {
        CHECK(PlayerFrame::shown_class(Classes{3, 9, -12, 0, -30}) == 3);
        CHECK(PlayerFrame::shown_class(Classes{3, 9, -12, 14, 0}) == 14);
    }
    SUBCASE("a player without a class has none") {
        CHECK(PlayerFrame::shown_class(Classes{}) == 0);
        CHECK(PlayerFrame::shown_class({}) == 0);
        CHECK(all_sprites_of({.classes = Classes{}}).back().texture == 9);
    }
    SUBCASE("the icons are 52 pixels square, 54 apart, seven to a row from 612, 320 on") {
        const auto icon_of = [](std::int8_t number, float screen_width = 1280.0F, float screen_height = 1024.0F) {
            // After the level.
            const auto sprites = all_sprites_of({.classes = Classes{number}}, screen_width, screen_height);
            REQUIRE(sprites.size() == 3);
            CHECK(sprites[1].texture == 9);
            return sprites[2];
        };
        // 52 times 0.66 is 34.32.
        CHECK(icon_of(1) == Sprite{6, {612, 320, 52, 52}, {75, 94, 34, 34}, Filter::Linear});
        CHECK(icon_of(7).source == ui::Rect{936, 320, 52, 52});
        CHECK(icon_of(8).source == ui::Rect{612, 374, 52, 52});
        CHECK(icon_of(42).source == ui::Rect{936, 590, 52, 52});
        // Twice as large: 104 times 0.66 is 68.64.
        CHECK(icon_of(1, 2560.0F, 2048.0F).target == ui::Rect{150, 188, 68, 68});
        // 0.625 across and 0.75 down: 52 is 32.5 and 39, rounded to 33 and 39, which are 21.78 and 25.74 at 0.66.
        CHECK(icon_of(1, 800.0F, 768.0F).target == ui::Rect{47, 71, 21, 25});
    }
}

TEST_CASE("the player frame of Steam has, under its frame, the breath that the player has spent, in blue that "
          "rises over the place of the portrait") {
    // Half of what is under it shows through.
    const ui::Colour blue{0.0F, 128.0F / 255.0F, 1.0F, 128.0F / 255.0F};
    const auto water = [&](ui::Rect target) { return Sprite{5, {0, 0, 1, 1}, target, Filter::Nearest, blue}; };
    const auto with = [](int breath, int max_breath = 67) {
        return sprites_of({.breath = breath, .max_breath = max_breath});
    };
    SUBCASE("a breath that is whole shows nothing, and neither does one that the frame is not given") {
        CHECK(with(67) == std::vector<Sprite>{frame});
        CHECK(with(80) == std::vector<Sprite>{frame});
        CHECK(with(0, 0) == std::vector<Sprite>{frame});
    }
    SUBCASE("the column in the middle is as high a share of the 67 pixels as is spent, from the lower edge") {
        // 7 are spent: no more than the 8 that the columns at the sides stay above the lower edge.
        CHECK(with(60) == std::vector<Sprite>{water({31, 106, 51, 7}), frame});
        CHECK(with(59) == std::vector<Sprite>{water({31, 105, 51, 8}), frame});
    }
    SUBCASE("the columns at the sides are 8 wide and end 8 above the lower edge") {
        CHECK(with(47) == std::vector<Sprite>{water({23, 93, 8, 12}), water({31, 93, 51, 20}),
                                              water({82, 93, 8, 12}), frame});
    }
    SUBCASE("they reach no higher than 8 below the upper edge") {
        CHECK(with(2) == std::vector<Sprite>{water({23, 54, 8, 51}), water({31, 48, 51, 65}),
                                             water({82, 54, 8, 51}), frame});
        const std::vector<Sprite> all{water({23, 54, 8, 51}), water({31, 46, 51, 67}), water({82, 54, 8, 51}),
                                      frame};
        CHECK(with(0) == all);
        CHECK(with(-3) == all);
    }
    SUBCASE("what is left of the breath is counted in whole pixels, rounded down") {
        // 30 of 60 are 33 pixels and a half: 34 are spent.
        CHECK(with(30, 60).front() == water({23, 79, 8, 26}));
        CHECK(with(30, 60)[1] == water({31, 79, 51, 34}));
    }
    SUBCASE("each side of a rectangle is scaled and rounded by itself") {
        // 0.625 across and 0.75 down.
        CHECK(sprites_of({.breath = 47, .max_breath = 67}, 800.0F, 768.0F) ==
              std::vector<Sprite>{water({14, 70, 5, 9}),
                                  water({19, 70, 32, 15}),
                                  water({51, 70, 5, 9}),
                                  {7, {9, 5, 275, 121}, {8, 12, 172, 91}, Filter::Linear}});
    }
}

TEST_CASE("the player frame of Steam has, under all else, the portrait of the player once there is one") {
    auto with_portrait = player_frame();
    with_portrait.portrait = {4, 67.0F, 67.0F};
    std::vector<Sprite> sprites;
    with_portrait.add(sprites, {.breath = 0, .max_breath = 12}, 1280.0F, 1024.0F);
    REQUIRE(sprites.size() == 6);
    CHECK(sprites[0] == Sprite{4, {0, 0, 67, 67}, {23, 46, 67, 67}, Filter::Linear});
    // The breath, then the frame.
    CHECK(sprites[1].texture == 5);
    CHECK(sprites[4] == frame);

    SUBCASE("scaled as the pieces of the frame are") {
        sprites.clear();
        with_portrait.add(sprites, {}, 1920.0F, 1080.0F);
        REQUIRE(!sprites.empty());
        CHECK(sprites[0] == Sprite{4, {0, 0, 67, 67}, {26, 49, 75, 71}, Filter::Linear});
    }
    SUBCASE("none before") {
        CHECK(sprites_of({}).front() == frame);
    }
}

TEST_CASE("the portrait of the player frame is what its ring shows of the image of the player, cut round by the "
          "mask of the frame's texture") {
    // An image whose every pixel has its place for its colour, and an art whose alpha is its column.
    odl::formats::Image portrait_image{128, 128, false, {}};
    for (std::uint32_t pixel = 0; pixel < 128 * 128; ++pixel) {
        portrait_image.rgba.insert(portrait_image.rgba.end(),
                                   {std::byte(pixel % 128), std::byte(pixel / 128), std::byte{200}, std::byte{255}});
    }
    odl::formats::Image art{512, 512, true, {}};
    for (std::uint32_t pixel = 0; pixel < 512 * 512; ++pixel) {
        const auto column = pixel % 512;
        const auto alpha = column == 330 ? 0 : column == 331 ? 255 : 51;
        art.rgba.insert(art.rgba.end(), {std::byte{9}, std::byte{9}, std::byte{9}, std::byte(alpha)});
    }
    // The mask is at 330, 75 of the art, where the row counts for nothing here.
    const auto shown = ui::PlayerFrame::shown_portrait(portrait_image, art);
    CHECK(shown.width == 67);
    CHECK(shown.height == 67);
    CHECK(shown.has_alpha);
    REQUIRE(shown.rgba.size() == 67 * 67 * 4);
    const auto pixel = [&](std::size_t x, std::size_t y) {
        const auto* at = &shown.rgba[(y * 67 + x) * 4];
        return std::array{std::to_integer<int>(at[0]), std::to_integer<int>(at[1]), std::to_integer<int>(at[2]),
                          std::to_integer<int>(at[3])};
    };
    // Nothing shows where the mask has no alpha, and the pixel at 31 + 1, 46 of the image where it has all.
    CHECK(pixel(0, 0) == std::array{0, 0, 0, 0});
    CHECK(pixel(1, 0) == std::array{32, 46, 200, 255});
    // Elsewhere a fifth of the colours, which the renderer of sprites takes multiplied by their alpha.
    CHECK(pixel(66, 66) == std::array{(31 + 66) / 5, (46 + 66) / 5, 40, 51});

    SUBCASE("an image that has not the pixels asked for is refused") {
        portrait_image.width = 97;
        CHECK_THROWS_AS(ui::PlayerFrame::shown_portrait(portrait_image, art), std::invalid_argument);
        CHECK_THROWS_AS(ui::PlayerFrame::shown_portrait({128, 128, false, {}}, art), std::invalid_argument);
        CHECK_THROWS_AS(ui::PlayerFrame::shown_portrait(art, {396, 512, true, std::vector<std::byte>(396 * 512 * 4)}),
                        std::invalid_argument);
    }
}

TEST_CASE("the player frame of Steam is laid out on a screen of 1280 by 1024 pixels") {
    const Player half{.hit_points = 20, .max_hit_points = 40};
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
    SUBCASE("the texts are scaled the same, where they start and each glyph, and are not rounded to a pixel") {
        // Twice as large: the glyphs are sampled between their texels only at a scale that is no whole number.
        CHECK(sprites_of({.name = "Ab"}, 2560.0F, 2048.0F) ==
              std::vector<Sprite>{{7, {9, 5, 275, 121}, {24, 32, 550, 242}, Filter::Linear},
                                  {8, {0, 0, 11, 9}, {358, 104, 22, 18}},
                                  {8, {20, 0, 8, 6}, {378, 110, 16, 12}}});
        const auto small = sprites_of({.name = "A"}, 800.0F, 768.0F);
        REQUIRE(small.size() == 2);
        // 182 across is 113.75, and 52 down 39.
        CHECK(small[1] == Sprite{8, {0, 0, 11, 9}, {113.75F, 39.0F, 6.875F, 6.75F}, Filter::Linear});
    }
}
