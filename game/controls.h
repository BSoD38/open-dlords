#pragma once

#include "engine/data/settings.h"
#include "engine/simulation/party_movement.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>

// What the keys and the mouse have the leader of the party and the camera do. The keys are those of
// the settings, by where they are on the keyboard: docs/systems/party-movement.md.
class Controls {
public:
    enum class Command { None, Use, Doors, Save, Load, Leave };

    // Refuses a key that SDL has no such name for.
    explicit Controls(const odl::data::Settings& settings);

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
    // No key is held any more, as far as it knows: something else has the keys.
    void let_go() {
        held_ = {};
        holds_the_block_button_ = false;
    }

private:
    enum class Action : std::uint8_t {
        None,
        Forward,
        Back,
        Left,
        Right,
        TurnLeft,
        TurnRight,
        LookUp,
        LookDown,
        Jump,
        Attack,
        Block,
        Use,
        Camera,
        CameraNearer,
        CameraFarther,
        Menu,
        QuickSave,
        QuickLoad,
    };

    bool held(Action action) const;
    void turn(float by);

    std::array<Action, SDL_SCANCODE_COUNT> action_of_{};
    std::array<bool, SDL_SCANCODE_COUNT> held_{};
    bool holds_the_block_button_ = false;
    Input next_;
    bool runs_diagonally_ = false;
    // By the keys, in units of angle a second.
    float turn_rate_ = 0;
    float look_rate_ = 0;
};
