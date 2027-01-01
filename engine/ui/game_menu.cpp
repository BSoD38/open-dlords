#include "engine/ui/game_menu.h"

#include "engine/ui/collectors_canvas.h"

#include <cmath>

namespace odl::ui {

namespace {

constexpr std::size_t slots_in_a_column = 5;
// The places across are from the middle of the screen.
constexpr float left_slots = -381.0F;
constexpr float right_slots = 117.0F;
constexpr float buttons_x = -43.0F;
constexpr float first_button_y = 302.0F;
constexpr float button_step = 30.0F;
constexpr float picture_side = 64.0F;
constexpr Colour black{0.0F, 0.0F, 0.0F, 1.0F};
constexpr Colour half_black{0.0F, 0.0F, 0.0F, 128.0F / 255.0F};
constexpr Colour outline{1.0F, 1.0F, 1.0F, 1.0F};

float middle_of(const CollectorsLayout& layout) { return std::trunc(layout.width / 2.0F); }

float button_y(std::size_t button) { return first_button_y + button_step * static_cast<float>(button); }

Rect slot_place(float middle, std::size_t slot) {
    return {middle + (slot < slots_in_a_column ? left_slots : right_slots),
            140.0F + 77.0F * static_cast<float>(slot % slots_in_a_column), 266.0F, 66.0F};
}

} // namespace

std::optional<GameMenu::Press> GameMenu::pressed(float x, float y, float screen_width, float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const float across = x / layout.scale;
    const float down = y / layout.scale;
    const float middle = middle_of(layout);
    for (std::size_t i = 0; i < button_count; ++i) {
        if (contains({middle + buttons_x, button_y(i), buttons[i].width, buttons[i].height}, across, down)) {
            return Press{static_cast<Press::On>(i)};
        }
    }
    for (std::size_t slot = 0; slot < slot_count; ++slot) {
        if (contains(slot_place(middle, slot), across, down)) {
            return Press{Press::On::Slot, slot};
        }
    }
    return std::nullopt;
}

void GameMenu::add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float middle = middle_of(layout);
    for (std::size_t i = 0; i < button_count; ++i) {
        const float x = middle + buttons_x;
        canvas.put(buttons[i], x, button_y(i));
        canvas.write_centred(word_font, words[i], x + std::trunc(buttons[i].width / 2.0F), button_y(i) + 5.0F);
    }
    for (std::size_t slot = 0; slot < slot_count; ++slot) {
        const auto place = slot_place(middle, slot);
        const Rect picture{place.x + 1.0F, place.y + 1.0F, picture_side, picture_side};
        canvas.fill(white, {place.x + 77.0F, place.y, 189.0F, place.height}, half_black);
        const auto& saved = state.slots[slot];
        if (saved) {
            canvas.write(text_font, saved->name, place.x + 83.0F, place.y + 8.0F);
            canvas.write(text_font, saved->date, place.x + 83.0F, place.y + 24.0F);
        }
        if (saved && saved->picture.width > 0.0F) {
            canvas.stretch(saved->picture, picture);
        } else {
            canvas.fill(white, picture, black);
        }
        if (slot == state.chosen) {
            canvas.fill(white, {place.x, place.y, place.width, 1.0F}, outline);
            canvas.fill(white, {place.x, place.y + place.height - 1.0F, place.width, 1.0F}, outline);
            canvas.fill(white, {place.x, place.y, 1.0F, place.height}, outline);
            canvas.fill(white, {place.x + place.width - 1.0F, place.y, 1.0F, place.height}, outline);
        }
    }
}

} // namespace odl::ui
