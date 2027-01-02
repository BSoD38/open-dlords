#include "controls.h"

#include "engine/data/character.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {

// The game spreads each mouse count over seven frames, or three in Steam, each applying half as much as the one before.
// This is the total (1.5C `0049d6a0`, Steam `004b5b00`).
constexpr float share_of_a_count = 0.8F * (2.0F - 1.0F / 64.0F) / 7.0F;
constexpr float share_of_a_count_in_steam = (2.0F - 1.0F / 4.0F) / 3.0F;
constexpr float turn_by_keys = 192.0F;
constexpr float turn_by_keys_in_steam = 400.0F;
constexpr float pitch_by_keys = 128.0F;
constexpr float ease_of_keys = 5.0F;

// In units of angle, 1024 to a full turn (1.5C `00434ad0`, Steam `004402c0`).
float turn_of_a_count(std::uint32_t sensitivity, bool is_inverted, bool steam_version) {
    const auto set = static_cast<float>(sensitivity);
    const float turn = steam_version ? std::clamp(set / 50.0F, 0.1F, 2.0F) * share_of_a_count_in_steam
                                     : std::clamp(set * 0.030003F, 0.1F, 3.0F) * share_of_a_count;
    return is_inverted ? -turn : turn;
}

} // namespace

Controls::Controls(const odl::data::Settings& settings, bool steam_version)
    : options_(settings.options), fixes_(settings.fixes), steam_version_(steam_version),
      keys_turn_as_in_steam_(steam_version) {
    set_keys(settings);
}

void Controls::set_keys(const odl::data::Settings& settings) {
    Keys keys;
    const auto bind = [&](std::string_view name, Action action, std::size_t quick_slot = 0) {
        const bool opens_a_window = action >= Action::QuestLog && action <= Action::ClassesAndSkills;
        const auto bound = settings.keys.find(name);
        if (bound == settings.keys.end()) {
            return;
        }
        for (const auto& key : bound->second) {
            const auto scancode = SDL_GetScancodeFromName(key.c_str());
            if (scancode == SDL_SCANCODE_UNKNOWN) {
                throw std::runtime_error("the settings give " + std::string(name) + " a key that there is not: " + key);
            }
            // A window wins the key from any other action but these.
            const auto other = keys.action_of[scancode];
            const bool opens_a_page = other >= Action::MousePage && other <= Action::MouseYLock && !steam_version_;
            if (opens_a_window && (other == Action::QuickSlot || opens_a_page)) {
                continue;
            }
            keys.action_of[scancode] = action;
            keys.quick_slot_of[scancode] = quick_slot;
        }
    };
    // The actions without a command in one of the originals come first, so that any other action wins a key that is
    // bound to both: an action that the settings file leaves out keeps its default key.
    if (!steam_version_) {
        bind("classes_and_skills", Action::ClassesAndSkills);
    }
    bind("mouse_page", Action::MousePage);
    bind("help", Action::Help);
    bind("mouse_y_lock", Action::MouseYLock);
    for (std::size_t slot = 0; slot < odl::data::Character::quick_slot_count; ++slot) {
        bind(odl::data::Settings::quick_slot_action(slot), Action::QuickSlot, slot);
    }
    constexpr std::array<std::pair<std::string_view, Action>, 26> actions{{
        {"cycle_target", Action::CycleTarget},
        {"ready_spell", Action::ReadySpell},
        {"quick_save", Action::QuickSave},
        {"quick_load", Action::QuickLoad},
        {"swap_weapon", Action::SwapWeapon},
        {"cast", Action::Cast},
        {"forward", Action::Forward},
        {"back", Action::Back},
        {"left", Action::Left},
        {"right", Action::Right},
        {"turn_left", Action::TurnLeft},
        {"turn_right", Action::TurnRight},
        {"look_up", Action::LookUp},
        {"look_down", Action::LookDown},
        {"jump", Action::Jump},
        {"attack", Action::Attack},
        {"block", Action::Block},
        {"use", Action::Use},
        {"camera", Action::Camera},
        {"camera_nearer", Action::CameraNearer},
        {"camera_farther", Action::CameraFarther},
        {"menu", Action::Menu},
        {"quest_log", Action::QuestLog},
        {"inventory", Action::Inventory},
        {"spellbook", Action::Spellbook},
        {"character", Action::Character},
    }};
    for (const auto& [name, action] : actions) {
        bind(name, action);
    }
    if (steam_version_) {
        bind("classes_and_skills", Action::ClassesAndSkills);
    }
    keys_ = keys;
    let_go();
}

Controls::Action Controls::action_of(const SDL_Event& event) const {
    const bool is_a_press =
        event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.scancode < SDL_SCANCODE_COUNT;
    return is_a_press ? keys_.action_of[event.key.scancode] : Action::None;
}

std::optional<std::size_t> Controls::quick_slot_of(const SDL_Event& event) const {
    return action_of(event) == Action::QuickSlot ? std::optional(keys_.quick_slot_of[event.key.scancode])
                                                 : std::nullopt;
}

bool Controls::held(Action action) const {
    for (std::size_t key = 0; key < held_.size(); ++key) {
        if (held_[key] && keys_.action_of[key] == action) {
            return true;
        }
    }
    return false;
}

void Controls::turn(float by) {
    (held(Action::Camera) ? next_.swing : next_.steering.turn) += by;
}

// 1.5C `004152f0`, `00415410`, `004154a0`.
void Controls::press(Action action, std::uint64_t at) {
    constexpr std::uint64_t double_press_ns = 300'000'000;
    const auto before = std::exchange(last_press_, Press{action, at});
    if (!before || before->action != action || at - before->at >= double_press_ns) {
        return;
    }
    using odl::simulation::Roll;
    switch (action) {
    case Action::Forward: next_.steering.rolls = Roll::Forward; break;
    case Action::Left: next_.steering.rolls = Roll::Left; break;
    case Action::Right: next_.steering.rolls = Roll::Right; break;
    default: break;
    }
}

Controls::Command Controls::handle(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (event.key.scancode >= SDL_SCANCODE_COUNT) {
            return Command::None;
        }
        held_[event.key.scancode] = event.key.down;
        break;
    case SDL_EVENT_MOUSE_MOTION:
        turn(event.motion.xrel *
             turn_of_a_count(options_.mouse_x_sensitivity, options_.mouse_x_inverted, steam_version_));
        // Steam has the lock in its file and never reads it (`007d18e4`).
        if (steam_version_ || !options_.mouse_y_locked || held(Action::Camera)) {
            next_.steering.pitch += event.motion.yrel * turn_of_a_count(options_.mouse_y_sensitivity,
                                                                        options_.mouse_y_inverted, steam_version_);
        }
        return Command::None;
    case SDL_EVENT_MOUSE_WHEEL:
        next_.zoom += event.wheel.y;
        return Command::None;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        const bool down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        if (event.button.button == SDL_BUTTON_RIGHT) {
            holds_the_block_button_ = down;
        }
        if (event.button.button == SDL_BUTTON_LEFT) {
            // Steam `004b5b00`: a press within 200 ms of another is a double click, and a third press starts anew.
            constexpr std::uint64_t double_click_ns = 200'000'000;
            holds_after_a_double_click_ =
                down && pressed_attack_at_ && event.button.timestamp - *pressed_attack_at_ < double_click_ns;
            if (down) {
                pressed_attack_at_ =
                    holds_after_a_double_click_ ? std::nullopt : std::optional(event.button.timestamp);
            }
        }
        next_.steering.strikes = next_.steering.strikes || (down && event.button.button == SDL_BUTTON_LEFT);
        return Command::None;
    }
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        let_go();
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
    const auto action = keys_.action_of[event.key.scancode];
    if (action == Action::None && event.key.scancode == SDL_SCANCODE_O) {
        return Command::Doors;
    }
    press(action, event.key.timestamp);
    switch (action) {
    case Action::Jump:
        next_.steering.jumps = true;
        return Command::None;
    case Action::Attack:
        next_.steering.strikes = true;
        return Command::None;
    case Action::Use:
        return Command::Use;
    case Action::SwapWeapon:
        return Command::SwapWeapon;
    case Action::Cast:
        return Command::Cast;
    case Action::ReadySpell:
        return Command::ReadySpell;
    case Action::CycleTarget:
        return Command::CycleTarget;
    case Action::CameraNearer:
        next_.zoom += 1.0F;
        return Command::None;
    case Action::CameraFarther:
        next_.zoom -= 1.0F;
        return Command::None;
    case Action::Menu:
        return Command::Menu;
    case Action::QuickSave:
        return Command::Save;
    case Action::QuickLoad:
        return Command::Load;
    default:
        return Command::None;
    }
}

Controls::Input Controls::take(float seconds) {
    const auto rate = [&](float& now, float max_rate, Action more, Action less) {
        const float wanted = (held(more) ? max_rate : 0.0F) - (held(less) ? max_rate : 0.0F);
        // The Steam release turns at the full rate at once (`004069b0`).
        now = keys_turn_as_in_steam_ ? wanted : wanted + (now - wanted) * std::exp(-ease_of_keys * seconds);
        return now * seconds;
    };
    turn(rate(turn_rate_, keys_turn_as_in_steam_ ? turn_by_keys_in_steam : turn_by_keys, Action::TurnRight,
              Action::TurnLeft));
    next_.steering.pitch += rate(pitch_rate_, pitch_by_keys, Action::LookDown, Action::LookUp);
    next_.steering.forward = held(Action::Forward);
    next_.steering.back = held(Action::Back);
    next_.steering.left = held(Action::Left);
    next_.steering.right = held(Action::Right);
    // No key makes a player walk: docs/systems/player-movement.md.
    next_.steering.runs = true;
    next_.steering.runs_diagonally = fixes_.run_diagonally;
    next_.steering.tilts_under_water = fixes_.tilt_under_water;
    next_.steering.blocks = holds_the_block_button_ || held(Action::Block);
    next_.steering.holds_strike = holds_after_a_double_click_;
    next_.holds_the_swing = held(Action::Camera);
    next_.handling = {.orbits = fixes_.orbit_camera, .stiff = fixes_.stiff_camera};
    // Steam works out a speed from the smoothing and never uses it (`00540370`).
    if (!steam_version_) {
        next_.handling.smoothing = options_.camera_smoothing;
    }
    next_.damage_stops_healing = fixes_.damage_stops_healing;
    next_.goblin_mage_footsteps = fixes_.goblin_mage_footsteps;
    next_.attacks_break_props = fixes_.attacks_break_props;
    return std::exchange(next_, {});
}
