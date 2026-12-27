#pragma once

#include "engine/simulation/party_movement.h"

#include <SDL3/SDL.h>

#include <array>
#include <initializer_list>

// What the keys and the mouse have the leader of the party and the camera do. The keys are the
// game's own, by where they are on a QWERTY keyboard: docs/systems/party-movement.md.
class Controls {
public:
    enum class Command { None, Use, Doors, Leave };

    // Gives what an event asks for at once, and keeps the rest for `take`.
    Command handle(const SDL_Event& event);

    struct Input {
        odl::simulation::Steering steering;
        // Of the camera round the leader, in units of angle.
        float swing = 0;
        bool holds_the_swing = false;
        // In steps of the wheel, above 0 to come nearer.
        float zoom = 0;
    };
    // What the last `seconds` are to bring.
    Input take(float seconds);

private:
    bool held(std::initializer_list<SDL_Scancode> keys) const;
    void turn(float by);

    std::array<bool, SDL_SCANCODE_COUNT> held_{};
    Input next_;
    // By the keys, in units of angle a second.
    float turn_rate_ = 0;
    float look_rate_ = 0;
};
