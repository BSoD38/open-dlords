#include "engine/ui/options_screen.h"

#include "engine/ui/menu_screen.h"

namespace odl::ui {

namespace {

constexpr std::size_t art_of_more = 1;

std::size_t button_count(OptionsScreen::Page page) { return page == OptionsScreen::Settings ? 4 : 3; }

} // namespace

std::optional<OptionsScreen::Button> OptionsScreen::pressed(const CollectorsScreen& screen, Page page, float x,
                                                            float y) {
    for (std::size_t button = 0; button < button_count(page); ++button) {
        if (contains(menu_button_place(button), screen.across(x), screen.down(y))) {
            return static_cast<Button>(button);
        }
    }
    return std::nullopt;
}

void OptionsScreen::add(std::vector<Sprite>& sprites, const CollectorsScreen& screen, Page page,
                        std::string_view note) const {
    add_backdrop(sprites, screen, white, backdrop);
    const auto canvas = CollectorsCanvas::on(sprites, screen);
    auto shown = lines[page];
    if (!note.empty()) {
        shown.back() = note;
    }
    add_menu_lines(canvas, title_font, label_font, shown);
    for (std::size_t button = 0; button < button_count(page); ++button) {
        const bool is_more = static_cast<Button>(button) == Button::More;
        const std::size_t art = button == 0 ? page : is_more ? art_of_more : button + 1;
        add_menu_button(canvas, menu_button_place(button), buttons[art], word_font, is_more ? more_word : words[art]);
    }
}

} // namespace odl::ui
