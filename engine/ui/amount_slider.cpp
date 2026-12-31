#include "engine/ui/amount_slider.h"

#include <algorithm>

namespace odl::ui {

namespace {

constexpr int track = 90;
constexpr float left_x = 103.0F;
constexpr float skull_x = 118.0F;
constexpr float right_x = 220.0F;
constexpr float skull_drop = 6.0F;

} // namespace

void AmountSlider::step(Part arrow, int most) {
    constexpr float lit_seconds = 0.2F;
    (arrow == Part::Left ? left_lit : right_lit) = lit_seconds;
    most = std::max(most, 1);
    amount = std::clamp(amount + (arrow == Part::Left ? -1 : 1), 1, most);
    skull = amount == 1 ? 0 : amount == most ? track : (amount - 1) * track / most + track / 2 / most;
}

void AmountSlider::drag(float x, int most) {
    most = std::max(most, 1);
    skull = static_cast<int>(std::clamp(x - skull_x, 0.0F, static_cast<float>(track)));
    amount = std::min(skull * most / track + 1, most);
}

void AmountSlider::advance(float seconds) {
    left_lit = std::max(left_lit - seconds, 0.0F);
    right_lit = std::max(right_lit - seconds, 0.0F);
}

void AmountSlider::add(const CollectorsCanvas& canvas, const Art& art, float y) const {
    if (left_lit > 0.0F) {
        canvas.put(art.left, left_x, y);
    }
    canvas.put(art.skull, skull_x + static_cast<float>(skull), y + skull_drop);
    if (right_lit > 0.0F) {
        canvas.put(art.right, right_x, y);
    }
}

// Each arrow answers from its outer end to the skull.
std::optional<AmountSlider::Part> AmountSlider::at(const Art& art, float y, float pointer_x, float pointer_y) const {
    const auto along = static_cast<float>(skull);
    const float right_end = right_x + art.right.width;
    const float after_the_skull = skull_x + along + 10.0F;
    if (contains({skull_x + along, y + skull_drop, art.skull.width, art.skull.height}, pointer_x, pointer_y)) {
        return Part::Skull;
    }
    if (contains({left_x, y, art.left.width + along, art.left.height}, pointer_x, pointer_y)) {
        return Part::Left;
    }
    if (contains({after_the_skull, y, right_end - after_the_skull, art.right.height}, pointer_x, pointer_y)) {
        return Part::Right;
    }
    return std::nullopt;
}

} // namespace odl::ui
