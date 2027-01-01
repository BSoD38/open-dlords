#include <doctest/doctest.h>

#include "engine/ui/gear_page.h"
#include "ui_sprites.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace ui = odl::ui;
using ui::GearPage;
using ui::PackIcon;
using ui::Sprite;
using ui::Texture;

namespace {

constexpr std::uint32_t icon_sheet = 20;
constexpr Texture white{9, 1, 1};

// Invented words. The size of the page is that of the game.
GearPage page() {
    return {.page = {1, 300, 482},
            .white = white,
            .label_font = font_of(30, 6),
            .value_font = font_of(31, 8),
            .number_font = font_of(32, 5),
            .words = {"HULL", "WARD", "PULL", "HIT", "HURT", "PACE"},
            .penalty_words = "%d TOO WEAK",
            .figure = {2, 113, 266}};
}

GearPage::State wearing_everything() {
    GearPage::State state;
    for (std::size_t place = 0; place < GearPage::place_count; ++place) {
        const float size = place < 8 ? 32.0F : 66.0F;
        state.gear[place] = PackIcon{.icon = {icon_sheet, {100.0F * static_cast<float>(place), 0, size, size}}};
    }
    return state;
}

std::vector<Sprite> sprites_of(const GearPage::State& state, float width = 800, float height = 600) {
    std::vector<Sprite> sprites;
    page().add(sprites, state, width, height);
    return sprites;
}

} // namespace

TEST_CASE("the page of the gear stands at the left edge of the screen, and the player shows through its hole") {
    const auto made = page();
    const auto sprites = sprites_of({});
    REQUIRE(sprites.size() > 3);
    CHECK(sprites[0].texture == white.number);
    CHECK(sprites[0].target == ui::Rect{104, 173, 113, 266});
    CHECK(sprites[0].colour == ui::Colour{0, 0, 0, 144.0F / 255.0F});
    CHECK(sprites[1].texture == made.figure.number);
    CHECK(sprites[1].source == ui::Rect{0, 0, 113, 266});
    CHECK(sprites[1].target == sprites[0].target);
    CHECK(sprites[2] == whole(made.page, 10, 59));

    SUBCASE("on a wide screen it is as large as the height gives, at the same edge") {
        const auto wide = sprites_of({}, 1920, 1080);
        CHECK(wide[1].target.x == doctest::Approx(104 * 1.8F));
        CHECK(wide[1].target.height == doctest::Approx(266 * 1.8F));
        CHECK(wide[2].target.x == doctest::Approx(10 * 1.8F));
        CHECK(wide[2].target.y == doctest::Approx(59 * 1.8F));
        CHECK(wide[2].target.width == doctest::Approx(300 * 1.8F));
    }
    SUBCASE("before its image is taken there is no player") {
        auto without = made;
        without.figure = {};
        std::vector<Sprite> bare;
        without.add(bare, {}, 800, 600);
        CHECK(bare.size() == sprites.size() - 1);
        CHECK(bare[1] == whole(made.page, 10, 59));
    }
}

TEST_CASE("what the player wears is at its place on the page, over the page, and answers the pointer there") {
    const auto state = wearing_everything();
    const auto shown = with_texture(sprites_of(state), icon_sheet);
    REQUIRE(shown.size() == GearPage::place_count);
    // The first trinket, the helmet, the armour, the shield and the main weapon.
    CHECK(shown[0].target == ui::Rect{31, 92, 32, 32});
    CHECK(shown[3].target == ui::Rect{129, 92, 32, 32});
    CHECK(shown[9].target == ui::Rect{31, 234, 66, 66});
    CHECK(shown[13].target == ui::Rect{225, 234, 66, 66});
    CHECK(shown[14].target == ui::Rect{225, 305, 66, 66});
    CHECK(GearPage::top_of(14) == 305.0F);

    const auto made = page();
    for (const auto& [width, height] : {std::pair{800.0F, 600.0F}, {1920.0F, 1080.0F}}) {
        CAPTURE(width);
        const auto icons = with_texture(sprites_of(state, width, height), icon_sheet);
        for (std::size_t place = 0; place < icons.size(); ++place) {
            CAPTURE(place);
            const auto& at = icons[place].target;
            CHECK(made.under(state, at.x + 0.5F, at.y + 0.5F, width, height) == place);
            CHECK(made.under(state, at.x + at.width - 0.5F, at.y + at.height - 0.5F, width, height) == place);
            CHECK(made.under({}, at.x + 0.5F, at.y + 0.5F, width, height) == std::nullopt);
        }
        CHECK(made.under(state, 160 * height / 600, 300 * height / 600, width, height) == std::nullopt);
    }
}

TEST_CASE("the page of the gear has six numbers of the fight, the last two with their sign") {
    const auto made = page();
    const auto sprites = sprites_of({.numbers = {12, 34, 56, 78, 9, -10}});
    CHECK(shows(sprites, made.label_font, "HULL", 38, 474));
    CHECK(shows(sprites, made.label_font, "WARD", 38, 496));
    CHECK(shows(sprites, made.label_font, "PULL", 38, 518));
    CHECK(shows(sprites, made.label_font, "HIT", 177, 474));
    CHECK(shows(sprites, made.label_font, "HURT", 177, 496));
    CHECK(shows(sprites, made.label_font, "PACE", 177, 518));
    CHECK(shows(sprites, made.value_font, "12", 138 - 16, 474));
    CHECK(shows(sprites, made.number_font, "34", 138 - 10, 496));
    CHECK(shows(sprites, made.value_font, "56", 138 - 16, 518));
    CHECK(shows(sprites, made.number_font, "78", 277 - 10, 474));
    CHECK(shows(sprites, made.value_font, "+9", 277 - 16, 496));
    CHECK(shows(sprites, made.number_font, "-10", 277 - 15, 518));
    CHECK(shows(sprites_of({}), made.number_font, "+0", 277 - 10, 518));
}

TEST_CASE("a player too weak for its gear reads the penalty over its image") {
    const auto made = page();
    const auto sprites = sprites_of({.penalty = 7});
    // Ten glyphs, each 5 wide.
    CHECK(shows(sprites, made.number_font, "7 TOO WEAK", 160 - 25, 178));
    CHECK(sprites.back().texture == made.number_font.texture);
    CHECK(sprites_of({}).size() < sprites.size());
}
