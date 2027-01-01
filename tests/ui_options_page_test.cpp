#include <doctest/doctest.h>

#include "engine/ui/options_page.h"
#include "ui_options_screen.h"
#include "ui_sprites.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Option;
using ui::OptionsPage;
using ui::OptionsScreen;
using ui::Sprite;
using Button = OptionsScreen::Button;
using State = OptionsPage::State;
using Sounds = std::vector<std::int32_t>;

namespace {

// Invented words, which name the option by its number.
OptionsPage made_page() {
    OptionsPage page{.wide_box = {20, 145, 21},
                     .narrow_box = {21, 101, 21},
                     .wide_rail = {22, 214, 22},
                     .narrow_rail = {23, 122, 22},
                     .thumb = {24, 10, 10},
                     .labels = {},
                     .choices = {}};
    for (const auto& strings : OptionsPage::strings) {
        page.labels[strings.option] = "L" + std::to_string(strings.label);
        for (std::uint32_t i = 0; i < strings.value_count; ++i) {
            page.choices[strings.option].push_back("V" + std::to_string(i));
        }
    }
    return page;
}

State made_state() {
    State state;
    for (const auto& strings : OptionsPage::strings) {
        state.values[strings.option] = strings.value_count > 0 ? 1 : 50;
    }
    return state;
}

std::vector<Sprite> sprites_of(const State& state, float width = 800, float height = 600) {
    std::vector<Sprite> sprites;
    made_page().add(sprites, state, made_options_screen(), width, height);
    return sprites;
}

std::optional<Button> press(State& state, float x, float y) { return made_page().press(state, x, y, 800, 600); }

} // namespace

TEST_CASE("the settings of 1.5C show each choice with its value, and each slider with its number") {
    const auto page = made_page();
    const auto shared = made_options_screen();
    auto state = made_state();
    state.values[Option::Gamma] = 25;
    state.values[Option::MusicVolume] = 75;
    state.values[Option::AmbientVolume] = 100;
    const auto sprites = sprites_of(state);
    CHECK(sprites[1] == whole(shared.backdrop, 0, 0));
    CHECK(shows(sprites, shared.title_font, "SETTINGS", 405 - 36, 531));
    CHECK(shows(sprites, shared.label_font, "THIS", 405 - 12, 557));
    CHECK(shows(sprites, shared.label_font, "THAT", 405 - 12, 569));
    CHECK(with_texture(sprites, 10) == std::vector{whole(shared.buttons[0], 357, 302)});
    CHECK(with_texture(sprites, 11) == std::vector{whole(shared.buttons[1], 357, 392)});
    CHECK(with_texture(sprites, 12) == std::vector{whole(shared.buttons[2], 357, 332)});
    CHECK(with_texture(sprites, 13) == std::vector{whole(shared.buttons[3], 357, 362)});
    CHECK(shows(sprites, shared.word_font, "TO KEYS", 403 - 24, 307));
    CHECK(shows(sprites, shared.word_font, "REST", 403 - 14, 397));

    CHECK(shows(sprites, shared.label_font, "L4018", 150 - 15, 136));
    CHECK(shows(sprites, shared.value_font, "V1", 150 - 5, 157));
    CHECK(shows(sprites, shared.value_font, "V1", 647 - 5, 157));
    CHECK(shows(sprites, shared.value_font, "V1", 208 - 5, 389));
    CHECK(with_texture(sprites, 20) == std::vector{whole(page.wide_box, 79, 150), whole(page.wide_box, 79, 195),
                                                   whole(page.wide_box, 79, 428), whole(page.wide_box, 575, 150)});
    CHECK(with_texture(sprites, 21).size() == 5);

    CHECK(with_texture(sprites, 22).size() == 7);
    CHECK(with_texture(sprites, 22).front() == whole(page.wide_rail, 44, 288));
    CHECK(with_texture(sprites, 23) ==
          std::vector{whole(page.narrow_rail, 522, 429), whole(page.narrow_rail, 654, 429),
                      whole(page.narrow_rail, 522, 475), whole(page.narrow_rail, 654, 475)});
    const auto thumbs = with_texture(sprites, 24);
    REQUIRE(thumbs.size() == 11);
    CHECK(thumbs[0] == whole(page.thumb, 59 + 87, 294));
    // 61.5 of 82, rounded.
    CHECK(thumbs[8] == whole(page.thumb, 669 + 62, 435));
    CHECK(thumbs[10] == whole(page.thumb, 669 + 82, 481));
    CHECK(shows(sprites, shared.value_font, "50", 59 + 87 + 5 - 5, 295));
    CHECK(shows(sprites, shared.value_font, "1.00", 555 + 87 + 5 - 10, 204));
    CHECK(shows(sprites, shared.value_font, "75", 669 + 41 + 5 - 5, 436));
}

TEST_CASE("an arrow of the settings of 1.5C changes its choice by one, and stops at the last value") {
    auto state = made_state();
    CHECK(press(state, 203, 151) == std::nullopt);
    CHECK(state.values[Option::MonsterDifficulty] == 2);
    CHECK(state.changed == Option::MonsterDifficulty);
    state.changed.reset();
    press(state, 222, 170);
    CHECK(state.values[Option::MonsterDifficulty] == 2);
    CHECK(state.changed == std::nullopt);
    CHECK(state.sounds == Sounds{23, 23});
    press(state, 160, 243);
    CHECK(state.values[Option::Compass] == 0);
    press(state, 160, 243);
    CHECK(state.values[Option::Compass] == 0);

    state = made_state();
    press(state, 223, 151);
    CHECK(state.sounds.empty());
    CHECK(press(state, 357, 302) == Button::OtherPage);
    CHECK(press(state, 400, 340) == Button::Defaults);
    CHECK(press(state, 449, 384) == Button::Exit);
    CHECK(press(state, 450, 384) == std::nullopt);
    CHECK(press(state, 400, 400) == Button::More);
    CHECK(state.sounds == Sounds{23, 23, 23, 23});
}

TEST_CASE("a thumb of the settings of 1.5C follows the pointer until the player lets it go") {
    auto state = made_state();
    // Four pixels right of the left edge of the thumb.
    press(state, 146 + 4, 300);
    CHECK(state.sounds.empty());
    OptionsPage::drag(state, 146 + 4, 800, 600);
    CHECK(state.changed == std::nullopt);
    state.release();
    CHECK(state.let_go == std::nullopt);
    press(state, 146 + 4, 300);
    OptionsPage::drag(state, 59 + 4 + 174.0F / 4, 800, 600);
    CHECK(state.values[Option::MouseXSensitivity] == 25);
    CHECK(state.changed == Option::MouseXSensitivity);
    OptionsPage::drag(state, 700, 800, 600);
    CHECK(state.values[Option::MouseXSensitivity] == 100);
    OptionsPage::drag(state, 0, 800, 600);
    CHECK(state.values[Option::MouseXSensitivity] == 0);
    CHECK(state.let_go == std::nullopt);
    state.release();
    CHECK(state.let_go == Option::MouseXSensitivity);
    OptionsPage::drag(state, 700, 800, 600);
    CHECK(state.values[Option::MouseXSensitivity] == 0);
}

TEST_CASE("an option of 1.5C that is not available is grey and answers nothing") {
    auto state = made_state();
    state.unavailable = {Option::Shadows, Option::ViewDistance};
    press(state, 542, 243);
    press(state, 642, 300);
    CHECK(state.values == made_state().values);
    CHECK(state.sounds.empty());
    CHECK(!state.dragged);
    const auto shared = made_options_screen();
    const auto sprites = sprites_of(state);
    CHECK(shows(sprites, shared.label_font, "L4027", 590 - 15, 228, ui::grey_text));
    CHECK(shows(sprites, shared.value_font, "V1", 590 - 5, 249, ui::grey_text));
    CHECK(shows(sprites, shared.value_font, "50", 647 - 5, 295, ui::grey_text));
}

TEST_CASE("the settings of 1.5C are in the middle of a wide screen") {
    auto state = made_state();
    CHECK(sprites_of(state, 1920, 1080)[1].target.x == doctest::Approx(240));
    made_page().press(state, 240 + 1.8F * 210, 1.8F * 160, 1920, 1080);
    CHECK(state.values[Option::MonsterDifficulty] == 2);
}
