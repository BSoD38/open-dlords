#include "engine/ui/options_screen.h"

namespace odl::ui {

namespace {

constexpr Rect first_button{357.0F, 302.0F, 93.0F, 23.0F};
constexpr float button_step = 30.0F;
constexpr std::size_t art_of_more = 1;
constexpr float word_drop = 5.0F;
constexpr float middle = 405.0F;
constexpr std::array<float, OptionsScreen::line_count> line_tops{531.0F, 557.0F, 569.0F};

std::size_t button_count(OptionsScreen::Page page) { return page == OptionsScreen::Settings ? 4 : 3; }

Rect place_of_button(std::size_t button) {
    auto place = first_button;
    place.y += button_step * static_cast<float>(button);
    return place;
}

} // namespace

std::optional<OptionsScreen::Button> OptionsScreen::pressed(const CollectorsScreen& screen, Page page, float x,
                                                            float y) {
    for (std::size_t button = 0; button < button_count(page); ++button) {
        if (contains(place_of_button(button), screen.across(x), screen.down(y))) {
            return static_cast<Button>(button);
        }
    }
    return std::nullopt;
}

void OptionsScreen::add(std::vector<Sprite>& sprites, const CollectorsScreen& screen, Page page) const {
    add_backdrop(sprites, screen, white, backdrop);
    const auto canvas = CollectorsCanvas::on(sprites, screen);
    for (std::size_t line = 0; line < line_count; ++line) {
        canvas.write_centred(line == 0 ? title_font : label_font, lines[page][line], middle, line_tops[line]);
    }
    for (std::size_t button = 0; button < button_count(page); ++button) {
        const bool is_more = static_cast<Button>(button) == Button::More;
        const std::size_t art = button == 0 ? page : is_more ? art_of_more : button + 1;
        const auto place = place_of_button(button);
        canvas.put(buttons[art], place.x, place.y);
        canvas.write_centred(word_font, is_more ? more_word : words[art], place.x + std::trunc(place.width / 2.0F),
                             place.y + word_drop, button == 0 && !has_other_page ? grey_text : white_text);
    }
}

} // namespace odl::ui
