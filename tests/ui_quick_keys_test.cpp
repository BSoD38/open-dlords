#include <doctest/doctest.h>

#include "engine/ui/quick_keys.h"
#include "ui_sprites.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace ui = odl::ui;
using ui::QuickKeys;
using ui::Sprite;

namespace {

constexpr std::uint32_t icon_sheet = 20;

ui::Region small_icon(float number) { return {icon_sheet, {25.0F * number, 0, 25, 25}}; }

} // namespace

TEST_CASE("the panel of the quick keys shows each key's item, and the spell that is ready with its name") {
    const QuickKeys panel{.panel = {1, 279, 99},
                          .plate = {2, 220, 21},
                          .divider = {3, 9, 17},
                          .white = {4, 1, 1},
                          .font = font_of(30, 6)};
    QuickKeys::State state;
    state.keys[0] = {.icon = small_icon(1), .count = 12};
    state.keys[6] = {.icon = small_icon(2)};
    const auto drawn = [&] {
        std::vector<Sprite> sprites;
        panel.add(sprites, state, 800, 600);
        return sprites;
    };
    const auto under = [&](float x, float y) { return QuickKeys::under(state, x, y, 800, 600); };

    const auto sprites = drawn();
    CHECK(sprites.front() == whole(panel.panel, 511, 500));
    const auto icons = with_texture(sprites, icon_sheet);
    REQUIRE(icons.size() == 2);
    CHECK(icons[0].target == ui::Rect{616, 514, 25, 25});
    CHECK(icons[1].target == ui::Rect{706, 552, 25, 25});
    CHECK(shows(sprites, panel.font, "12", 616 + 26 - 12, 530));
    CHECK(with_texture(sprites, 30).size() == 2);
    CHECK(with_texture(sprites, 2).empty());

    CHECK(under(611, 509) == 0);
    CHECK(under(645, 543) == 0);
    CHECK(under(646, 543) == std::nullopt);
    CHECK(under(706, 552) == 6);
    CHECK(under(661, 514) == std::nullopt);
    CHECK(under(540, 520) == std::nullopt);
    CHECK(QuickKeys::under(state, (1066 - 289 + 105) * 1.8F, 514 * 1.8F, 1920, 1080) == 0);

    SUBCASE("the large icon lacks its edges, also where it shows a charge") {
        using Charge = ui::PackIcon::Charge;
        state.large = {.icon = {.icon = {icon_sheet, {100, 0, 66, 66}},
                                .charge = Charge::Crystal,
                                .spent = ui::Region{icon_sheet, {200, 0, 66, 66}},
                                .charges = 5,
                                .max_charges = 10},
                       .name = "Gust",
                       .count = 7};
        const auto large = drawn();
        const auto halves = with_texture(large, icon_sheet);
        REQUIRE(halves.size() == 4);
        CHECK(halves[0].source == ui::Rect{206, 6, 54, 27});
        CHECK(halves[0].target == ui::Rect{542, 519, 54, 27});
        CHECK(halves[1].source == ui::Rect{106, 33, 54, 27});
        CHECK(halves[1].target == ui::Rect{542, 546, 54, 27});
        CHECK(shows(large, panel.font, "GUST", 547, 490));
        const auto plates = with_texture(large, 2);
        REQUIRE(plates.size() == 2);
        CHECK(plates[0].source == ui::Rect{0, 0, 24 + 46, 21});
        CHECK(plates[0].target == ui::Rect{524, 485, 24 + 46, 21});
        CHECK(with_texture(large, 3) == std::vector<Sprite>{whole(panel.divider, 585, 487)});
        CHECK(plates[1].source == ui::Rect{220 - 35, 0, 35, 21});
        CHECK(plates[1].target == ui::Rect{594, 485, 35, 21});
        CHECK(shows(large, panel.font, "7", 594 + 13 - 3, 490));
        CHECK(under(536, 513) == QuickKeys::large_field);
        CHECK(under(601, 578) == QuickKeys::large_field);
        CHECK(under(602, 578) == std::nullopt);
    }
}
