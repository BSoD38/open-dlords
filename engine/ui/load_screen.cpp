#include "engine/ui/load_screen.h"

#include "engine/ui/collectors_canvas.h"
#include "engine/ui/menu_screen.h"

#include <algorithm>
#include <utility>

namespace odl::ui {

namespace {

constexpr float middle = CollectorsScreen::layout_width / 2.0F;

} // namespace

bool LoadScreen::State::turn(int pages) {
    const int wanted = std::clamp(static_cast<int>(page) + pages, 0, static_cast<int>(page_count) - 1);
    return std::exchange(page, static_cast<std::size_t>(wanted)) != page;
}

std::size_t LoadScreen::pages_of(std::size_t games) {
    return std::max<std::size_t>((games + SaveSlots::count - 1) / SaveSlots::count, 1);
}

std::optional<LoadScreen::Press> LoadScreen::pressed(float x, float y, float screen_width, float screen_height) {
    const CollectorsScreen screen(screen_width, screen_height);
    for (std::size_t button = 0; button < button_count; ++button) {
        if (contains(menu_button_place(button), screen.across(x), screen.down(y))) {
            return Press{static_cast<Press::On>(button)};
        }
    }
    const auto slot = SaveSlots::at(middle, screen.across(x), screen.down(y));
    return slot ? std::optional(Press{Press::On::Slot, *slot}) : std::nullopt;
}

void LoadScreen::add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const {
    const CollectorsScreen screen(screen_width, screen_height);
    add_backdrop(sprites, screen, white, backdrop);
    const auto canvas = CollectorsCanvas::on(sprites, screen);
    for (std::size_t button = 0; button < button_count; ++button) {
        add_menu_button(canvas, menu_button_place(button), buttons[button], word_font, words[button]);
    }
    std::vector<std::string> shown(lines.begin(), lines.end());
    if (state.page_count > 1) {
        shown.push_back(std::to_string(state.page + 1) + " / " + std::to_string(state.page_count));
    }
    add_menu_lines(canvas, title_font, label_font, shown);
    state.games.add(canvas, white, text_font, middle, false);
}

} // namespace odl::ui
