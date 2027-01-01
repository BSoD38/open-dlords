#include "engine/ui/save_slots.h"

namespace odl::ui {

namespace {

constexpr std::size_t slots_in_a_column = 5;
// From the middle of the screen.
constexpr float left_slots = -381.0F;
constexpr float right_slots = 117.0F;
constexpr float picture_side = 64.0F;
constexpr float texts_x = 83.0F;
constexpr Colour black{0.0F, 0.0F, 0.0F, 1.0F};
constexpr Colour half_black{0.0F, 0.0F, 0.0F, 128.0F / 255.0F};
constexpr Colour outline{1.0F, 1.0F, 1.0F, 1.0F};

Rect place_of(float middle, std::size_t slot) {
    return {middle + (slot < slots_in_a_column ? left_slots : right_slots),
            140.0F + 77.0F * static_cast<float>(slot % slots_in_a_column), 266.0F, 66.0F};
}

} // namespace

std::optional<std::size_t> SaveSlots::at(float middle, float x, float y) {
    for (std::size_t slot = 0; slot < count; ++slot) {
        if (contains(place_of(middle, slot), x, y)) {
            return slot;
        }
    }
    return std::nullopt;
}

void SaveSlots::add(const CollectorsCanvas& canvas, const Texture& white, const Font& font, float middle,
                    bool has_shade) const {
    for (std::size_t slot = 0; slot < count; ++slot) {
        const auto place = place_of(middle, slot);
        const Rect picture{place.x + 1.0F, place.y + 1.0F, picture_side, picture_side};
        if (has_shade) {
            canvas.fill(white, {place.x + 77.0F, place.y, 189.0F, place.height}, half_black);
        }
        const auto& saved = slots[slot];
        if (saved) {
            canvas.write(font, saved->name, place.x + texts_x, place.y + 8.0F);
            canvas.write(font, saved->date, place.x + texts_x, place.y + 24.0F);
            canvas.write(font, saved->hero, place.x + texts_x, place.y + 40.0F);
        }
        if (saved && saved->picture.width > 0.0F) {
            canvas.stretch(saved->picture, picture);
        } else {
            canvas.fill(white, picture, black);
        }
        if (slot == chosen) {
            canvas.outline(white, place, 1.0F, outline);
        }
    }
}

} // namespace odl::ui
