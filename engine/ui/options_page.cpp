#include "engine/ui/options_page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace odl::ui {

namespace {

using State = OptionsPage::State;

// In pixels of the layout.
struct Choice {
    Option option;
    float left;
    float right;
    float y;
    float middle;
    float label_y;
    bool is_wide;
};
constexpr std::array<Choice, 9> all_choices{
    {{Option::MonsterDifficulty, 81.0F, 203.0F, 151.0F, 150.0F, 136.0F, true},
     {Option::RandomEncounters, 81.0F, 203.0F, 196.0F, 150.0F, 182.0F, true},
     {Option::TargetCone, 46.0F, 124.0F, 243.0F, 94.0F, 228.0F, false},
     {Option::Compass, 160.0F, 238.0F, 243.0F, 208.0F, 228.0F, false},
     {Option::MouseXInvert, 46.0F, 124.0F, 383.0F, 94.0F, 368.0F, false},
     {Option::MouseYInvert, 160.0F, 238.0F, 383.0F, 208.0F, 368.0F, false},
     {Option::MouseYLock, 81.0F, 203.0F, 429.0F, 150.0F, 414.0F, true},
     {Option::ScreenResolution, 577.0F, 699.0F, 151.0F, 647.0F, 136.0F, true},
     {Option::Shadows, 542.0F, 622.0F, 243.0F, 590.0F, 228.0F, false}}};
constexpr float arrow_side = 20.0F;
constexpr float value_drop = 6.0F;

struct Slider {
    Option option;
    float middle;
    float label_y;
    // Where the way of the thumb starts.
    float start;
    float thumb_y;
    bool is_wide;

    float way() const { return is_wide ? 174.0F : 82.0F; }
    float thumb_x(int value) const {
        return start + std::floor(static_cast<float>(value) * way() / 100.0F + 0.5F);
    }
};
constexpr std::array<Slider, 11> all_sliders{{{Option::MouseXSensitivity, 150.0F, 274.0F, 59.0F, 294.0F, true},
                                              {Option::MouseYSensitivity, 150.0F, 321.0F, 59.0F, 341.0F, true},
                                              {Option::CameraSmoothing, 150.0F, 460.0F, 59.0F, 481.0F, true},
                                              {Option::Gamma, 652.0F, 182.0F, 555.0F, 203.0F, true},
                                              {Option::ViewDistance, 652.0F, 274.0F, 555.0F, 294.0F, true},
                                              {Option::GrassDetail, 652.0F, 321.0F, 555.0F, 341.0F, true},
                                              {Option::MasterVolume, 652.0F, 368.0F, 555.0F, 389.0F, true},
                                              {Option::EffectsVolume, 582.0F, 414.0F, 537.0F, 435.0F, false},
                                              {Option::MusicVolume, 714.0F, 414.0F, 669.0F, 435.0F, false},
                                              {Option::SpeechVolume, 582.0F, 460.0F, 537.0F, 481.0F, false},
                                              {Option::AmbientVolume, 714.0F, 460.0F, 669.0F, 481.0F, false}}};
// From the start of the way of the thumb.
constexpr float rail_x = -15.0F;
constexpr float rail_y = -6.0F;

bool change(State& state, Option option, int value) {
    const bool is_other = std::exchange(state.values.at(option), value) != value;
    if (is_other) {
        state.changed = option;
    }
    return is_other;
}

// The gamma shows its factor.
std::string number_of(Option option, int value) {
    if (option != Option::Gamma) {
        return std::to_string(value);
    }
    const auto percent = static_cast<double>(value);
    std::array<char, 16> text{};
    std::snprintf(text.data(), text.size(), "%.2f", 0.5 + 0.015 * percent + 0.0002 * percent * percent);
    return text.data();
}

} // namespace

void OptionsPage::State::release() {
    if (dragged && dragged->has_changed) {
        let_go = dragged->option;
    }
    dragged.reset();
}

std::optional<OptionsScreen::Button> OptionsPage::press(State& state, float x, float y, float screen_width,
                                                        float screen_height) const {
    const CollectorsScreen screen(screen_width, screen_height);
    if (const auto button = OptionsScreen::pressed(screen, x, y)) {
        state.sounds.push_back(OptionsScreen::click_sound);
        return button;
    }
    const float across = screen.across(x);
    const float down = screen.down(y);
    for (const auto& choice : all_choices) {
        const bool is_left = contains({choice.left, choice.y, arrow_side, arrow_side}, across, down);
        const bool is_right = contains({choice.right, choice.y, arrow_side, arrow_side}, across, down);
        if ((is_left || is_right) && !state.unavailable.contains(choice.option)) {
            const int last = static_cast<int>(choices.at(choice.option).size()) - 1;
            change(state, choice.option,
                   std::max(std::min(state.values.at(choice.option) + (is_left ? -1 : 1), last), 0));
            state.sounds.push_back(OptionsScreen::click_sound);
        }
    }
    for (const auto& slider : all_sliders) {
        const float left = slider.thumb_x(state.values.at(slider.option));
        if (contains({left, slider.thumb_y, thumb.width, thumb.height}, across, down) &&
            !state.unavailable.contains(slider.option)) {
            state.dragged = State::Drag{slider.option, left - across, false};
        }
    }
    return std::nullopt;
}

void OptionsPage::drag(State& state, float x, float screen_width, float screen_height) {
    if (!state.dragged) {
        return;
    }
    auto& [option, grip, has_changed] = *state.dragged;
    const auto& slider = *std::ranges::find(all_sliders, option, &Slider::option);
    const float along = CollectorsScreen(screen_width, screen_height).across(x) + grip - slider.start;
    const auto value = static_cast<int>(std::floor(std::clamp(along / slider.way(), 0.0F, 1.0F) * 100.0F + 0.5F));
    has_changed = change(state, option, value) || has_changed;
}

void OptionsPage::add(std::vector<Sprite>& sprites, const State& state, const OptionsScreen& shared,
                      float screen_width, float screen_height) const {
    const CollectorsScreen screen(screen_width, screen_height);
    const auto canvas = CollectorsCanvas::on(sprites, screen);
    shared.add(sprites, screen, OptionsScreen::Settings);
    const auto colour_of = [&](Option option) { return state.unavailable.contains(option) ? grey_text : white_text; };
    for (const auto& [option, left, right, y, middle, label_y, is_wide] : all_choices) {
        canvas.write_centred(shared.label_font, labels.at(option), middle, label_y, colour_of(option));
        canvas.put(is_wide ? wide_box : narrow_box, left - 2.0F, y - 1.0F);
        const auto& value = choices.at(option).at(static_cast<std::size_t>(state.values.at(option)));
        canvas.write_centred(shared.value_font, value, middle, y + value_drop, colour_of(option));
    }
    for (const auto& slider : all_sliders) {
        const auto option = slider.option;
        const int value = state.values.at(option);
        canvas.write_centred(shared.label_font, labels.at(option), slider.middle, slider.label_y, colour_of(option));
        canvas.put(slider.is_wide ? wide_rail : narrow_rail, slider.start + rail_x, slider.thumb_y + rail_y);
        canvas.put(thumb, slider.thumb_x(value), slider.thumb_y);
        canvas.write_centred(shared.value_font, number_of(option, value),
                             slider.start + slider.way() / 2.0F + std::trunc(thumb.width / 2.0F),
                             slider.thumb_y + 1.0F, colour_of(option));
    }
}

} // namespace odl::ui
