#include <doctest/doctest.h>

#include "engine/ui/steam_target_frame.h"
#include "ui_sprites.h"

#include <cstdint>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Rect;
using ui::Sprite;
using Creature = ui::SteamTargetFrame::Creature;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t portrait = 2;
constexpr std::uint32_t letters = 3;
// Of the first of the four fonts of the level.
constexpr std::uint32_t digits = 4;

ui::SteamTargetFrame target_frame() {
    ui::SteamTargetFrame made{.texture = {art, 1024.0F, 512.0F},
                              .portrait = {portrait, 67.0F, 67.0F},
                              .name_font = font_of(letters, 7.0F),
                              .level_fonts = {}};
    for (std::uint32_t i = 0; i < made.level_fonts.size(); ++i) {
        made.level_fonts[i] = font_of(digits + i, 5.0F);
    }
    return made;
}

std::vector<Sprite> sprites_of(const Creature& creature, float width = 1280.0F, float height = 1024.0F) {
    std::vector<Sprite> sprites;
    target_frame().add(sprites, creature, width, height);
    return sprites;
}

Sprite piece(const Rect& source, const Rect& target) { return {art, source, target, Filter::Linear}; }

} // namespace

TEST_CASE("Steam's target frame has the portrait under its frame, and over it the bars and the icons") {
    const auto sprites = sprites_of({.name = "x",
                                     .level = 3,
                                     .hit_points = 1,
                                     .max_hit_points = 3,
                                     .mana = 300,
                                     .max_mana = 300,
                                     .poisoned = true,
                                     .afraid = true,
                                     .has_portrait = true});
    REQUIRE(!sprites.empty());
    CHECK(sprites.front() == Sprite{portrait, {0, 0, 67, 67}, {500, 46, 67, 67}, Filter::Linear});
    CHECK(with_texture(sprites, art) == std::vector{piece({22, 156, 262, 102}, {315, 34, 262, 102}),
                                                    piece({328, 41, 50, 10}, {325, 70, 50, 10}),
                                                    piece({328, 55, 152, 10}, {325, 84, 152, 10}),
                                                    piece({455, 160, 13, 18}, {458, 73, 13, 18}),
                                                    piece({410, 160, 17, 17}, {438, 73, 17, 17})});

    // An NPC has a crest. Without a portrait of the creature the ring is empty.
    const auto of_an_npc = sprites_of({.is_npc = true});
    CHECK(with_texture(of_an_npc, art) == std::vector{piece({9, 275, 275, 120}, {303, 16, 275, 120})});
    CHECK(with_texture(of_an_npc, portrait).empty());

    // At the left edge of a wide screen, where a pixel of the layout is 1.125 pixels wide and 1.0546875 high.
    CHECK(with_texture(sprites_of({}, 1920.0F, 1080.0F), art) ==
          std::vector{piece({22, 156, 262, 102}, {354, 36, 295, 108})});
}

TEST_CASE("Steam's target frame has the name with capitals, and the level in the font of how strong the creature is") {
    const auto made = target_frame();
    CHECK(shows(sprites_of({.name = "CAVE rat"}), made.name_font, "Cave Rat", 398 - 28, 61));

    const auto font_of_level = [&](int level, bool is_npc = false, bool is_hostile = false) {
        const auto sprites = sprites_of(
            {.level = level, .level_of_the_player = 10, .is_npc = is_npc, .is_hostile = is_hostile});
        return sprites.back().texture - digits;
    };
    CHECK(font_of_level(8) == 1);
    CHECK(font_of_level(9) == 2);
    CHECK(font_of_level(12) == 2);
    CHECK(font_of_level(13) == 3);
    CHECK(font_of_level(13, true) == 0);
    CHECK(font_of_level(13, true, true) == 3);

    // Two digits of 5 pixels, one pixel further on for an NPC.
    CHECK(shows(sprites_of({.level = 12}), made.level_fonts[3], "12", 531 - 5, 125));
    CHECK(shows(sprites_of({.level = 12, .is_npc = true}), made.level_fonts[0], "12", 532 - 5, 125));
}
