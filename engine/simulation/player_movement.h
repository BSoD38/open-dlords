#pragma once

#include "engine/formats/vec3.h"
#include "engine/simulation/collision.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/push.h"
#include "engine/simulation/walking.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace odl::simulation {

// What its skill gives the moves of a player character.
struct Agility {
    // Its level in Athletics.
    int athletics = 0;
    // It has the heraldry of The Acrobat.
    bool is_an_acrobat = false;
};

enum class Roll : std::uint8_t { Forward, Left, Right };

// The player's input for the character.
struct Steering {
    bool forward = false;
    bool back = false;
    bool left = false;
    bool right = false;
    bool runs = false;
    // Forward and sideways together go at 45 degrees, as in the Steam release.
    bool runs_diagonally = false;
    // Under water the body also follows the pitch while the player does not swim forward, as when it fights.
    bool tilts_under_water = false;
    // To be set once for each jump, for each roll, and for each swing at what is ahead.
    bool jumps = false;
    std::optional<Roll> rolls{};
    bool strikes = false;
    // True while the block button is held.
    bool blocks = false;
    // True while the attack button is held after a double click. The Steam release strikes on it (`0044be60`).
    bool holds_strike = false;
    // Where it charges to, whatever else is asked for. Steam release only (`00406ba0`).
    std::optional<formats::Vec3> charges_to{};
    // A multiplier of the speeds on the ground and of a jump.
    float pace = 1;
    Agility agility{};
    // The turn to the right and the change of pitch downwards, both in units of angle.
    float turn = 0;
    float pitch = 0;
};

// How a player character moves, in world units: walking, running, jumping, rolling, falling, swimming and climbing
// ledges. See docs/systems/player-movement.md.
class PlayerMovement {
public:
    enum class Motion : std::uint8_t {
        Stands,
        Walks,
        Runs,
        StepsBack,
        StepsLeft,
        StepsRight,
        Jumps,
        HopsLeft,
        HopsRight,
        Backflips,
        RollsForward,
        RollsLeft,
        RollsRight,
        Climbs,
        Falls,
        Swims,
    };

    // It moves as in the Collector's Edition until `move_as_in`.
    PlayerMovement(const formats::Vec3& feet, float heading, const Body& body);

    // Sets the numbers of a release, and the pitch that a player arrives with in it.
    void move_as_in(bool steam_version);
    bool is_steam_version() const;
    void update(float seconds, const Steering& steering, const Paths& paths);
    // Sets the position, when a door or an event moves it. A fall counts from there.
    void set_position(const formats::Vec3& feet);
    void face(float heading) { heading_ = heading; }
    // Nobody turns during a jump or on a ledge.
    bool can_turn() const { return !jump_ && !climb_; }
    // Nothing pushes or staggers a player that rolls or climbs.
    bool stands_firm() const { return rolls() || climb_; }
    // Knocks it back. `velocity` is the initial velocity.
    void push(const formats::Vec3& velocity) {
        if (!stands_firm()) {
            push_.add(velocity);
        }
    }
    // Ends a roll at once, and lets go of a ledge.
    void break_off();

    const formats::Vec3& feet() const { return feet_; }
    const Body& body() const { return body_; }
    // It faces along (sin heading, 0, cos heading), 1024 units being a full turn.
    float heading() const { return heading_; }
    // How far to the right of its heading the body is drawn, in the same units.
    float body_turn() const { return body_turn_; }
    // How far the body leans forward under water, in the same units. Below 0 it leans back.
    float tilt() const { return tilt_; }
    // The position to draw it at: after a step up, it rises more slowly than its feet.
    formats::Vec3 drawn_feet() const { return {feet_.x, feet_.y - behind_, feet_.z}; }
    // Above 0 it looks down.
    float pitch() const { return pitch_; }
    Motion motion() const { return motion_; }
    // Whether the steering has it go at 45 degrees off straight ahead, which it does in the Steam release and with
    // `Steering::runs_diagonally`.
    bool goes_diagonally(const Steering& steering) const;
    // While it climbs a ledge: where it will stand on it, and the seconds since its hands took hold.
    struct Climb {
        formats::Vec3 stands;
        float seconds = 0;
    };
    std::optional<Climb> climb() const {
        return climb_ && climb_->seconds ? std::optional(Climb{climb_->to, *climb_->seconds}) : std::nullopt;
    }
    bool swims() const { return swims_; }
    // Its feet are in water that is too shallow to swim in.
    bool wades() const { return in_water_ && !swims_; }
    bool in_the_air() const { return !swims_ && !grounded_; }
    // How far it fell before it landed in the last update. Empty when it did not land.
    std::optional<float> landed_after() const { return landed_after_; }

private:
    struct Numbers;
    static const Numbers numbers_of_collectors;
    static const Numbers numbers_of_steam;

    void step(float seconds, const Steering& steering, const Paths& paths);
    void ease_speeds(float seconds, const Steering& steering);
    float forward_speed(const Agility& agility) const;
    // How far the body turns to the side that the steering asks for.
    float body_turn_towards(const Steering& steering) const;
    void turn_the_body(float seconds, const Steering& steering);
    void tilt_the_body(float seconds, const Steering& steering);
    void walk(float seconds, const Paths& paths);
    void fly(float seconds, const Paths& paths);
    void swim(float seconds, float depth, const Paths& paths);
    void take_off(const Steering& steering, const Paths& paths);
    void start_roll(Roll way, const Agility& agility);
    // The speed that a jump or a roll takes over from the movement before it: none against its own direction.
    void keep_speed_towards(float forward, float sideways);
    bool rolls() const { return rolling_ && rolling_->left > 0.0F; }
    // Starts to climb the ledge ahead, if there is one that its hands reach. `step` is how far it goes in this step.
    void reach_for_a_ledge(float step, const Paths& paths);
    void climb_on(float seconds, const Paths& paths);
    void leave_the_ground();
    void land(const Floor& floor);
    // Moves along the ground and stays out of obstacles.
    formats::Vec3 across(const formats::Vec3& by, float max_step_height, const Paths& paths) const;
    formats::Vec3 velocity() const;
    // It goes no more than 34 degrees off straight ahead.
    bool goes_ahead() const { return forward_speed_ > 1.5F * std::abs(sideways_speed_); }
    // Nobody runs in water (1.5C `00490760`, Steam `004af370`).
    bool can_run(const Steering& steering) const { return steering.runs && !in_water_; }
    Motion motion_now(const Steering& steering) const;

    const Numbers* numbers_;
    formats::Vec3 feet_;
    Body body_;
    float heading_ = 0;
    float body_turn_ = 0;
    float tilt_ = 0;
    float pitch_ = 0;
    // In world units a second.
    float forward_speed_ = 0;
    float sideways_speed_ = 0;
    bool charges_ = false;
    Push push_;
    bool grounded_ = true;
    formats::Vec3 floor_normal_{0.0F, 1.0F, 0.0F};
    // How long it has been sliding down ground that is too steep to stand on.
    float sliding_ = 0;
    // The current jump, until it ends or the head hits something. The speeds are those that it eases towards while it
    // rises.
    struct Jump {
        float rise = 0;
        float drag = 0;
        float forward = 0;
        float sideways = 0;
        float ease_rising = 0;
        float ease_descending = 0;
        Motion motion = Motion::Jumps;
        // The height of its feet when it started, and how far the body stays turned.
        float from = 0;
        float body_turn = 0;
    };
    std::optional<Jump> jump_;
    // The current roll and the seconds left of it. It stays until `left` is `-seconds_after_a_roll`.
    struct Rolling {
        Motion motion = Motion::RollsForward;
        float forward = 0;
        float sideways = 0;
        float left = 0;
    };
    std::optional<Rolling> rolling_;
    // The ledge that it climbs. `seconds` is empty while its hands still rise towards the ledge.
    struct Climbing {
        formats::Vec3 from;
        formats::Vec3 to;
        std::optional<float> seconds{};
    };
    std::optional<Climbing> climb_;
    float in_the_air_for_ = 0;
    float highest_ = 0;
    // How far below its feet it is drawn.
    float behind_ = 0;
    bool in_water_ = false;
    bool swims_ = false;
    // It swims with its whole body under the surface.
    bool submerged_ = false;
    // The upward speed from a jump in water.
    float buoyed_up_ = 0;
    Motion motion_ = Motion::Stands;
    std::optional<float> landed_after_;
    formats::Vec3 last_footing_;
};

} // namespace odl::simulation
