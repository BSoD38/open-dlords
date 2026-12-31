#pragma once

#include "engine/data/segment_state.h"
#include "engine/formats/data_tables.h"
#include "engine/level/creatures.h"
#include "engine/rules/afflictions.h"
#include "engine/rules/creature_moves.h"
#include "engine/rules/fight.h"
#include "engine/simulation/casting.h"
#include "engine/simulation/character_script.h"
#include "engine/simulation/push.h"
#include "engine/simulation/walking.h"
#include "engine/simulation/world_flags.h"

#include <array>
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

// A party member as the creatures see it, or a creature that another one has as its target. In world units.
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
    // The number of the creature.
    std::uint32_t number = level::first_party_member;
    // The radius in its record. That of `body` is smaller, and 0 for one that nothing collides with.
    float record_radius = 512.0F;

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
    // Whom it has as its target or may take for it: the party member or another creature.
    // shortcut: the party has one member; choose among all of them once there are more.
    std::optional<Member> member;
    // Every creature of the scene, the creature itself among them.
    std::span<const Fellow> others{};
    // The party member, while `member` is another creature or nobody.
    std::optional<Member> leader{};

    const std::optional<Member>& party_member() const { return leader ? leader : member; }
};

// What afflictions change in who goes for whom (docs/systems/statuses.md).
struct Disposition {
    // It takes nobody for its target.
    bool charmed = false;
    // One time in two it goes for the foes of the party, whatever its side.
    bool insane = false;
    // One time in two the others take it for a foe, whatever its side.
    bool hated = false;

    bool operator==(const Disposition&) const = default;
};

// How a creature attacks.
struct Striking {
    // What decides its moves. The creature itself fills in `row` and `distance`.
    rules::Attacker who;
    // The delay between an attack and the next one, in seconds. A move can make it longer.
    float wait = 0;
    // The weapon of its second hand: its item id, stance and attack flags as in `rules::Attacker`, and its reach in
    // world units. It strikes with it one time in three, for a first blow, when it reaches with it (1.5C `0042cbb0`).
    struct Second {
        std::uint16_t weapon = 0;
        std::uint16_t stance = 0;
        bool claws = false;
        bool bites = false;
        float reach = 0;
    };
    std::optional<Second> second{};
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
    // A hit of a sweep meets the creature or member with the number `on` wherever that now stands. Any other hit only
    // meets somebody in reach.
    bool sweeps = false;
    std::uint32_t on = level::first_party_member;
    // `rules::Move::pushes_less`.
    bool pushes_less = false;
    // The hit is one of the weapon of its second hand.
    bool second_weapon = false;
};
// A creature and its AI. It strolls along the waypoints of its level or follows its script, wakes, notices the party,
// chases it and attacks it. See docs/systems/creature-behaviour.md.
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
    // Sets the version whose rules say how its afflictions bear on it.
    void suffer_by(const rules::AfflictionRules& rules) { affliction_rules_ = rules; }
    // Sets `rules::Fights::depth_of_a_hit` of the game version.
    void hit_to(float depth) { depth_of_a_hit_ = depth; }
    // Sets its speed, in the unit of its record: see `rules::Fights::speed`.
    void go_at(float speed) { speed_ = speed; }
    // Lets it raise its shield now and then. `chance` is the value of its record, in percent.
    void hold_shield(int chance) { shield_chance_ = chance; }
    // Lets it reach for the gold of its target now and then. `chance` is the value of its record, in percent.
    // `turns_back`: it goes for the party again once its flight is over, as in the Steam version.
    void steal(int chance, bool turns_back) {
        steal_chance_ = chance;
        turns_back_ = turns_back;
    }
    // Lets it leap at its target. `chance` is the value of its record, in percent.
    void leap(int chance, const rules::Leap& how) {
        leap_chance_ = chance;
        leap_ = how;
        walk_.leap_pace = how.pace;
    }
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
    // Called for an event.
    void set_can_be_hurt(bool can);
    // Takes the party member as its target at once, as a creature spawned around the party does (1.5C `0048f0d0`).
    void notice() { behaviour_.has_target = true; }
    // Holds it where it appears for `seconds`, as a creature that a spell has summoned.
    void arrive(float seconds);
    // Has it side with the party or no longer do so, as one that a member summoned or possesses. It drops its target.
    void side_with_party(bool ally);
    // Has it stay with the party member (`level::first_party_member`) or with a creature while it has no target, or
    // with nobody.
    void follow(std::optional<std::uint32_t> whom) { behaviour_.follows = whom; }
    // Has it go for another creature, or for the party member.
    void take_for_target(std::uint32_t whom);
    void drop_target();
    // Set by whoever counts the time of the afflictions. It is not saved.
    void be_disposed(const Disposition& disposition) { disposition_ = disposition; }
    const Disposition& disposition() const { return disposition_; }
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
    // Whether it does nothing now because a character talks with the member.
    bool stands_for_a_talk(const std::optional<Member>& party_member) const;
    // Whether it chooses in this update what to do to its target.
    bool is_ready_for(const Member& target) const;
    // Whether nothing keeps it from an attack or a cast. In a leap it can only strike.
    bool is_ready() const;
    // Begins a cast, which has been paid for.
    void cast(const rules::Cast& cast);
    Casting& casting() { return casting_; }
    const Casting& casting() const { return casting_; }
    // The kind of emitter on its right hand and on its left while the claw there is lit (`rules::ClawLight`).
    const std::array<std::optional<std::uint8_t>, 2>& claws_lit() const { return claws_lit_; }
    // Knocks it back, dead or alive. `velocity` is the initial velocity.
    void push(const formats::Vec3& velocity) { push_.add(velocity); }
    // Sets its position, when a door pushes or carries it.
    void put(const formats::Vec3& feet);
    void face(float heading) { walk_.heading = heading; }
    // Has it walk to a place, or stay where it is and mind nobody, or go about as a monster does. Called for events
    // about a creature with a script.
    void send_to(const data::ScriptState::Destination& where);
    void stand_by();
    void set_free();
    // Call when it has played an action to its end.
    void finish(std::size_t action);

    // Below the ground while it hides there.
    formats::Vec3 position() const { return {walk_.position.x, height_ - depth_, walk_.position.z}; }
    bool leaps() const { return walk_.leaps; }
    bool falls() const { return in_the_air_for_ && !leaps(); }
    // Whether its wings, or what else it is held up by, keep it in the air. One that is held or dead falls.
    bool flies() const { return flies_ && !dead() && rules::can_walk(afflictions); }
    // Whether it flies and is of a kind that also walks, which has animations of its own for the air.
    bool hovers() const { return lands_and_flies_ && flies(); }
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
    bool bystander() const { return bystander_; }
    // Whether it has left, its script has removed it, or its corpse has disappeared.
    bool gone() const {
        return left_ || (script_ && script_->orders().gone) || (until_gone_ && *until_gone_ <= 0.0F);
    }
    bool can_be_hurt() const {
        return !dead() && !gone() && !(script_ ? script_->orders().cannot_be_hurt : cannot_be_hurt_);
    }
    bool guards() const { return until_guard_falls_ > 0.0F; }
    // The number of the creature or member that it has as its target.
    std::optional<std::uint32_t> target() const {
        return behaviour_.has_target ? std::optional(level::first_party_member) : behaviour_.target;
    }
    // Whether it takes a target by itself now.
    bool looks_for_a_target() const {
        return behaviour_.mode == Behaviour::goes_about && behaviour_.provoked && !behaviour_.ignores && !dead() &&
               !gone() && !runs_off_for_;
    }
    // Whether its next look round comes within `seconds`.
    bool looks_within(float seconds) const { return until_look_ <= seconds; }
    // The distance between the middles of the two bodies.
    float away_from(const Member& somebody) const;
    // How far away somebody is whom it would notice now. Empty when it would not, or when they are no nearer than
    // `within`.
    std::optional<float> notices(const Member& somebody, float within, const Paths& paths) const;
    // Whether a hit of its attack is still to land.
    bool strikes() const { return !coming_.empty(); }
    // Whether it is in its fighting stance.
    bool fights() const { return target() && behaviour_.provoked; }
    // Whether a fight goes on around it: its shield is up, it reels from a blow, or it waits out its own attack
    // (1.5C `00442380`).
    bool in_a_fight() const {
        return !dead() && !gone() &&
               (guards() || until_recovered_ > 0.0F || until_ready_ > 0.0F || until_free_ > 0.0F);
    }
    // The action that it starts in this update. Returned once. Its animation plays at `action_rate`.
    std::optional<std::size_t> take_action() { return std::exchange(action_, std::nullopt); }
    float action_rate() const { return action_rate_; }
    // The next hit of its attack that lands in this update. Each is returned once.
    std::optional<Landing> take_blow();
    // Whether its hand gets to the gold of its target in this update. Returned once.
    bool take_theft() { return std::exchange(robs_, false); }
    // Whether it is near enough to the member to rob it (1.5C `00417e90`).
    bool reaches_to_rob(const Member& member) const;
    // Runs off with what it stole, for a minute: it has no target, strolls at a run, and one without a script is gone
    // once the party is far away (1.5C `0042ad90`).
    // shortcut: it is gone at once, where the game fades it; fade it with the dead that fade.
    void run_off(const Paths& paths);
    // Whether its ranged weapon is in its hand, and whether the missile is: an arrow, or the weapon that it throws.
    bool holds_ranged() const { return ranged_in_hand_; }
    bool holds_missile() const { return loaded_; }
    // Whether the missile left its hand in this update. Returned once.
    bool take_shot() { return std::exchange(loosed_, false); }
    // Whether its attack would hit its target, with a reach longer by `more_reach` (1.5C `00417e90`).
    bool reaches(const Member& target, float more_reach = 0) const;
    // A score for its blow: the blow hits whoever has the lowest score. Nothing when it does not reach them. `second`:
    // with the weapon of its second hand.
    std::optional<float> away_from_its_blow(const Member& struck, float more_reach, bool second,
                                            const Paths& paths) const;
    // A score for a member's blow with this `reach`: the blow hits the creature with the lowest score. Nothing when
    // the blow cannot reach it.
    std::optional<float> away_from_a_blow(const Member& member, float heading, float reach,
                                          const Paths& paths) const;
    // A score for choosing the foe of a member that faces along `heading`: the lowest score wins (1.5C `00494910`).
    // Empty when the creature is farther than `reach`, is more than `arc` units of angle to either side, sides with
    // the party, or has a script and has not been provoked.
    std::optional<float> away_as_a_foe(const Member& member, float heading, float reach, float arc,
                                       const Paths& paths) const;
    // A blow of the creature or member with this number hits it. That of a member tells its script and turns it
    // hostile to the party, unless no blow can hit it (1.5C `0041cdc0`). False when the blow does no damage.
    bool be_struck(std::uint32_t by = level::first_party_member);

    // What it suffers from. Whoever counts their time changes them.
    data::Afflictions afflictions;

private:
    void stand_held();
    void act(float seconds, const Surroundings& around);
    void be_thrown_back(float seconds, const Paths& paths);
    // What it knows about somebody: how far away they are, whether it had a clear line to them at its last look, and
    // whether they are in front of it.
    struct Seen {
        float distance = std::numeric_limits<float>::infinity();
        bool in_sight = false;
        bool in_front = false;
    };
    void look(float seconds, const Surroundings& around);
    Seen look_at(const Member& somebody, const Paths& paths, std::optional<bool> known_in_sight) const;
    static bool notices(const Seen& seen);
    bool notices() const { return notices({distance_, in_sight_, in_front_}); }
    void follow_script(float seconds, const Surroundings& around, const std::optional<formats::Vec3>& sent_to);
    void come_to(float seconds, const Surroundings& around);
    // May raise its shield instead of doing what it would do next (1.5C `00429dc0`, Steam `00435ac0`).
    bool raises_shield(const Surroundings& around);
    // May reach for the gold of its target, before anything else that it would do (1.5C `00429dc0`, `0042ac30`).
    bool tries_to_steal(const Surroundings& around);
    void go_on_running_off(float seconds, const Surroundings& around);
    // May leave the ground on its way to its target (1.5C `00497f80`).
    void think_of_a_leap(float seconds, const Surroundings& around, bool pursues);
    // Has it fly, swim or go on foot, by where it is and what it is able to do.
    void take_to_its_medium(const Paths& paths);
    // One of a kind that both walks and flies may take off or land (1.5C `00497f80`).
    void think_of_flying(float seconds, std::minstd_rand& random);
    void fall();
    // Goes on with its leap or its fall, and lands.
    void go_on_in_the_air(float seconds, const Paths& paths);
    // Rises or sinks to the height that it flies or swims at.
    void keep_its_height(float seconds, const Surroundings& around);
    void move(float seconds, const Surroundings& around, const std::optional<formats::Vec3>& sent_to);
    // The destination that its script sends it to, if that is in this level.
    std::optional<formats::Vec3> destination(const Surroundings& around) const;
    bool is_near_enough(const Member& member) const;
    // The point of its target that it goes for.
    formats::Vec3 point_of(const Member& target) const;
    // Whether a weapon of this reach gets to the member. `through`: how far into the two bodies it has to get.
    bool gets_to(const Member& member, float reach, float through) const;
    bool is_within(const Member& member, float reach) const;
    // The reach of the weapon that it strikes with. `second`: of its second hand.
    float reach_with(bool second) const;
    void attack(const Member& target, const Surroundings& around);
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
    // `beside`: where it goes to stay with the one that it follows.
    void choose_way(const Surroundings& around, const std::optional<formats::Vec3>& destination,
                    const std::optional<formats::Vec3>& beside);
    void choose_pace();
    // The place where it stays with the one of `Behaviour::follows` (1.5C `00495e70`): on its own side of that one,
    // or where that one stands when it cannot walk straight there. Nothing while it has a target, is sent somewhere
    // or follows nobody. It turns on the party when the creature that it follows is gone.
    std::optional<formats::Vec3> stay_with_the_followed(const Surroundings& around);
    std::size_t gait() const;
    void start(std::size_t action, float rate = 1.0F);

    Walk walk_;
    // `walk_.speed` without its afflictions.
    float speed_ = 0;
    Push push_;
    // Follows the height of its feet smoothly, as floors have steps.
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
    bool bystander_ = false;
    bool hides_ = false;
    // For a creature with a script, the orders of the script have it.
    bool cannot_be_hurt_ = false;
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
    int steal_chance_ = 0;
    bool turns_back_ = false;
    // The seconds until its hand gets to the gold, and whether it did in this update.
    std::optional<float> until_theft_;
    bool robs_ = false;
    // The seconds for which it still runs off, and whether it runs wherever it goes.
    std::optional<float> runs_off_for_;
    bool keeps_running_ = false;
    int leap_chance_ = 0;
    rules::Leap leap_;
    float until_leap_roll_ = 0;
    // The seconds since its leap or its fall began, and where that was.
    std::optional<float> in_the_air_for_;
    formats::Vec3 left_the_ground_at_;
    // Whether it was made or put where it is, so that it may have no floor under it.
    bool unsettled_ = true;
    Medium medium_ = Medium::Land;
    // Whether it is of a kind that both walks and flies, whether it is flying unless something holds it, its chance to
    // take off, in percent, and how high over the ground it flies.
    bool lands_and_flies_ = false;
    bool flies_ = false;
    int fly_chance_ = 0;
    float flying_height_ = 0;
    float until_flight_roll_ = 0;
    // For a body type that stays at the surface of the water: how deep its feet are there.
    std::optional<float> rides_at_;
    // The height of its feet that it keeps while it flies, or at the surface of the water, and whether it is wholly
    // under water.
    float keeps_at_ = 0;
    bool submerged_ = false;
    // `claws_lit`, and the seconds until both go out.
    std::array<std::optional<std::uint8_t>, 2> claws_lit_{};
    std::optional<float> until_claws_out_;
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
    // Whether the one that it follows is far enough away for it to run.
    bool follows_from_afar_ = false;
    // Whether it has stopped closing in on its target until it can attack again.
    bool holds_back_ = false;
    bool gives_ground_ = false;
    // See `Seen`: of its target, or of whom it may take for it, and of the party member.
    float distance_ = std::numeric_limits<float>::infinity();
    bool in_sight_ = false;
    bool in_front_ = false;
    std::optional<std::uint32_t> looks_at_;
    Seen party_member_;
    float until_look_ = 0;
    Disposition disposition_;
    rules::AfflictionRules affliction_rules_{false};
    Casting casting_;
    // Whether it could not walk at the last update and for how many seconds more, and whether it dares to attack in
    // this one.
    bool held_ = false;
    float held_for_ = 0;
    bool dares_ = true;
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
    float action_rate_ = 1;
};

} // namespace odl::simulation
