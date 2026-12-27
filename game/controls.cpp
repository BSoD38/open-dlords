#include "controls.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

// In units of angle, 1024 to a full turn.
constexpr float turn_of_a_count = 1.2F;
constexpr float look_of_a_count = 0.6F;
constexpr float turn_by_keys = 192.0F;
constexpr float look_by_keys = 128.0F;
constexpr float ease_of_keys = 5.0F;

} // namespace

bool Controls::held(std::initializer_list<SDL_Scancode> keys) const {
    return std::ranges::any_of(keys, [this](SDL_Scancode key) { return held_[key]; });
}

void Controls::turn(float by) {
    (held({SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL}) ? next_.swing : next_.steering.turn) += by;
}

Controls::Command Controls::handle(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (event.key.scancode < SDL_SCANCODE_COUNT) {
            held_[event.key.scancode] = event.key.down;
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        turn(event.motion.xrel * turn_of_a_count);
        next_.steering.look += event.motion.yrel * look_of_a_count;
        return Command::None;
    case SDL_EVENT_MOUSE_WHEEL:
        next_.zoom += event.wheel.y;
        return Command::None;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        return event.button.button == SDL_BUTTON_LEFT ? Command::Use : Command::None;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        held_ = {};
        return Command::None;
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return Command::Leave;
    default:
        return Command::None;
    }
    if (!event.key.down || event.key.repeat) {
        return Command::None;
    }
    switch (event.key.scancode) {
    case SDL_SCANCODE_SPACE:
    case SDL_SCANCODE_KP_0:
        next_.steering.jumps = true;
        return Command::None;
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT:
        next_.steering.runs = !next_.steering.runs;
        return Command::None;
    case SDL_SCANCODE_RETURN:
        return Command::Use;
    case SDL_SCANCODE_F:
        return Command::Doors;
    case SDL_SCANCODE_ESCAPE:
        return Command::Leave;
    default:
        return Command::None;
    }
}

Controls::Input Controls::take(float seconds) {
    const auto rate = [&](float& now, float most, std::initializer_list<SDL_Scancode> more,
                          std::initializer_list<SDL_Scancode> less) {
        const float wanted = (held(more) ? most : 0.0F) - (held(less) ? most : 0.0F);
        now = wanted + (now - wanted) * std::exp(-ease_of_keys * seconds);
        return now * seconds;
    };
    turn(rate(turn_rate_, turn_by_keys, {SDL_SCANCODE_KP_6}, {SDL_SCANCODE_KP_4}));
    next_.steering.look += rate(look_rate_, look_by_keys, {SDL_SCANCODE_PAGEDOWN}, {SDL_SCANCODE_PAGEUP});
    next_.steering.forward = held({SDL_SCANCODE_W, SDL_SCANCODE_UP});
    next_.steering.back = held({SDL_SCANCODE_S, SDL_SCANCODE_DOWN});
    next_.steering.left = held({SDL_SCANCODE_A, SDL_SCANCODE_LEFT});
    next_.steering.right = held({SDL_SCANCODE_D, SDL_SCANCODE_RIGHT});
    next_.holds_the_swing = held({SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL});

    Input after;
    after.steering.runs = next_.steering.runs;
    return std::exchange(next_, after);
}
