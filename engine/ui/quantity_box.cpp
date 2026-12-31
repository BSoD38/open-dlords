#include "engine/ui/quantity_box.h"

namespace odl::ui {

namespace {

constexpr float box_x = 10.0F;
constexpr float box_y = 174.0F;
constexpr float icon_x = 29.0F;
constexpr float label_x = 110.0F;
constexpr float label_y = 241.0F;
constexpr float numbers_end = 223.0F;
constexpr float value_y = 292.0F;
constexpr float slider_y = 261.0F;
constexpr float button_x = 242.0F;
constexpr float offer_y = 236.0F;
constexpr float drop_y = 269.0F;
constexpr float caption_x = 275.0F;
constexpr Rect cross{279.0F, 191.0F, 20.0F, 20.0F};

} // namespace

std::optional<QuantityBox::Spot> QuantityBox::under(const State& state, float x, float y, float screen_width,
                                                    float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const float across = x / layout.scale;
    const float down = y / layout.scale;
    if (contains(cross, across, down)) {
        return Spot::Cross;
    }
    if (const auto part = state.slider.at(slider, slider_y, across, down)) {
        return *part == AmountSlider::Part::Left    ? Spot::Left
               : *part == AmountSlider::Part::Right ? Spot::Right
                                                    : Spot::Skull;
    }
    if (contains({button_x, offer_y, button.width, button.height}, across, down)) {
        return Spot::Offer;
    }
    if (contains({button_x, drop_y, button.width, button.height}, across, down)) {
        return Spot::Drop;
    }
    if (contains({icon_x, icon_y, state.icon.width(), state.icon.height()}, across, down)) {
        return Spot::Icon;
    }
    return std::nullopt;
}

void QuantityBox::add(std::vector<Sprite>& sprites, const State& state, float x, float y, float screen_width,
                      float screen_height) const {
    const CollectorsCanvas canvas(sprites, CollectorsLayout(screen_width, screen_height));
    const auto offer = static_cast<std::size_t>(state.offer);
    const bool identified = state.offer != Offer::Identify;
    canvas.put(box, box_x, box_y);
    canvas.write_centred(value_font, state.name, 169.0F, 207.0F);
    state.icon.add(canvas, white, icon_x, icon_y);
    canvas.write(label_font, labels.at(offer), label_x, label_y);
    canvas.write_ending(number_font,
                        state.offer == Offer::Cancel ? std::to_string(state.slider.amount)
                                                     : std::to_string(state.percent) + '%',
                        numbers_end, label_y);
    canvas.write_centred(label_font, value_word, 129.0F, value_y);
    canvas.write_ending(value_font, identified ? '$' + std::to_string(state.price) : "???", numbers_end, value_y);
    state.slider.add(canvas, slider, slider_y);
    canvas.put(button, button_x, offer_y);
    canvas.write_centred(label_font, buttons.at(offer), caption_x, offer_y + 6.0F);
    canvas.put(button, button_x, drop_y);
    canvas.write_centred(label_font, drop_word, caption_x, drop_y + 6.0F);
    if (under(state, x, y, screen_width, screen_height) == Spot::Cross) {
        canvas.put(lit_cross, cross.x, cross.y);
    }
}

} // namespace odl::ui
