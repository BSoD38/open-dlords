#include "engine/ui/mixture_panel.h"

#include <algorithm>

namespace odl::ui {

namespace {

constexpr float panel_x = 10.0F;
constexpr float panel_y = 174.0F;
constexpr float icons_x = 29.0F;
constexpr float icon_step = 71.0F;
constexpr std::size_t reagents_in_a_row = 4;
constexpr float quantity_y = 394.0F;
constexpr float slider_y = 422.0F;
constexpr float button_x = 242.0F;
constexpr float clear_y = 389.0F;
constexpr float mix_y = 422.0F;
constexpr float caption_x = 275.0F;

// Calls `use` with the index of each reagent, and with its place.
template <typename Use>
void each_reagent(const MixturePanel::State& state, Use use) {
    for (std::size_t i = 0; i < std::min(state.reagents.size(), MixturePanel::max_reagents); ++i) {
        const auto column = static_cast<float>(i % reagents_in_a_row);
        const auto& icon = state.reagents[i];
        use(i, Rect{icons_x + icon_step * column, MixturePanel::reagent_y(i), icon.width(), icon.height()});
    }
}

} // namespace

float MixturePanel::reagent_y(std::size_t index) {
    return 232.0F + icon_step * static_cast<float>(index / reagents_in_a_row);
}

std::optional<MixturePanel::Spot> MixturePanel::under(const State& state, float x, float y, float screen_width,
                                                      float screen_height) const {
    using Kind = Spot::Kind;
    const CollectorsLayout layout(screen_width, screen_height);
    const float across = x / layout.scale;
    const float down = y / layout.scale;
    std::optional<Spot> found;
    each_reagent(state, [&](std::size_t index, const Rect& place) {
        if (contains(place, across, down)) {
            found = Spot{Kind::Reagent, index};
        }
    });
    if (found) {
        return found;
    }
    if (state.result && contains({icons_x, result_y, state.result->width(), state.result->height()}, across, down)) {
        return Spot{Kind::Result};
    }
    if (const auto part = state.slider.at(slider, slider_y, across, down)) {
        return Spot{*part == AmountSlider::Part::Left    ? Kind::Left
                    : *part == AmountSlider::Part::Right ? Kind::Right
                                                         : Kind::Skull};
    }
    if (contains({button_x, clear_y, button.width, button.height}, across, down)) {
        return Spot{Kind::Clear};
    }
    if (state.result && contains({button_x, mix_y, button.width, button.height}, across, down)) {
        return Spot{Kind::Mix};
    }
    return std::nullopt;
}

void MixturePanel::add(std::vector<Sprite>& sprites, const State& state, float screen_width,
                       float screen_height) const {
    const CollectorsCanvas canvas(sprites, CollectorsLayout(screen_width, screen_height));
    canvas.put(panel, panel_x, panel_y);
    if (state.result) {
        state.result->add(canvas, white, icons_x, result_y);
    }
    canvas.write_centred(value_font, state.result ? state.result_name : title, 169.0F, 207.0F);
    canvas.write(label_font, quantity_word, 111.0F, quantity_y);
    canvas.write_ending(value_font, std::to_string(state.result ? state.slider.amount : 0), 223.0F, quantity_y);
    state.slider.add(canvas, slider, slider_y);
    canvas.put(button, button_x, clear_y);
    canvas.write_centred(label_font, clear_word, caption_x, clear_y + 6.0F);
    canvas.put(button, button_x, mix_y);
    canvas.write_centred(label_font, mix_word, caption_x, mix_y + 6.0F);
    each_reagent(state, [&](std::size_t index, const Rect& place) {
        state.reagents[index].add(canvas, white, place.x, place.y);
    });
}

} // namespace odl::ui
