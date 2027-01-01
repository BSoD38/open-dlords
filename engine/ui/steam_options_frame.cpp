#include "engine/ui/steam_options_frame.h"

#include "engine/ui/steam_canvas.h"
#include "engine/ui/steam_menu_art.h"

namespace odl::ui {

namespace {

using Button = SteamOptionsFrame::Button;
using Page = SteamOptionsFrame::Page;

// In pixels of Steam's layout.
constexpr float title_middle = 635.0F;
constexpr float title_line = 78.0F;
constexpr float button_x = 556.0F;
constexpr float button_step = 50.0F;
constexpr float word_middle = 640.0F;
// From the upper edge of a button.
constexpr float word_drop = 24.0F;
constexpr std::array buttons{Button::OtherPage, Button::Defaults, Button::MainMenu, Button::More};

std::size_t button_count(Page page) { return page == Page::Settings ? 4 : 3; }

Rect place_of_button(Page page, std::size_t row) {
    const auto piece = steam_button_piece(row, false);
    const float top = page == Page::Settings ? 598.0F : 870.0F;
    return {button_x, top + button_step * static_cast<float>(row), piece.width, piece.height};
}

} // namespace

std::optional<Button> SteamOptionsFrame::button_at(Page page, float across, float down) {
    for (std::size_t row = 0; row < button_count(page); ++row) {
        if (contains(place_of_button(page, row), across, down)) {
            return buttons[row];
        }
    }
    return std::nullopt;
}

void SteamOptionsFrame::add(std::vector<Sprite>& sprites, Page page, float screen_width, float screen_height) const {
    add_steam_backdrop(sprites, backdrop, white, screen_width, screen_height);
    SteamCanvas(sprites, {screen_width, screen_height})
        .write_centred(title_font, titles[static_cast<std::size_t>(page)], title_middle, title_line);
}

void SteamOptionsFrame::add_buttons(std::vector<Sprite>& sprites, Page page, std::optional<Button> lit,
                                    float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    const std::array words{&titles[page == Page::Settings ? 1 : 0], &defaults_word, &main_menu_word, &more_word};
    for (std::size_t row = 0; row < button_count(page); ++row) {
        const bool is_lit = lit == buttons[row];
        const auto place = place_of_button(page, row);
        canvas.put(button_texture.number, steam_button_piece(row, is_lit), place.x, place.y);
        canvas.write_centred(is_lit ? lit_word_font : word_font, *words[row], word_middle, place.y + word_drop,
                             row == 0 && !has_other_page ? steam_grey : Colour{1.0F, 1.0F, 1.0F, 1.0F});
    }
}

} // namespace odl::ui
