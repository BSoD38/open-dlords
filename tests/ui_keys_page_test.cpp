#include <doctest/doctest.h>

#include "engine/ui/keys_page.h"
#include "ui_options_screen.h"
#include "ui_sprites.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::KeyField;
using ui::KeysPage;
using Button = ui::OptionsScreen::Button;
using State = KeysPage::State;

namespace {

// Invented words.
KeysPage made_page() {
    return {.fields = {20, 137, 21},
            .box = {21, 196, 128},
            .command_font = font_of(22, 8),
            .request_font = font_of(23, 4),
            .request = {"STRIKE", "ELSE", "LEAVE"}};
}

State with_rows(std::size_t count) {
    State state;
    for (std::size_t i = 0; i < count; ++i) {
        const auto number = std::to_string(i);
        state.rows.push_back({"GO " + number, {"A" + number, "B" + number}});
    }
    return state;
}

std::vector<ui::Sprite> sprites_of(const State& state) {
    std::vector<ui::Sprite> sprites;
    made_page().add(sprites, state, made_options_screen(), 800, 600);
    return sprites;
}

std::optional<Button> press(State& state, float x, float y) { return KeysPage::press(state, x, y, 800, 600); }

} // namespace

TEST_CASE("the keys of 1.5C are in two columns of sixteen rows, and a row without a command has empty fields") {
    const auto shared = made_options_screen();
    auto state = with_rows(18);
    state.rows[1].keys[1].clear();
    const auto sprites = sprites_of(state);
    CHECK(shows(sprites, shared.title_font, "KEYS", 405 - 18, 531));
    CHECK(shows(sprites, shared.word_font, "TO SETTINGS", 403 - 38, 307));
    CHECK(with_texture(sprites, 11) == std::vector{whole(shared.buttons[1], 357, 302)});

    const auto fields = with_texture(sprites, 20);
    REQUIRE(fields.size() == 32);
    CHECK(fields[1] == whole(made_page().fields, 148, 182));
    CHECK(fields[16] == whole(made_page().fields, 646, 160));
    CHECK(fields[31] == whole(made_page().fields, 646, 490));
    CHECK(shows(sprites, shared.label_font, "GO 0", 145 - 24, 165));
    CHECK(shows(sprites, shared.value_font, "A0", 173, 167));
    CHECK(shows(sprites, shared.value_font, "B0", 221, 167));
    CHECK(shows(sprites, shared.value_font, "A1", 173, 189));
    CHECK(shows(sprites, shared.label_font, "GO 17", 644 - 30, 187));
    CHECK(shows(sprites, shared.value_font, "A17", 672, 189));
    CHECK(shows(sprites, shared.value_font, "B17", 720, 189));
    CHECK(with_texture(sprites, 21).empty());
}

TEST_CASE("a click on a field of the keys of 1.5C opens the box that asks for a key, and nothing else answers then") {
    auto state = with_rows(17);
    CHECK(press(state, 400, 310) == Button::OtherPage);
    CHECK(press(state, 400, 370) == Button::Exit);
    CHECK(press(state, 400, 400) == std::nullopt);
    CHECK(press(state, 149, 161) == std::nullopt);
    CHECK(press(state, 763, 183) == std::nullopt);
    CHECK(!state.waiting);
    press(state, 763, 161);
    CHECK(state.waiting == KeyField{16, 1});
    press(state, 150, 183);
    CHECK(press(state, 400, 310) == std::nullopt);
    CHECK(state.waiting == KeyField{16, 1});
    CHECK(state.sounds == std::vector<std::int32_t>{23, 23, 23});

    const auto page = made_page();
    const auto sprites = sprites_of(state);
    CHECK(with_texture(sprites, 21) == std::vector{whole(page.box, 299, 284)});
    CHECK(shows(sprites, page.command_font, "GO 16", 403 - 20, 305));
    CHECK(shows(sprites, page.request_font, "STRIKE", 403 - 12, 344));
    CHECK(shows(sprites, page.request_font, "ELSE", 403 - 8, 358));
    CHECK(shows(sprites, page.request_font, "LEAVE", 403 - 10, 372));

    state.waiting.reset();
    press(state, 169, 202);
    CHECK(state.waiting == KeyField{1, 0});
}

TEST_CASE("a note takes the place of the last line below the keys of 1.5C") {
    const auto shared = made_options_screen();
    auto state = with_rows(1);
    CHECK(shows(sprites_of(state), shared.label_font, "THERE", 405 - 15, 569));
    state.note = "GO 0 LOST A";
    const auto sprites = sprites_of(state);
    CHECK(shows(sprites, shared.label_font, "GO 0 LOST A", 405 - 33, 569));
    CHECK(shows(sprites, shared.label_font, "HERE", 405 - 12, 557));
    CHECK(!shows(sprites, shared.label_font, "THERE", 405 - 15, 569));
}

TEST_CASE("a row of the keys of 1.5C that is not available is grey and answers nothing") {
    const auto shared = made_options_screen();
    auto state = with_rows(3);
    state.rows[1].unavailable = true;
    press(state, 150, 183);
    CHECK(!state.waiting);
    CHECK(state.sounds.empty());
    const auto sprites = sprites_of(state);
    constexpr ui::Colour grey{0.5F, 0.5F, 0.5F, 1.0F};
    CHECK(shows(sprites, shared.label_font, "GO 1", 145 - 24, 187, grey));
    CHECK(shows(sprites, shared.value_font, "A1", 173, 189, grey));
    CHECK(shows(sprites, shared.label_font, "GO 2", 145 - 24, 209));
}
