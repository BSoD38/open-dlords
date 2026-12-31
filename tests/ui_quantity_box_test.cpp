#include <doctest/doctest.h>

#include "engine/ui/mixture_panel.h"
#include "engine/ui/quantity_box.h"
#include "ui_sprites.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace ui = odl::ui;
using ui::AmountSlider;
using ui::MixturePanel;
using ui::QuantityBox;
using ui::Sprite;
using ui::Texture;
using Offer = QuantityBox::Offer;
using Part = AmountSlider::Part;
using Spot = QuantityBox::Spot;

namespace {

constexpr std::uint32_t icon_sheet = 20;
constexpr Texture white{9, 1, 1};
constexpr Texture button{2, 66, 23};
constexpr Texture lit_cross{7, 20, 20};
constexpr AmountSlider::Art slider{{4, 13, 22}, {5, 13, 22}, {6, 10, 10}};

ui::PackIcon icon_at(float number) { return {.icon = {icon_sheet, {100.0F * number, 0, 66, 66}}}; }

// Invented words. The sizes are those of the game, by which the box finds what is pressed.
QuantityBox box() {
    return {.box = {1, 313, 166},
            .button = button,
            .lit_cross = lit_cross,
            .white = white,
            .slider = slider,
            .label_font = font_of(30, 6),
            .value_font = font_of(31, 8),
            .number_font = font_of(32, 5),
            .labels = {"COUNT", "ODDS", "MEND"},
            .buttons = {"BACK", "LOOK", "SEW"},
            .value_word = "WORTH",
            .drop_word = "LEAVE"};
}

std::vector<Sprite> sprites_of(const QuantityBox::State& state, float x = 0, float y = 0) {
    std::vector<Sprite> sprites;
    box().add(sprites, state, x, y, 800, 600);
    return sprites;
}

MixturePanel panel() {
    return {.panel = {1, 313, 319},
            .button = button,
            .white = white,
            .slider = slider,
            .label_font = font_of(30, 6),
            .value_font = font_of(31, 8),
            .title = "POT",
            .quantity_word = "COUNT",
            .clear_word = "EMPTY",
            .mix_word = "STIR"};
}

} // namespace

TEST_CASE("the slider of an amount goes from one to the most") {
    AmountSlider made;

    SUBCASE("each press of an arrow is one, and lights it") {
        made.step(Part::Left, 5);
        CHECK(made.amount == 1);
        CHECK(made.left_lit > 0.0F);
        CHECK(made.right_lit == 0.0F);
        for (int amount = 2; amount <= 5; ++amount) {
            made.step(Part::Right, 5);
            CHECK(made.amount == amount);
        }
        CHECK(made.skull == 90);
        made.step(Part::Right, 5);
        CHECK(made.amount == 5);
        made.advance(1);
        CHECK(made.left_lit == 0.0F);
        CHECK(made.right_lit == 0.0F);
    }
    SUBCASE("the arrows reach every amount of a stack that has more than the track has pixels") {
        for (int amount = 2; amount <= 500; ++amount) {
            made.step(Part::Right, 500);
            REQUIRE(made.amount == amount);
        }
        CHECK(made.skull == 90);
    }
    SUBCASE("a dragged skull gives its share of the most") {
        made.drag(118 + 45, 10);
        CHECK(made.skull == 45);
        CHECK(made.amount == 6);
        made.drag(1000, 10);
        CHECK(made.skull == 90);
        CHECK(made.amount == 10);
        made.drag(0, 10);
        CHECK(made.skull == 0);
        CHECK(made.amount == 1);
        made.drag(1000, 1);
        CHECK(made.amount == 1);
        made.drag(1000, 0);
        CHECK(made.amount == 1);
    }
    SUBCASE("a step from a dragged skull goes on from its amount, and moves the skull to a place of the new one") {
        made.drag(118 + 45, 10);
        made.step(Part::Right, 10);
        CHECK(made.amount == 7);
        const int skull = made.skull;
        made.drag(118.0F + static_cast<float>(skull), 10);
        CHECK(made.amount == 7);
    }
}

TEST_CASE("the quantity box stands at the left with the item, what is offered for it, and its worth") {
    const auto made = box();
    const auto sprites =
        sprites_of({.offer = Offer::Cancel, .name = "Jam", .icon = icon_at(1), .price = 60, .slider = {.amount = 12}});
    CHECK(sprites.front() == whole(made.box, 10, 174));
    CHECK(shows(sprites, made.value_font, "Jam", 169 - 12, 207));
    CHECK(with_texture(sprites, icon_sheet).front().target == ui::Rect{29, 236, 66, 66});
    CHECK(shows(sprites, made.label_font, "COUNT", 110, 241));
    CHECK(shows(sprites, made.number_font, "12", 223 - 10, 241));
    CHECK(shows(sprites, made.label_font, "WORTH", 129 - 15, 292));
    CHECK(shows(sprites, made.value_font, "$60", 223 - 24, 292));
    CHECK(with_texture(sprites, 2) == std::vector<Sprite>{whole(button, 242, 236), whole(button, 242, 269)});
    CHECK(shows(sprites, made.label_font, "BACK", 275 - 12, 242));
    CHECK(shows(sprites, made.label_font, "LEAVE", 275 - 15, 275));
    CHECK(with_texture(sprites, 6) == std::vector<Sprite>{whole(slider.skull, 118, 267)});
    CHECK(with_texture(sprites, 4).empty());
    CHECK(with_texture(sprites, 5).empty());

    SUBCASE("an item that is not identified has the chance for it, and a worth that nobody knows") {
        const auto unknown = sprites_of({.offer = Offer::Identify, .percent = 35, .price = 60});
        CHECK(shows(unknown, made.label_font, "ODDS", 110, 241));
        CHECK(shows(unknown, made.number_font, "35%", 223 - 15, 241));
        CHECK(shows(unknown, made.value_font, "???", 223 - 24, 292));
        CHECK(shows(unknown, made.label_font, "LOOK", 275 - 12, 242));
    }
    SUBCASE("a worn one has how whole it would be") {
        const auto torn = sprites_of({.offer = Offer::Repair, .percent = 80, .price = 60});
        CHECK(shows(torn, made.label_font, "MEND", 110, 241));
        CHECK(shows(torn, made.number_font, "80%", 223 - 15, 241));
        CHECK(shows(torn, made.value_font, "$60", 223 - 24, 292));
        CHECK(shows(torn, made.label_font, "SEW", 275 - 9, 242));
    }
    SUBCASE("the arrows show after a press, and the cross under the pointer") {
        const QuantityBox::State pressed{.slider = {.skull = 30, .left_lit = 0.1F, .right_lit = 0.1F}};
        const auto lit = sprites_of(pressed, 280, 192);
        CHECK(with_texture(lit, 4) == std::vector<Sprite>{whole(slider.left, 103, 261)});
        CHECK(with_texture(lit, 6) == std::vector<Sprite>{whole(slider.skull, 148, 267)});
        CHECK(with_texture(lit, 5) == std::vector<Sprite>{whole(slider.right, 220, 261)});
        CHECK(with_texture(lit, 7) == std::vector<Sprite>{whole(lit_cross, 279, 191)});
        CHECK(with_texture(sprites_of(pressed, 278, 191), 7).empty());
    }
}

TEST_CASE("the pointer finds each part of the quantity box") {
    const auto made = box();
    const QuantityBox::State state{.icon = icon_at(1), .slider = {.skull = 30}};
    const auto under = [&](float x, float y) { return made.under(state, x, y, 800, 600); };
    CHECK(under(279, 191) == Spot::Cross);
    CHECK(under(298, 210) == Spot::Cross);
    CHECK(under(299, 211) == std::nullopt);
    // The left arrow answers up to the skull, and the right one from it.
    CHECK(under(103, 261) == Spot::Left);
    CHECK(under(145, 261) == Spot::Left);
    CHECK(under(148, 267) == Spot::Skull);
    CHECK(under(157, 276) == Spot::Skull);
    CHECK(under(158, 267) == Spot::Right);
    CHECK(under(232, 282) == Spot::Right);
    CHECK(under(233, 282) == std::nullopt);
    CHECK(under(242, 236) == Spot::Offer);
    CHECK(under(307, 258) == Spot::Offer);
    CHECK(under(242, 269) == Spot::Drop);
    CHECK(under(307, 291) == Spot::Drop);
    CHECK(under(29, 236) == Spot::Icon);
    CHECK(under(94, 301) == Spot::Icon);
    CHECK(under(95, 301) == std::nullopt);
    CHECK(made.under(state, 243 * 1.8F, 270 * 1.8F, 1920, 1080) == Spot::Drop);
}

TEST_CASE("the panel of a mixture has the reagents, four in a row, and what they make") {
    using Kind = MixturePanel::Spot::Kind;
    const auto made = panel();
    std::vector<ui::PackIcon> reagents;
    for (int i = 0; i < 6; ++i) {
        reagents.push_back(icon_at(static_cast<float>(i)));
    }
    MixturePanel::State state{.reagents = reagents, .slider = {.amount = 3}};
    const auto drawn = [&] {
        std::vector<Sprite> sprites;
        made.add(sprites, state, 800, 600);
        return sprites;
    };
    const auto under = [&](float x, float y) { return made.under(state, x, y, 800, 600); };

    SUBCASE("without a recipe it has its own title and nothing to mix") {
        const auto sprites = drawn();
        CHECK(sprites.front() == whole(made.panel, 10, 174));
        CHECK(shows(sprites, made.value_font, "POT", 169 - 12, 207));
        CHECK(shows(sprites, made.label_font, "COUNT", 111, 394));
        CHECK(shows(sprites, made.value_font, "0", 223 - 8, 394));
        CHECK(with_texture(sprites, 2) == std::vector<Sprite>{whole(button, 242, 389), whole(button, 242, 422)});
        CHECK(shows(sprites, made.label_font, "EMPTY", 275 - 15, 395));
        CHECK(shows(sprites, made.label_font, "STIR", 275 - 12, 428));
        const auto icons = with_texture(sprites, icon_sheet);
        REQUIRE(icons.size() == 6);
        CHECK(icons[3].target == ui::Rect{29 + 213, 232, 66, 66});
        CHECK(icons[4].target == ui::Rect{29, 232 + 71, 66, 66});
        CHECK(under(250, 430) == std::nullopt);
        CHECK(under(30, 390) == std::nullopt);
    }
    SUBCASE("with one it has the result's name and icon, and how many") {
        state.result = icon_at(8);
        state.result_name = "Soup";
        const auto sprites = drawn();
        CHECK(shows(sprites, made.value_font, "Soup", 169 - 16, 207));
        CHECK(shows(sprites, made.value_font, "3", 223 - 8, 394));
        CHECK(with_texture(sprites, icon_sheet).front().target == ui::Rect{29, 389, 66, 66});
        CHECK(with_texture(sprites, 6) == std::vector<Sprite>{whole(slider.skull, 118, 428)});
        CHECK(under(250, 430) == MixturePanel::Spot{Kind::Mix});
        CHECK(under(30, 390) == MixturePanel::Spot{Kind::Result});
    }
    CHECK(under(30, 304) == MixturePanel::Spot{Kind::Reagent, 4});
    CHECK(under(250, 395) == MixturePanel::Spot{Kind::Clear});
    CHECK(under(104, 423) == MixturePanel::Spot{Kind::Left});
    CHECK(under(119, 430) == MixturePanel::Spot{Kind::Skull});
    CHECK(under(221, 423) == MixturePanel::Spot{Kind::Right});
    CHECK(MixturePanel::reagent_y(4) == 303.0F);
}
