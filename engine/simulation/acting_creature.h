#pragma once

#include "engine/data/segment_state.h"
#include "engine/formats/data_tables.h"
#include "engine/level/creatures.h"
#include "engine/rules/creature_moves.h"
#include "engine/rules/fight.h"
#include "engine/simulation/character_script.h"
#include "engine/simulation/push.h"
#include "engine/simulation/walking.h"
#include "engine/simulation/world_flags.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <utility>
#include <vector>

namespace odl::simulation {

// The level number that scripts use for the overworld.
inline constexpr std::int32_t the_open = -1;

// A party member as the creatures see it, in world units.
struct Member {
    formats::Vec3 feet;
    Body body;
    // See `CharacterScript::Member`.
    data::Character* character = nullptr;
    // Whether it is swinging, and the number of the creature ahead that it has as its foe.
    bool strikes = false;
    std::optional<std::uint32_t> foe{};
    // Whether a character talks with it. The game holds the creatures still then (1.5C `00497230`, Steam `004acd20`).
    bool talks = false;

    // The position at a creature's eye height, and the one halfway up the body.
    formats::Vec3 eyes() const { return {feet.x, feet.y + Walk::eye_height, feet.z}; }
    formats::Vec3 middle() const { return {feet.x, feet.y + body.height / 2.0F, feet.z}; }
};

// A member of the usual size who stands at `feet`.
// shortcut: members of one race are half as wide again; ask for the race once there is a party.
inline Member member_at(const formats::Vec3& feet) { return {feet, body_of(formats::MonsterRecord{})}; }

// The world around a creature during an update.
struct Surroundings {
    const Paths& paths;
    // The script number of the level that the creature is in, or `the_open`.
    std::int32_t level = the_open;
    WorldFlags& flags;
    std::minstd_rand& random;
    // shortcut: the party has one member, and creatures ignore each other; give each a list of targets to choose from
    // once there are more members or creatures fight each other.
    std::optional<Member> member;
    // Every creature of the scene, the creature itself among them.
    std::span<const Fellow> others{};
};

// How a creature attacks.
struct Striking {
    // What decides its moves. The creature itself fills in `row` and `distance`.
    rules::Attacker who;
    // The delay between an attack and the next one, in seconds. A move can make it longer.
    float wait = 0;
};
// How a creature shoots a bow or throws a weapon.
struct Shooting {
    rules::Shot shot;
    // It shoots at a target that is no nearer than `least` and no farther than `range`, in world units.
    float least = 0;
    float range = 0;
    // The delay between a shot and its next attack, in seconds.
    float wait = 0;
};
// A hit of a creature's attack that lands.
struct Landing {
    rules::StyleBonus bonus;
    // A hit of a sweep meets its target wherever that now stands. Any other hit only meets a target in reach.
    bool sweeps = false;
};
// A creature and its AI. It strolls along the waypoints of its level or follows its script, wakes, notices the party,
// chases it and attacks it. See docs/systems/creature-behaviour.md.
// shortcut: it attacks, shoots, throws, raises its shield and steps aside or back; add leaping, flying and casting,
// with the chances in its record.
class ActingCreature {
public:
    // `radius` is that of its bounding sphere, in world units.
    ActingCreature(const level::Creature& creature, const formats::MonsterRecord& kind, float radius,
                   std::optional<CharacterScript> script = std::nullopt);
    void set_radius(float radius) { walk_.radius = radius; }
    // Sets how it attacks its target from now on.
    void strike(const Striking& how) { strikes_ = how; }
    // Gives it a ranged weapon, which it takes in its hand for a target that it can shoot and cannot strike (1.5C
    // `00419360`, Steam `0041f6c0`).
    void shoot(const Shooting& how) { shoots_ = how; }
    // Sets `rules::Fights::depth_of_a_hit` of the game version.
    void hit_to(float depth) { depth_of_a_hit_ = depth; }
    // Sets its speed, in the unit of its record: see `rules::Fights::speed`.
    void go_at(float speed) { walk_.speed = speed; }
    // Lets it raise its shield now and then. `chance` is the value of its record, in percent.
    void hold_shield(int chance) { shield_chance_ = chance; }
    // Lets it step aside and back while it waits to attack. The chances are those of its record, in percent.
    void step(int aside, int back) {
        step_aside_chance_ = aside;
        step_back_chance_ = back;
    }

    // Saving and restoring. The state leaves out the object number and the hit points. An attack or walk in progress
    // is not saved.
    data::CreatureState state() const;
    void resume(const data::CreatureState& was);

    void update(float seconds, const Surroundings& around);
    // The party member speaks to it. False when it does not listen.
    bool speak();
    // Wakes it, if it is dormant. Called for an event.
    void wake();
    // Takes the party member as its target at once, as a creature made around the party does (1.5C `0048f0d0`).
    void notice() { behaviour_.has_target = true; }
    // Takes it out of the world, with no corpse.
    void leave() { left_ = true; }
    // Kills it. The corpse stays for a while, then disappears.
    void die();
    void lie_for(float seconds) { until_gone_ = seconds; }
    // Staggers it from damage: it does nothing else for `seconds`, and an attack in progress never lands.
    void flinch(float seconds, rules::Reeling::How how = rules::Reeling::How::Plainly);
    // Damage that does not stagger it makes it step back from its target, if it has room behind it.
    void give_ground() { gives_ground_ = true; }
    // It has avoided a blow and counters: it lowers its guard and need not wait to attack.
    void answer();
    // Knocks it back, dead or alive. `velocity` is the initial velocity.
    void push(const formats::Vec3& velocity) { push_.add(velocity); }
    // Sets its position, when a door pushes or carries it.
    void put(const formats::Vec3& feet);
    // Call when it has played an action to its end.
    void finish(std::size_t action);

    // Below the ground while it hides there.
    formats::Vec3 position() const { return {walk_.position.x, height_ - depth_, walk_.position.z}; }
    float heading() const { return walk_.heading; }
    const Body& body() const { return walk_.body; }
    // The height of its body and the radius in its record, even if it does not collide.
    float tall() const { return tall_; }
    float record_radius() const { return record_radius_; }
    const Behaviour& behaviour() const { return behaviour_; }
    // Whether it is invisible, because it hides in the ground or its script hides it.
    bool hidden() const { return hides_ || (script_ && script_->orders().unseen); }
    // Null for a creature without a script.
    CharacterScript* script() { return script_ ? &*script_ : nullptr; }
    const CharacterScript* script() const { return script_ ? &*script_ : nullptr; }
    bool dead() const { return until_gone_.has_value(); }
    // Whether it has left, its script has removed it, or its corpse has disappeared.
    bool gone() const {
        return left_ || (script_ && script_->orders().gone) || (until_gone_ && *until_gone_ <= 0.0F);
    }
    bool can_be_hurt() const { return !dead() && !gone() && !(script_ && script_->orders().cannot_be_hurt); }
    bool guards() const { return until_guard_falls_ > 0.0F; }
    // Whether it is in its fighting stance.
    bool fights() const { return behaviour_.has_target && behaviour_.provoked; }
    // Whether a fight goes on around it: its shield is up, it reels from a blow, or it waits out its own attack
    // (1.5C `00442380`).
    bool in_a_fight() const {
        return !dead() && !gone() &&
               (guards() || until_recovered_ > 0.0F || until_ready_ > 0.0F || until_free_ > 0.0F);
    }
    // The action that it starts in this update. Returned once.
    std::optional<std::size_t> take_action() { return std::exchange(action_, std::nullopt); }
    // The next hit of its attack that lands in this update. Each is returned once.
    std::optional<Landing> take_blow();
    // Whether its ranged weapon is in its hand, and whether the missile is: an arrow, or the weapon that it throws.
    bool holds_ranged() const { return ranged_in_hand_; }
    bool holds_missile() const { return loaded_; }
    // Whether the missile left its hand in this update. Returned once.
    bool take_shot() { return std::exchange(loosed_, false); }
    // Whether its attack would hit the member, with a reach longer by `more_reach` (1.5C `00417e90`).
    bool reaches(const Member& member, float more_reach = 0) const;
    // A score for a member's blow with this `reach`: the blow hits the creature with the lowest score. Nothing when
    // the blow cannot reach it.
    std::optional<float> away_from_a_blow(const Member& member, float heading, float reach,
                                          const Paths& paths) const;
    // A score for choosing the foe of a member that faces along `heading`: the lowest score wins (1.5C `00494910`).
    // Empty when the creature is farther than `reach`, is more than `arc` units of angle to either side, or has a
    // script and has not been provoked.
    std::optional<float> away_as_a_foe(const Member& member, float heading, float reach, float arc,
                                       const Paths& paths) const;
    // A member's blow hits it (1.5C `0041cdc0`): its script is told, and it turns hostile to the party, unless no
    // blow can hit it. False when the blow does no damage.
    bool be_struck();

private:
    void act(float seconds, const Surroundings& around);
    void be_thrown_back(float seconds, const Paths& paths);
    void look(float seconds, const Surroundings& around);
    bool notices() const;
    void follow_script(float seconds, const Surroundings& around, const std::optional<formats::Vec3>& sent_to);
    void come_to(float seconds, const Surroundings& around);
    // May raise its shield instead of doing what it would do next (1.5C `00429dc0`, Steam `00435ac0`).
    bool raises_shield(const Surroundings& around);
    void move(float seconds, const Surroundings& around, const std::optional<formats::Vec3>& sent_to);
    // The destination that its script sends it to, if that is in this level.
    std::optional<formats::Vec3> destination(const Surroundings& around) const;
    bool is_near_enough(const Member& member) const;
    // Whether a weapon of this reach gets to the member. `through`: how far into the two bodies it has to get.
    bool gets_to(const Member& member, float reach, float through) const;
    bool is_within(const Member& member, float reach) const;
    void attack(const Member& target, std::minstd_rand& random);
    void choose_weapon(const Member& target);
    // Whether nothing is between it and its target (1.5C `004299b0`, Steam `004263b0`).
    bool has_a_clear_shot(const Member& target, const Paths& paths) const;
    void shoot_at(const Member& target, const Paths& paths);
    void handle_the_missile(float seconds);
    // While it cannot attack, it may stop closing in on its target and step aside or back (1.5C `00429b80`).
    void think_of_a_step(const Surroundings& around);
    enum class Side : std::uint8_t { Back, Left, Right };
    void start_step(Side side, const Surroundings& around);
    void take_step(float seconds, const Surroundings& around);
    void choose_way(const Surroundings& around, const std::optional<formats::Vec3>& destination);
    void choose_pace();
    std::size_t gait() const;
    void start(std::size_t action);

    Walk walk_;
    Push push_;
    // Follows the height of the floor under it smoothly, as floors have steps.
    float height_ = 0;
    std::optional<CharacterScript> script_;
    Behaviour behaviour_;
    // The height of its body, even if it does not collide.
    float tall_ = 0;
    // The radius in its record, the reach of the weapon in its hand, and that of its melee weapon.
    float record_radius_ = 0;
    float reach_ = 0;
    float melee_reach_ = 0;
    float depth_of_a_hit_ = 1024.0F;
    bool can_run_ = false;
    bool stalks_from_afar_ = false;
    bool never_holds_back_ = false;
    bool hunts_ = false;
    bool hides_ = false;
    bool left_ = false;
    bool comes_out_by_itself_ = false;
    // How far below the ground it is.
    float depth_ = 0;
    // While it wakes, the seconds until it is awake.
    float until_awake_ = 0;
    // The seconds until a corpse disappears, and until it recovers from a stagger.
    std::optional<float> until_gone_;
    float until_recovered_ = 0;
    std::optional<Striking> strikes_;
    std::optional<Shooting> shoots_;
    bool ranged_in_hand_ = false;
    bool loaded_ = false;
    bool loosed_ = false;
    // The seconds until the missile appears in its hand, and until the missile leaves.
    std::optional<float> until_loaded_;
    std::optional<float> until_loosed_;
    // The seconds until its shield is lowered, and until it considers raising it again.
    int shield_chance_ = 0;
    float until_guard_falls_ = 0;
    float until_shield_ = 0;
    // The seconds until it may attack again, and those for which its attack keeps it where it stands.
    float until_ready_ = 0;
    float until_free_ = 0;
    // `rules::Move::row` of its last move, or 0 when no move can follow it, and the seconds until the next move of
    // the combo can start. That move starts only in the update in which the time runs out.
    std::uint8_t row_ = 0;
    float until_next_ = 0;
    // The hits of its attacks that have not landed, with the seconds until each lands, and those that landed in this
    // update.
    struct Coming {
        float after = 0;
        Landing hit;
    };
    std::vector<Coming> coming_;
    std::vector<Landing> landed_;
    // A step aside or back that is under way: its destination, its action, and its speed as a multiple of the
    // walking speed.
    struct Step {
        formats::Vec3 to;
        std::size_t action = 0;
        float pace = 1;
    };
    std::optional<Step> step_;
    int step_aside_chance_ = 0;
    int step_back_chance_ = 0;
    // The seconds until it considers a step again, and those for which it stands still after a step back.
    float until_step_ = 0;
    float stands_for_ = 0;
    // Whether it has stopped closing in on its target until it can attack again.
    bool holds_back_ = false;
    bool gives_ground_ = false;
    // What it knows about the party member: the distance between them, and from its last check whether it has line of
    // sight.
    float distance_ = std::numeric_limits<float>::infinity();
    bool in_sight_ = false;
    bool in_front_ = false;
    float until_look_ = 0;
    // The destination from its script at the last update, and whether it was chasing its target.
    std::optional<formats::Vec3> sent_to_;
    bool pursues_ = false;
    // The seconds until it chooses a destination again, until it stands still after a walk, and until it may run
    // again.
    float until_choice_ = 0;
    float until_standing_ = 0;
    float until_running_ = 0;
    // The current movement action, if it is moving, and the action that it started last.
    std::optional<std::size_t> gait_;
    std::size_t doing_ = 0;
    std::optional<std::size_t> action_;
};

} // namespace odl::simulation
