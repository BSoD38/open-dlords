#pragma once

#include "engine/camera/follow.h"
#include "engine/data/settings.h"
#include "engine/simulation/player_movement.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

// Turns keyboard and mouse input into commands for the player and the camera. The settings give the keys, by their
// physical position on the keyboard: docs/systems/player-movement.md.
class Controls {
public:
    enum class Command { None, Use, Doors, SwapWeapon, Cast, ReadySpell, CycleTarget, Save, Load, Menu, Leave };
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
        SwapWeapon,
        Cast,
        ReadySpell,
        CycleTarget,
        Camera,
        CameraNearer,
        CameraFarther,
        QuestLog,
        Inventory,
        Spellbook,
        Character,
        ClassesAndSkills,
        MousePage,
        Help,
        MouseYLock,
        Menu,
        QuickSave,
        QuickLoad,
        QuickSlot,
    };

    // Throws for a key name that SDL does not know.
    // `steam_version` is the version that is played. The options do what they do there.
    explicit Controls(const odl::data::Settings& settings, bool steam_version = false);
    // Takes the keys of `settings` in place of those before, and releases all held keys. Throws like the constructor,
    // and then the keys stay as they are.
    void set_keys(const odl::data::Settings& settings);

    // Returns the command that an event triggers immediately, and accumulates the other input for `take`.
    Command handle(const SDL_Event& event);

    struct Input {
        odl::simulation::Steering steering;
        // Camera rotation around the player, 1024 to a full turn.
        float swing = 0;
        bool holds_the_swing = false;
        // In mouse wheel steps. Positive moves the camera closer.
        float zoom = 0;
        odl::camera::Handling handling;
        bool damage_stops_healing = false;
        bool goblin_mage_footsteps = false;
        bool attacks_break_props = false;
    };
    // The input for the last `seconds`.
    Input take(float seconds);
    // The action whose key the event presses. A repeat is no press.
    Action action_of(const SDL_Event& event) const;
    // The slot of `Character::quick_slots` whose key the event presses.
    std::optional<std::size_t> quick_slot_of(const SDL_Event& event) const;
    void set_options(const odl::formats::GameOptions& options) { options_ = options; }
    void set_fixes(const odl::data::Fixes& fixes) { fixes_ = fixes; }
    // Has the keys, but not the mouse, turn the player as in that version. At first it is the one that is played.
    void turn_as_in(bool steam_version) { keys_turn_as_in_steam_ = steam_version; }
    // Releases all held keys, because something else now receives the keyboard.
    void let_go() {
        held_ = {};
        holds_the_block_button_ = false;
        holds_after_a_double_click_ = false;
        last_press_.reset();
    }

private:
    bool held(Action action) const;
    // Has the player roll on the second of two quick presses of a movement key.
    void press(Action action, std::uint64_t at);
    void turn(float by);

    struct Keys {
        std::array<Action, SDL_SCANCODE_COUNT> action_of{};
        // For a key whose action is `QuickSlot`.
        std::array<std::size_t, SDL_SCANCODE_COUNT> quick_slot_of{};
    };
    Keys keys_;
    std::array<bool, SDL_SCANCODE_COUNT> held_{};
    bool holds_the_block_button_ = false;
    // The attack button of the mouse: whether it is held since the second press of a double click, and the SDL
    // timestamp of the press that a second press can follow, in nanoseconds.
    bool holds_after_a_double_click_ = false;
    std::optional<std::uint64_t> pressed_attack_at_;
    // The last key press that had an action, and its SDL timestamp in nanoseconds.
    struct Press {
        Action action = Action::None;
        std::uint64_t at = 0;
    };
    std::optional<Press> last_press_;
    Input next_;
    odl::formats::GameOptions options_;
    odl::data::Fixes fixes_;
    bool steam_version_ = false;
    bool keys_turn_as_in_steam_ = false;
    // Turn and pitch rates from the keys, in angle units per second.
    float turn_rate_ = 0;
    float pitch_rate_ = 0;
};
