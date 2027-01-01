#include "engine/ui/mouse_page.h"

#include "engine/formats/text.h"
#include "engine/ui/collectors_canvas.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace odl::ui {

namespace {

using Spot = MousePage::Spot;
using Kind = Spot::Kind;

// In pixels of the layout, from the corner of the page.
constexpr Rect shade{24.0F, 65.0F, 308.0F, 146.0F};
constexpr float title_y = 36.0F;
constexpr float sensitivity_x = 56.0F;
constexpr std::array<float, MousePage::axis_count> sensitivity_y{74.0F, 117.0F};
constexpr std::array<float, MousePage::axis_count> slider_y{87.0F, 130.0F};
constexpr float left_x = 41.0F;
constexpr float track_x = 56.0F;
constexpr float right_x = 301.0F;
constexpr float skull_drop = 6.0F;
constexpr float track = 233.0F;
constexpr float switch_x = 42.0F;
constexpr float lock_y = 165.0F;
constexpr float inversion_y = 182.0F;
constexpr float line_height = 12.0F;
constexpr Rect cross{314.0F, 20.0F, 26.0F, 22.0F};
constexpr float lit_cross_x = 316.0F;
constexpr float lit_cross_y = 21.0F;

struct Point {
    float x;
    float y;
};

Point corner_of(const Texture& page, const CollectorsLayout& layout) {
    return {std::trunc(layout.width / 2.0F) - std::trunc(page.width / 2.0F),
            CollectorsLayout::height / 2.0F - std::trunc(page.height / 2.0F)};
}

float skull_x(int sensitivity) {
    return track_x + std::clamp(std::trunc(static_cast<float>(sensitivity) * track / 100.0F), 0.0F, track);
}

} // namespace

void MousePage::State::press(const Spot& spot) {
    constexpr float lit_seconds = 0.2F;
    switch (spot.kind) {
    case Kind::Lock: y_locked = !y_locked; break;
    case Kind::Inversion: y_inverted = !y_inverted; break;
    case Kind::Left:
        sensitivity[spot.axis] = std::max(sensitivity[spot.axis] - 1, 0);
        left_lit[spot.axis] = lit_seconds;
        break;
    case Kind::Right:
        sensitivity[spot.axis] = std::min(sensitivity[spot.axis] + 1, 100);
        right_lit[spot.axis] = lit_seconds;
        break;
    case Kind::Skull: dragged = spot.axis; break;
    case Kind::Cross: break;
    }
}

void MousePage::State::advance(float seconds) {
    for (auto* lit : {&left_lit, &right_lit}) {
        for (auto& left : *lit) {
            left = std::max(left - seconds, 0.0F);
        }
    }
}

std::string MousePage::line_of(const Spot& spot, const State& state) const {
    const auto switched = [this](const std::string& text, bool is_on) {
        return formats::filled(text, {is_on ? on : off});
    };
    return spot.kind == Kind::Lock        ? switched(lock_text, state.y_locked)
           : spot.kind == Kind::Inversion ? switched(inversion_text, state.y_inverted)
                                          : formats::filled(sensitivity_texts[spot.axis],
                                                            {std::to_string(state.sensitivity[spot.axis])});
}

std::optional<Spot> MousePage::under(const State& state, float x, float y, float screen_width,
                                     float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const auto corner = corner_of(page, layout);
    const float across = x / layout.scale - corner.x;
    const float down = y / layout.scale - corner.y;
    for (const auto& [kind, top] : {std::pair{Kind::Lock, lock_y}, std::pair{Kind::Inversion, inversion_y}}) {
        const float width = width_of(text_font, line_of({kind}, state));
        if (contains({switch_x, top, width, line_height}, across, down)) {
            return Spot{kind};
        }
    }
    for (std::size_t axis = 0; axis < axis_count; ++axis) {
        const float top = slider_y[axis];
        if (contains({left_x, top, slider.left.width, slider.left.height}, across, down)) {
            return Spot{Kind::Left, axis};
        }
        if (contains({skull_x(state.sensitivity[axis]), top + skull_drop, slider.skull.width, slider.skull.height},
                     across, down)) {
            return Spot{Kind::Skull, axis};
        }
        if (contains({right_x, top, slider.right.width, slider.right.height}, across, down)) {
            return Spot{Kind::Right, axis};
        }
    }
    return contains(cross, across, down) ? std::optional(Spot{Kind::Cross}) : std::nullopt;
}

void MousePage::drag(State& state, float x, float screen_width, float screen_height) const {
    if (state.dragged) {
        const CollectorsLayout layout(screen_width, screen_height);
        const float along = x / layout.scale - corner_of(page, layout).x - track_x;
        state.sensitivity[*state.dragged] = static_cast<int>(std::clamp(along, 0.0F, track) * 100.0F / track);
    }
}

void MousePage::add(std::vector<Sprite>& sprites, const State& state, float x, float y, float screen_width,
                    float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const auto corner = corner_of(page, layout);
    const auto lit = state.dragged ? std::optional(Spot{Kind::Skull, *state.dragged})
                                   : under(state, x, y, screen_width, screen_height);
    const auto write = [&](const Spot& spot, bool is_lit, float left, float top) {
        canvas.write(is_lit ? lit_font : text_font, line_of(spot, state), corner.x + left, corner.y + top);
    };
    canvas.fill(white, {corner.x + shade.x, corner.y + shade.y, shade.width, shade.height},
                {0.0F, 0.0F, 0.0F, 128.0F / 255.0F});
    canvas.put(page, corner.x, corner.y);
    canvas.write_centred(text_font, title, corner.x + std::trunc(page.width / 2.0F), corner.y + title_y);
    for (std::size_t axis = 0; axis < axis_count; ++axis) {
        const bool is_lit = lit && (lit->kind == Kind::Left || lit->kind == Kind::Skull || lit->kind == Kind::Right) &&
                            lit->axis == axis;
        write({Kind::Skull, axis}, is_lit, sensitivity_x, sensitivity_y[axis]);
        const float top = corner.y + slider_y[axis];
        if (state.left_lit[axis] > 0.0F) {
            canvas.put(slider.left, corner.x + left_x, top);
        }
        canvas.put(slider.skull, corner.x + skull_x(state.sensitivity[axis]), top + skull_drop);
        if (state.right_lit[axis] > 0.0F) {
            canvas.put(slider.right, corner.x + right_x, top);
        }
    }
    write({Kind::Lock}, lit == Spot{Kind::Lock}, switch_x, lock_y);
    write({Kind::Inversion}, lit == Spot{Kind::Inversion}, switch_x, inversion_y);
    if (lit == Spot{Kind::Cross}) {
        canvas.put(lit_cross, corner.x + lit_cross_x, corner.y + lit_cross_y);
    }
}

} // namespace odl::ui
