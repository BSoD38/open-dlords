#include "engine/ui/steam_options_page.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"
#include "engine/ui/steam_menu_art.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <utility>

namespace odl::ui {

namespace {

using enum Option;
using Frame = SteamOptionsFrame;
using Kind = SteamOptionsPage::Spot::Kind;
using Spot = SteamOptionsPage::Spot;
using State = SteamOptionsPage::State;

// The pieces in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect panel{0.0F, 0.0F, 1258.0F, 482.0F};
constexpr float panel_y = 108.0F;
constexpr Rect lit_left{104.0F, 763.0F, 26.0F, 19.0F};
constexpr Rect lit_right{184.0F, 763.0F, 26.0F, 19.0F};
constexpr Rect thumb{142.0F, 758.0F, 31.0F, 28.0F};
constexpr float thumb_way = 163.0F;
constexpr float thumb_drop = 4.0F;

struct Heading {
    float middle;
    float line;
};
constexpr std::array heading_places{Heading{155.0F, 162.0F}, Heading{640.0F, 127.0F}, Heading{1125.0F, 162.0F}};

struct Choice {
    Option option;
    float left;
    float right;
    float y;
    float middle;
};
constexpr std::array choice_places{Choice{MonsterDifficulty, 417.0F, 557.0F, 164.0F, 500.0F},
                                   Choice{RandomEncounters, 697.0F, 837.0F, 164.0F, 780.0F},
                                   Choice{PointAndClick, 447.0F, 527.0F, 234.0F, 500.0F},
                                   Choice{ShieldBlock, 587.0F, 667.0F, 234.0F, 640.0F},
                                   Choice{TargetCone, 727.0F, 807.0F, 234.0F, 780.0F},
                                   Choice{AutoSwap, 587.0F, 667.0F, 289.0F, 640.0F},
                                   Choice{MouseXInvert, 517.0F, 597.0F, 474.0F, 570.0F},
                                   Choice{MouseYInvert, 657.0F, 737.0F, 474.0F, 710.0F},
                                   Choice{ScreenResolution, 74.0F, 214.0F, 234.0F, 157.0F},
                                   Choice{Shadows, 34.0F, 114.0F, 514.0F, 87.0F},
                                   Choice{ToonShader, 174.0F, 254.0F, 514.0F, 227.0F}};

struct Slider {
    Option option;
    float start;
    float y;
    float label_middle;
};
constexpr std::array slider_places{
    Slider{MouseXSensitivity, 544.0F, 356.0F, 640.0F}, Slider{MouseYSensitivity, 544.0F, 411.0F, 640.0F},
    Slider{CameraSmoothing, 544.0F, 521.0F, 640.0F},   Slider{Gamma, 61.0F, 296.0F, 157.0F},
    Slider{ViewDistance, 61.0F, 366.0F, 157.0F},       Slider{GrassDetail, 61.0F, 436.0F, 157.0F},
    Slider{MasterVolume, 1028.0F, 226.0F, 1124.0F},    Slider{EffectsVolume, 1028.0F, 296.0F, 1124.0F},
    Slider{MusicVolume, 1028.0F, 366.0F, 1124.0F},     Slider{SpeechVolume, 1028.0F, 436.0F, 1124.0F},
    Slider{AmbientVolume, 1028.0F, 506.0F, 1124.0F}};

float start_of(Option option) { return std::ranges::find(slider_places, option, &Slider::option)->start; }

float thumb_x(float start, int value) {
    return start + std::floor(static_cast<float>(value) * thumb_way / 100.0F + 0.5F);
}

float across_at(float x, float screen_width, float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    return (x - layout.margin) / layout.across;
}

void set(State& state, Option option, int value) {
    if (std::exchange(state.values.at(option), value) != value) {
        state.changed = option;
    }
}

// A choice goes round, except for the resolution (steam `00441da0`, `00441de0`).
void step(State& state, Option option, int by) {
    state.sounds.push_back(Frame::click_sound);
    const int last = static_cast<int>(state.choices.at(option).size()) - 1;
    if (last < 0) {
        return;
    }
    const int next = state.values.at(option) + by;
    if (option == ScreenResolution) {
        set(state, option, std::clamp(next, 0, last));
    } else {
        set(state, option, next < 0 ? last : next > last ? 0 : next);
    }
}

std::string value_of(const State& state, Option choice) {
    const auto& words = state.choices.at(choice);
    const auto value = static_cast<std::size_t>(state.values.at(choice));
    if (value >= words.size()) {
        return {};
    }
    return choice == ScreenResolution ? words[value] : PlayerFrame::shown_name(words[value]);
}

std::string number_of(Option slider, int value) {
    if (slider != Gamma) {
        return std::to_string(value);
    }
    const double step = value;
    std::array<char, 16> text{};
    std::snprintf(text.data(), text.size(), "%.2f", step * 0.015 + step * step * 0.0002 + 0.5);
    return text.data();
}

} // namespace

std::span<const std::uint32_t> SteamOptionsPage::value_strings(Option choice) {
    static constexpr std::array<std::uint32_t, 4> difficulties{4002, 4003, 4004, 4068};
    static constexpr std::array<std::uint32_t, 3> encounters{4005, 4006, 4007};
    static constexpr std::array<std::uint32_t, 2> off_and_on{4008, 4009};
    switch (choice) {
    case MonsterDifficulty: return difficulties;
    case RandomEncounters: return encounters;
    case ScreenResolution: return {};
    default: return off_and_on;
    }
}

void SteamOptionsPage::State::press(const Spot& spot, float x, float screen_width, float screen_height) {
    switch (spot.kind) {
    case Kind::Left: step(*this, spot.option, -1); break;
    case Kind::Right: step(*this, spot.option, 1); break;
    case Kind::Thumb:
        dragged = Drag{spot.option, across_at(x, screen_width, screen_height) -
                                        thumb_x(start_of(spot.option), values.at(spot.option))};
        break;
    case Kind::Button: break;
    }
}

void SteamOptionsPage::State::drag(float x, float screen_width, float screen_height) {
    if (dragged) {
        const float way = across_at(x, screen_width, screen_height) - dragged->grip - start_of(dragged->option);
        set(*this, dragged->option,
            static_cast<int>(std::clamp(way, 0.0F, thumb_way) * 100.0F / thumb_way + 0.5F));
    }
}

void SteamOptionsPage::State::release() {
    if (dragged) {
        released = dragged->option;
        dragged.reset();
    }
}

std::optional<Spot> SteamOptionsPage::pressed(const State& state, float x, float y, float screen_width,
                                              float screen_height) {
    if (state.dragged) {
        return std::nullopt;
    }
    const float across = across_at(x, screen_width, screen_height);
    const float down = y / SteamLayout(screen_width, screen_height).down;
    const auto answers = [&](Option option, const Rect& place) {
        return contains(place, across, down) && !state.unavailable.contains(option);
    };
    for (const auto& choice : choice_places) {
        if (answers(choice.option, {choice.left, choice.y, lit_left.width, lit_left.height})) {
            return Spot{Kind::Left, choice.option};
        }
        if (answers(choice.option, {choice.right, choice.y, lit_right.width, lit_right.height})) {
            return Spot{Kind::Right, choice.option};
        }
    }
    for (const auto& slider : slider_places) {
        const float left = thumb_x(slider.start, state.values.at(slider.option));
        if (answers(slider.option, {left, slider.y, thumb.width, thumb.height})) {
            return Spot{Kind::Thumb, slider.option};
        }
    }
    const auto button = Frame::button_at(Frame::Page::Settings, across, down);
    return button ? std::optional(Spot{.kind = Kind::Button, .button = *button}) : std::nullopt;
}

void SteamOptionsPage::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
                           const SteamOptionsFrame& frame, float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    const auto& worded = PlayerFrame::shown_name;
    const auto colour_of = [&](Option option) {
        return state.unavailable.contains(option) ? steam_grey : Colour{1.0F, 1.0F, 1.0F, 1.0F};
    };
    frame.add(sprites, Frame::Page::Settings, screen_width, screen_height);
    canvas.put(texture.number, panel, 0.0F, panel_y);
    for (std::size_t i = 0; i < headings.size(); ++i) {
        canvas.write_centred(frame.heading_font, worded(headings[i]), heading_places[i].middle,
                             heading_places[i].line);
    }
    for (const auto& choice : choice_places) {
        const auto colour = colour_of(choice.option);
        canvas.write_centred(frame.label_font, worded(labels.at(choice.option)), choice.middle, choice.y - 12.0F,
                             colour);
        canvas.write_centred(frame.value_font, value_of(state, choice.option), choice.middle - 2.0F,
                             choice.y + 12.0F, colour);
        if (lit == Spot{Kind::Left, choice.option}) {
            canvas.put(texture.number, lit_left, choice.left, choice.y);
        } else if (lit == Spot{Kind::Right, choice.option}) {
            canvas.put(texture.number, lit_right, choice.right, choice.y);
        }
    }
    for (const auto& slider : slider_places) {
        const auto colour = colour_of(slider.option);
        const int value = state.values.at(slider.option);
        const float left = thumb_x(slider.start, value);
        canvas.write_centred(frame.label_font, worded(labels.at(slider.option)), slider.label_middle,
                             slider.y - 5.0F, colour);
        canvas.put(texture.number, thumb, left, slider.y + thumb_drop, colour);
        canvas.write_centred(frame.value_font, number_of(slider.option, value), left + 13.0F, slider.y + 21.0F,
                             colour);
    }
    frame.add_buttons(sprites, Frame::Page::Settings,
                      lit && lit->kind == Kind::Button ? std::optional(lit->button) : std::nullopt, screen_width,
                      screen_height);
}

} // namespace odl::ui
