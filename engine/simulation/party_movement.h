#pragma once

#include "engine/formats/vec3.h"
#include "engine/simulation/collision.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/push.h"
#include "engine/simulation/walking.h"

#include <cstdint>
#include <optional>

namespace odl::simulation {

// The player's input for a party member.
struct Steering {
    bool forward = false;
    bool back = false;
    bool left = false;
    bool right = false;
    bool runs = false;
    // Forward and sideways together go at 45 degrees, as in the Steam release.
    bool runs_diagonally = false;
    // Under water the body also follows the look while the member does not swim forward, as when it fights.
    bool tilts_under_water = false;
    // To be set once for each jump, and once for each swing at what is ahead.
    bool jumps = false;
    bool strikes = false;
    // True while the block button is held.
    bool blocks = false;
    // True while the attack button is held after a double click. The Steam release strikes on it (`0044be60`).
    bool holds_strike = false;
    // Where it charges to, whatever else is asked for. Steam release only (`00406ba0`).
    std::optional<formats::Vec3> charges_to{};
    // A multiplier of the speeds on the ground.
    float pace = 1;
    // The turn to the right and the downward look, both in units of angle.
    float turn = 0;
    float look = 0;
};

// How a party member moves, in world units: walking, running, jumping, falling and swimming. See
// docs/systems/party-movement.md.
// shortcut: assumes no skills, so no dodging and no sideways jump; check the skill once characters can be made.
class PartyMovement {
public:
    enum class Motion : std::uint8_t { Stands, Walks, Runs, StepsBack, StepsLeft, StepsRight, Jumps, Falls, Swims };

    static constexpr float highest_look = -192.0F;
    static constexpr float lowest_look = 224.0F;

    PartyMovement(const formats::Vec3& feet, float heading, const Body& body);

    void update(float seconds, const Steering& steering, const Paths& paths);
    // Sets the position, when a door or an event moves it.
    void put(const formats::Vec3& feet) { feet_ = feet; }
    void face(float heading) { heading_ = heading; }
    // Nobody turns during a jump.
    bool can_turn() const { return !jump_; }
    // Knocks it back. `velocity` is the initial velocity.
    void push(const formats::Vec3& velocity) { push_.add(velocity); }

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
    float look() const { return look_; }
    Motion motion() const { return motion_; }
    bool swims() const { return swims_; }
    // Its feet are in water that is too shallow to swim in.
    bool wades() const { return in_water_ && !swims_; }
    bool in_the_air() const { return !swims_ && !grounded_; }
    // How far it fell before it landed in the last update. Empty when it did not land.
    std::optional<float> landed_after() const { return landed_after_; }

private:
    void step(float seconds, const Steering& steering, const Paths& paths);
    void ease_speeds(float seconds, const Steering& steering);
    void turn_the_body(float seconds, const Steering& steering);
    void tilt_the_body(float seconds, const Steering& steering);
    void walk(float seconds, const Paths& paths);
    void fly(float seconds, const Paths& paths);
    void swim(float seconds, float depth, const Paths& paths);
    void take_off(const Steering& steering, const Paths& paths);
    void leave_the_ground();
    void land(const Floor& floor);
    // Moves along the ground and stays out of obstacles.
    formats::Vec3 across(const formats::Vec3& by, float highest_step, const Paths& paths) const;
    formats::Vec3 velocity() const;
    // How far the surface of `liquid` is above the feet. 0 when the feet are not in it.
    float depth_in(Liquid liquid, const Paths& paths) const;
    // Nobody runs in water (1.5C `00490760`, Steam `004af370`).
    bool can_run(const Steering& steering) const { return steering.runs && !in_water_; }
    Motion motion_now(const Steering& steering) const;

    formats::Vec3 feet_;
    Body body_;
    float heading_ = 0;
    float body_turn_ = 0;
    float tilt_ = 0;
    float look_ = 60.0F;
    // In world units a second.
    float forward_speed_ = 0;
    float sideways_speed_ = 0;
    bool charges_ = false;
    Push push_;
    bool grounded_ = true;
    formats::Vec3 floor_normal_{0.0F, 1.0F, 0.0F};
    // How long it has been sliding down ground that is too steep to stand on.
    float sliding_ = 0;
    // The current jump, until it ends or the head hits something.
    struct Jump {
        float rise = 0;
        float drag = 0;
        float speed = 0;
    };
    std::optional<Jump> jump_;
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
