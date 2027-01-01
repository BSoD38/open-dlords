#include <doctest/doctest.h>

#include "engine/ui/steam_cast_bar.h"
#include "ui_sprites.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Rect;
using ui::Sprite;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t letters = 2;

ui::SteamCastBar cast_bar() { return {.texture = {art, 256.0F, 128.0F}, .name_font = font_of(letters, 7.0F)}; }

std::vector<Sprite> sprites_of(std::string_view spell, float done, float width = 1280.0F, float height = 1024.0F) {
    std::vector<Sprite> sprites;
    cast_bar().add(sprites, spell, done, width, height);
    return sprites;
}

Sprite piece(const Rect& source, const Rect& target) { return {art, source, target, Filter::Linear}; }

constexpr Rect frame{2, 2, 232, 28};
constexpr Rect bar_end{4, 63, 15, 32};

} // namespace

TEST_CASE("Steam's cast bar fills up to its end as the cast goes on") {
    const auto frame_alone = std::vector{piece(frame, {524, 869, 232, 28})};
    CHECK(with_texture(sprites_of("Dull Spark", 0.0F), art) == frame_alone);
    // Less than a pixel.
    CHECK(with_texture(sprites_of("Dull Spark", 0.0046F), art) == frame_alone);
    CHECK(with_texture(sprites_of("Dull Spark", 0.5F), art) ==
          std::vector{piece(frame, {524, 869, 232, 28}), piece({5, 36, 113, 22}, {527, 872, 113, 22}),
                      piece(bar_end, {633, 866, 15, 32})});
    CHECK(with_texture(sprites_of("Dull Spark", 1.0F), art) ==
          std::vector{piece(frame, {524, 869, 232, 28}), piece({5, 36, 220, 22}, {527, 872, 220, 22}),
                      piece(bar_end, {740, 866, 15, 32})});
}

TEST_CASE("Steam's cast bar has the name of the spell in small letters in its middle, under the end of the bar") {
    const auto font = cast_bar().name_font;
    // 10 letters of 7 pixels, then 3: a half of a pixel is cut off.
    auto sprites = sprites_of("DULL Spark", 0.5F);
    CHECK(shows(sprites, font, "dull spark", 524 + 78, 884));
    CHECK(sprites.back().texture == art);
    CHECK(shows(sprites_of("\xC3\x89lf", 0.0F), font, "\xC3\xA9lf", 524 + 102, 884));
}

TEST_CASE("Steam's cast bar stays in the middle of a wide screen") {
    // A pixel of the layout is 1.125 pixels wide and 1.0546875 high there, and the area of 4:3 starts 240 pixels in.
    const auto sprites = sprites_of("elf", 0.5F, 1920.0F, 1080.0F);
    CHECK(with_texture(sprites, art) ==
          std::vector{piece(frame, {830, 917, 261, 30}), piece({5, 36, 113, 22}, {833, 920, 127, 23}),
                      piece(bar_end, {952, 913, 17, 34})});
    std::vector<Sprite> name;
    ui::add_text(name, cast_bar().name_font, "elf", (524 + 102) * 1.125F + 240, 884 * 1.0546875F, {1, 1, 1, 1},
                 {1.125F, 1.0546875F});
    CHECK(with_texture(sprites, letters) == name);
}
