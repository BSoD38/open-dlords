#include "engine/ui/game_menu.h"

#include "engine/ui/collectors_canvas.h"
#include "engine/ui/menu_screen.h"

#include <cmath>

namespace odl::ui {

namespace {

float middle_of(const CollectorsLayout& layout) { return std::trunc(layout.width / 2.0F); }

} // namespace

std::optional<GameMenu::Press> GameMenu::pressed(float x, float y, float screen_width, float screen_height) {
    const CollectorsLayout layout(screen_width, screen_height);
    const float across = x / layout.scale;
    const float down = y / layout.scale;
    const float middle = middle_of(layout);
    for (std::size_t i = 0; i < button_count; ++i) {
        if (contains(menu_button_place(i, middle), across, down)) {
            return Press{static_cast<Press::On>(i)};
        }
    }
    const auto slot = SaveSlots::at(middle, across, down);
    return slot ? std::optional(Press{Press::On::Slot, *slot}) : std::nullopt;
}

void GameMenu::add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float middle = middle_of(layout);
    for (std::size_t i = 0; i < button_count; ++i) {
        add_menu_button(canvas, menu_button_place(i, middle), buttons[i], word_font, words[i]);
    }
    state.add(canvas, white, text_font, middle, true);
}

} // namespace odl::ui
