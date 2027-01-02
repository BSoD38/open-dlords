#pragma once

#include "engine/data/segment_state.h"
#include "engine/formats/data_tables.h"
#include "engine/level/creatures.h"
#include "engine/rules/attack_sounds.h"
#include "engine/rules/status_effects.h"
#include "engine/rules/combat.h"
#include "engine/rules/creature_moves.h"
#include "engine/simulation/casting.h"
#include "engine/simulation/npc_script.h"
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
inline constexpr std::int32_t overworld_level = -1;
// An attack hits only within this angle to either side of where the attacker faces (1.5C `00417e90`).
inline constexpr float attack_half_arc = 144.0F;

// A player character as the creatures see it, or a creature that another one has as its target. In world units.
struct Target {
    formats::Vec3 feet;
    Body body;
    // See `NpcScript::Player`.
    data::Character* character = nullptr;
    // Whether it is swinging, and the number of the creature that it attacks: see `PlayerCharacter::target`.
    bool strikes = false;
    std::optional<std::uint32_t> foe{};
    // Whether an NPC talks with it. The game holds the creatures still then (1.5C `00497230`, Steam `004acd20`).
    bool talks = false;
    // The number of the creature.
    std::uint32_t number = level::player_number;
    // The radius in its record. That of `body` is smaller, and 0 for one that nothing collides with.
    float record_radius = 512.0F;
    // For a player character: `PlayerCharacter::is_in_combat_for_script`.
    bool in_combat = false;

    // The position at a creature's eye height, and the one halfway up the body.
    formats::Vec3 eyes() const { return {feet.x, feet.y + Walk::eye_height, feet.z}; }
    formats::Vec3 middle() const { return {feet.x, feet.y + body.height / 2.0F, feet.z}; }
};

// A player of the usual size who stands at `feet`.
// shortcut: players of one race are half as wide again; ask for the race.
inline Target target_at(const formats::Vec3& feet) { return {feet, body_of(formats::MonsterRecord{})}; }

// The world around a creature during an update.
struct Surroundings {
    const Paths& paths;
    // The script number of the level that the creature is in, or `overworld_level`.
    std::int32_t level = overworld_level;
    WorldFlags& flags;
    std::minstd_rand& random;
    // Whom it has as its target or may take for it: the player character or another creature.
    // shortcut: there is one player character; choose among all of them once there are more.
    std::optional<Target> target;
    // Every creature of the scene, the creature itself among them.
    std::span<const Fellow> others{};
    // The player character, while `target` is another creature or nobody.
    std::optional<Target> untargeted_player{};
    // See `Simulation::hold_creatures`.
    bool held = false;

    const std::optional<Target>& player() const { return untargeted_player ? untargeted_player : target; }
};

// What status effects change in who goes for whom (docs/systems/statuses.md).
struct Disposition {
    // It takes nobody for its target.
    bool charmed = false;
    // One time in two it goes for the foes of the player, whatever its side.
    bool insane = false;
    // One time in two the others take it for a foe, whatever its side.
    bool hated = false;

    bool operator==(const Disposition&) const = default;
};

// How a creature attacks.
struct MeleeAttack {
    // What decides its moves. The creature itself fills in `combo_state` and `distance`.
    rules::Attacker who;
    // The delay between an attack and the next one, in seconds. A move can make it longer.
    float wait = 0;
    // The weapon of its second hand: its item id, stance and attack flags as in `rules::Attacker`, and its reach in
    // world units. One first attack in three uses it, if the target is within its reach (1.5C `0042cbb0`).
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
struct RangedAttack {
    rules::Shot shot;
    // It shoots at a target that is no nearer than `min_range` and no farther than `max_range`, in world units.
    float min_range = 0;
    float max_range = 0;
    // The delay between a shot and its next attack, in seconds.
    float wait = 0;
};
// A hit of a creature's attack that lands.
struct Landing {
    rules::StyleBonus bonus;
    // `rules::Move::style`.
    std::uint8_t style = 0;
    // A hit of a sweep meets the creature or player with the number `on` wherever that now stands. Any other hit only
    // meets somebody in reach.
    bool sweeps = false;
    std::uint32_t on = level::player_number;
    // `rules::Move::has_reduced_push`.
    bool has_reduced_push = false;
    // The hit is one of the weapon of its second hand.
    bool second_weapon = false;
};
// A creature and its AI. It wanders along the waypoints of its level or follows its script, wakes, notices the player,
// chases it and attacks it. See docs/systems/creature-behaviour.md.
class ActingCreature {
public:
    // `radius` is that of its bounding sphere, in world units.
    ActingCreature(const level::Creature& creature, const formats::MonsterRecord& kind, float radius,
                   std::optional<NpcScript> script = std::nullopt);
    void set_radius(float radius) { walk_.radius = radius; }
    void set_melee_attack(const MeleeAttack& attack) { melee_attack_ = attack; }
    const std::optional<MeleeAttack>& melee_attack() const { return melee_attack_; }
    // The reach of the melee weapon in its hand, in world units.
    void set_melee_reach(float reach) {
        melee_reach_ = reach;
        reach_ = ranged_in_hand_ ? reach_ : reach;
    }
    // Gives it a ranged weapon, which it takes in its hand for a target that it can shoot and cannot strike (1.5C
    // `00419360`, Steam `0041f6c0`).
    void set_ranged_attack(const RangedAttack& attack) { ranged_attack_ = attack; }
    // Sets the version whose rules say how its status effects affect it.
    void set_status_rules(const rules::StatusRules& rules) { status_rules_ = rules; }
    // Sets `rules::CombatRules::hit_depth` of the game version.
    void set_hit_depth(float depth) { hit_depth_ = depth; }
    // Sets its speed, in the unit of its record: see `rules::CombatRules::speed`.
    void set_speed(float speed) { speed_ = speed; }
    // The chance that it raises its shield, from its record, in percent.
    void set_shield_chance(int chance) { shield_chance_ = chance; }
    // The chance that it tries to steal gold from its target, from its record, in percent. `turns_back`: it goes for
    // the player again once its flight is over, as in the Steam version.
    void set_steal_chance(int chance, bool turns_back) {
        steal_chance_ = chance;
        is_turning_back_ = turns_back;
    }
    // The chance that it leaps at its target, from its record, in percent.
    void set_leap(int chance, const rules::Leap& leap) {
        leap_chance_ = chance;
        leap_ = leap;
        walk_.leap_pace = leap.pace;
    }
    // The chances that it steps aside or back while it waits to attack, from its record, in percent.
    void set_step_chances(int aside, int back) {
        step_aside_chance_ = aside;
        step_back_chance_ = back;
    }

    // Saving and restoring. The state leaves out the object number and the hit points. An attack or walk in progress
    // is not saved.
    data::CreatureState state() const;
    void resume(const data::CreatureState& was);

    void update(float seconds, const Surroundings& around);
    // The player character speaks to it. False when it does not listen.
    bool speak();
    // Wakes it, if it is dormant. Called for an event.
    void wake();
    // Called for an event.
    void set_can_be_hurt(bool can);
    // Takes the player character as its target at once, as a creature spawned around the player does (1.5C `0048f0d0`).
    void notice() { behaviour_.has_target = true; }
    // Holds it where it appears for `seconds`, as a creature that a spell has summoned.
    void arrive(float seconds);
    // Has it side with the player or no longer do so, as one that a player summoned or possesses. It drops its target.
    void side_with_player(bool ally);
    // Has it stay with the player character (`level::player_number`) or with a creature while it has no target, or with
    // nobody.
    void follow(std::optional<std::uint32_t> whom) { behaviour_.follows = whom; }
    // Has it go for another creature, or for the player character.
    void set_target(std::uint32_t whom);
    void drop_target();
    // Set by whoever counts the time of the status effects. It is not saved.
    void set_disposition(const Disposition& disposition) { disposition_ = disposition; }
    const Disposition& disposition() const { return disposition_; }
    // Takes it out of the world, with no corpse.
    void leave() { left_ = true; }
    // Kills it. The corpse stays for a while, then disappears.
    void die();
    void set_corpse_time(float seconds) { corpse_timer_ = seconds; }
    // Staggers it from damage: it does nothing else for `seconds`, and an attack in progress never lands.
    void stagger(float seconds, rules::Stagger::Severity severity = rules::Stagger::Severity::Medium);
    // Damage that does not stagger it makes it step back from its target, if it has room behind it.
    void step_back() { is_stepping_back_ = true; }
    // It has avoided an attack and counters: it lowers its guard and need not wait to attack.
    void counter();
    // Whether it does nothing now because an NPC talks with the player.
    bool is_waiting_for_conversation(const std::optional<Target>& player) const;
    // Whether it chooses in this update what to do to its target.
    bool is_ready_for(const Target& target) const;
    // Whether nothing keeps it from an attack or a cast. In a leap it can only strike.
    bool is_ready() const;
    // Begins a cast, which has been paid for.
    void cast(const rules::Cast& cast);
    Casting& casting() { return casting_; }
    const Casting& casting() const { return casting_; }
    // The kind of emitter on its right hand and on its left while the claw there is lit (`rules::ClawLight`).
    const std::array<std::optional<std::uint8_t>, 2>& lit_claws() const { return lit_claws_; }
    // Knocks it back, dead or alive. `velocity` is the initial velocity.
    void push(const formats::Vec3& velocity) { push_.add(velocity); }
    // Sets its position, when a door pushes or carries it.
    void set_position(const formats::Vec3& feet);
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
    bool falls() const { return airborne_seconds_ && !leaps(); }
    // Whether its wings, or what else it is held up by, keep it in the air. One that is held or dead falls.
    bool flies() const { return flies_ && !dead() && rules::can_walk(status_effects); }
    // Whether it flies and is of a kind that also walks, which has animations of its own for the air.
    bool hovers() const { return walks_and_flies_ && flies(); }
    float heading() const { return walk_.heading; }
    const Body& body() const { return walk_.body; }
    // The height of its body and the radius in its record, even if it does not collide.
    float body_height() const { return body_height_; }
    float record_radius() const { return record_radius_; }
    const Behaviour& behaviour() const { return behaviour_; }
    // Whether it is invisible, because it hides in the ground or its script hides it.
    bool hidden() const { return hides_ || (script_ && script_->orders().unseen); }
    // Null for a creature without a script.
    NpcScript* script() { return script_ ? &*script_ : nullptr; }
    const NpcScript* script() const { return script_ ? &*script_ : nullptr; }
    bool dead() const { return corpse_timer_.has_value(); }
    bool bystander() const { return bystander_; }
    // Whether it has left, its script has removed it, or its corpse has disappeared.
    bool gone() const {
        return left_ || (script_ && script_->orders().gone) || (corpse_timer_ && *corpse_timer_ <= 0.0F);
    }
    bool can_be_hurt() const {
        return !dead() && !gone() && !(script_ ? script_->orders().cannot_be_hurt : cannot_be_hurt_);
    }
    bool guards() const { return guard_timer_ > 0.0F; }
    // The number of the creature or player that it has as its target.
    std::optional<std::uint32_t> target() const {
        return behaviour_.has_target ? std::optional(level::player_number) : behaviour_.target;
    }
    // Whether it takes a target by itself now.
    bool is_seeking_target() const {
        return behaviour_.mode == Behaviour::roaming && behaviour_.provoked && !behaviour_.ignores && !dead() &&
               !gone() && !flee_timer_;
    }
    // Whether its next look round comes within `seconds`.
    bool is_look_due(float seconds) const { return look_timer_ <= seconds; }
    // The distance between the middles of the two bodies.
    float away_from(const Target& somebody) const;
    // How far away somebody is whom it would notice now. Empty when it would not, or when they are no nearer than
    // `within`.
    std::optional<float> notices(const Target& somebody, float within, const Paths& paths) const;
    // Whether a hit of its attack is still to land.
    bool strikes() const { return !coming_.empty(); }
    // Whether it is in its fighting stance.
    bool fights() const { return target() && behaviour_.provoked; }
    // Whether it is in combat: its shield is up, it is staggered, or it waits out its own attack delay (1.5C
    // `00442380`).
    bool in_combat() const {
        return !dead() && !gone() &&
               (guards() || recovery_timer_ > 0.0F || ready_timer_ > 0.0F || busy_timer_ > 0.0F);
    }
    // The action that it starts in this update. Returned once. Its animation plays at `action_rate`.
    std::optional<std::size_t> take_action() { return std::exchange(action_, std::nullopt); }
    float action_rate() const { return action_rate_; }
    // The attack that it starts in this update. Returned once.
    std::optional<rules::Move> take_begun_attack() { return std::exchange(begun_attack_, std::nullopt); }
    // Whether it goes somewhere on its feet or its wings.
    bool walks() const { return gait_ && !leaps(); }
    // The next hit of its attack that lands in this update. Each is returned once.
    std::optional<Landing> take_hit();
    // Whether its hand gets to the gold of its target in this update. Returned once.
    bool take_theft() { return std::exchange(robs_, false); }
    // Whether it is near enough to the player to rob it (1.5C `00417e90`).
    bool is_in_theft_reach(const Target& player) const;
    // Runs off with what it stole, for a minute: it has no target, wanders at a run, and one without a script is gone
    // once the player is far away (1.5C `0042ad90`).
    // shortcut: it is gone at once, where the game fades it; fade it with the dead that fade.
    void run_off(const Paths& paths);
    // Whether its ranged weapon is in its hand, and whether the missile is: an arrow, or the weapon that it throws.
    bool holds_ranged() const { return ranged_in_hand_; }
    bool holds_missile() const { return loaded_; }
    // Whether the missile left its hand in this update. Returned once.
    bool take_shot() { return std::exchange(fired_, false); }
    // Whether its attack would hit its target, with a reach longer by `more_reach` (1.5C `00417e90`).
    bool reaches(const Target& target, float more_reach = 0) const;
    // A score for its attack, which hits whoever has the lowest score. Nothing when it does not reach them. `second`:
    // with the weapon of its second hand.
    std::optional<float> hit_score_on(const Target& struck, float more_reach, bool second, const Paths& paths) const;
    // A score for a player's attack with this `reach`, which hits the creature with the lowest score. Nothing when the
    // attack cannot reach it.
    std::optional<float> hit_score_from(const Target& player, float heading, float reach, const Paths& paths) const;
    // A score for choosing the foe of a player that faces along `heading`: the lowest score wins (1.5C `00494910`).
    // Empty when the creature is farther than `reach`, is more than `arc` units of angle to either side, sides with
    // the player, or has a script and has not been provoked. Without an `arc` it is the player's target already, which
    // can be at any angle and can be an ally (Steam `0044b450`).
    std::optional<float> foe_distance(const Target& player, float heading, float reach, std::optional<float> arc,
                                      const Paths& paths) const;
    // An attack of the creature or player with this number hits it. A hit by a player is reported to its script and
    // turns it hostile to the player, unless it cannot be hit (1.5C `0041cdc0`). False when the hit does no damage.
    // `hurts_protected`: the hit does damage to a creature that nothing else can hurt.
    bool be_struck(std::uint32_t by = level::player_number, bool hurts_protected = false);

    // Whoever counts their time changes them.
    data::StatusEffects status_effects;
    rules::ComingSounds attack_sounds;

private:
    void stand_held();
    void update_guard(float seconds);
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
    Seen look_at(const Target& somebody, const Paths& paths, std::optional<bool> known_in_sight) const;
    static bool notices(const Seen& seen);
    bool notices() const { return notices({distance_, in_sight_, in_front_}); }
    void follow_script(float seconds, const Surroundings& around, const std::optional<formats::Vec3>& sent_to);
    void recover(float seconds, const Surroundings& around);
    // May raise its shield instead of doing what it would do next (1.5C `00429dc0`, Steam `00435ac0`).
    bool raises_shield(const Surroundings& around);
    // May reach for the gold of its target, before anything else that it would do (1.5C `00429dc0`, `0042ac30`).
    bool try_theft(const Surroundings& around);
    void update_flight_from_foe(float seconds, const Surroundings& around);
    // May leave the ground on its way to its target (1.5C `00497f80`).
    void consider_leap(float seconds, const Surroundings& around, bool pursues);
    // Has it fly, swim or go on foot, by where it is and what it is able to do.
    void update_medium(const Paths& paths);
    // One of a kind that both walks and flies may take off or land (1.5C `00497f80`).
    void think_of_flying(float seconds, std::minstd_rand& random);
    void fall();
    // Goes on with its leap or its fall, and lands.
    void update_airborne(float seconds, const Paths& paths);
    // Rises or sinks to the height that it flies or swims at.
    void update_height(float seconds, const Surroundings& around);
    void move(float seconds, const Surroundings& around, const std::optional<formats::Vec3>& sent_to);
    // The destination that its script sends it to, if that is in this level.
    std::optional<formats::Vec3> destination(const Surroundings& around) const;
    bool is_near_enough(const Target& target) const;
    // The point of its target that it goes for.
    formats::Vec3 point_of(const Target& target) const;
    // Whether a weapon of this reach gets to the target. `through`: how far into the two bodies it has to get.
    bool can_reach(const Target& target, float reach, float through) const;
    bool is_within(const Target& target, float reach) const;
    // The reach of the weapon that it strikes with. `second`: of its second hand.
    float reach_with(bool second) const;
    void attack(const Target& target, const Surroundings& around);
    void choose_weapon(const Target& target);
    // Whether nothing is between it and its target (1.5C `004299b0`, Steam `004263b0`).
    bool has_clear_shot(const Target& target, const Paths& paths) const;
    void shoot_at(const Target& target, const Paths& paths);
    void update_missile(float seconds);
    // While it cannot attack, it may stop closing in on its target and step aside or back (1.5C `00429b80`).
    void consider_step(const Surroundings& around);
    enum class Side : std::uint8_t { Back, Left, Right };
    void start_step(Side side, const Surroundings& around);
    void take_step(float seconds, const Surroundings& around);
    // `beside`: where it goes to stay with the one that it follows.
    void choose_path(const Surroundings& around, const std::optional<formats::Vec3>& destination,
                     const std::optional<formats::Vec3>& beside);
    void choose_pace();
    // The place where it stays with the one of `Behaviour::follows` (1.5C `00495e70`): on its own side of that one,
    // or where that one stands when it cannot walk straight there. Nothing while it has a target, is sent somewhere
    // or follows nobody. It turns on the player when the creature that it follows is gone.
    std::optional<formats::Vec3> find_follow_position(const Surroundings& around);
    std::size_t gait() const;
    void start(std::size_t action, float rate = 1.0F);

    Walk walk_;
    // `walk_.speed` without its status effects.
    float speed_ = 0;
    Push push_;
    // Follows the height of its feet smoothly, as floors have steps.
    float height_ = 0;
    std::optional<NpcScript> script_;
    Behaviour behaviour_;
    // Its body when its script has others collide with it, whatever its record says.
    Body solid_body_;
    // The height of its body, even if it does not collide.
    float body_height_ = 0;
    // The radius in its record, the reach of the weapon in its hand, and that of its melee weapon.
    float record_radius_ = 0;
    float reach_ = 0;
    float melee_reach_ = 0;
    float hit_depth_ = 1024.0F;
    bool can_run_ = false;
    bool long_combat_walk_ = false;
    bool never_holds_back_ = false;
    bool hunts_ = false;
    bool bystander_ = false;
    bool hides_ = false;
    // For a creature with a script, the orders of the script have it.
    bool cannot_be_hurt_ = false;
    bool left_ = false;
    bool wakes_on_approach_ = false;
    // How far below the ground it is.
    float depth_ = 0;
    // While it wakes, the seconds until it is awake.
    float wake_timer_ = 0;
    // The seconds until a corpse disappears, and until it recovers from a stagger.
    std::optional<float> corpse_timer_;
    float recovery_timer_ = 0;
    std::optional<MeleeAttack> melee_attack_;
    std::optional<RangedAttack> ranged_attack_;
    bool ranged_in_hand_ = false;
    bool loaded_ = false;
    bool fired_ = false;
    // The seconds until the missile appears in its hand, and until the missile leaves.
    std::optional<float> reload_timer_;
    std::optional<float> fire_timer_;
    // The seconds until its shield is lowered, and until it considers raising it again.
    int shield_chance_ = 0;
    float guard_timer_ = 0;
    float shield_timer_ = 0;
    // The seconds until it may attack again, and those for which its attack keeps it where it stands.
    float ready_timer_ = 0;
    float busy_timer_ = 0;
    // `rules::Move::combo_state` of its last move, or 0 when no move can follow it, and the seconds until the next move
    // of the combo can start. That move starts only in the update in which the time runs out.
    std::uint8_t combo_state_ = 0;
    float combo_step_timer_ = 0;
    int steal_chance_ = 0;
    bool is_turning_back_ = false;
    // The seconds until its hand gets to the gold, and whether it did in this update.
    std::optional<float> theft_timer_;
    bool robs_ = false;
    // The seconds for which it still runs off, and whether it runs wherever it goes.
    std::optional<float> flee_timer_;
    bool is_running_off_ = false;
    int leap_chance_ = 0;
    rules::Leap leap_;
    float leap_roll_timer_ = 0;
    // The seconds since its leap or its fall began, and where that was.
    std::optional<float> airborne_seconds_;
    formats::Vec3 takeoff_position_;
    // Whether it was made or put where it is, so that it may have no floor under it.
    bool unsettled_ = true;
    Medium medium_ = Medium::Land;
    // Whether it is of a kind that both walks and flies, whether it is flying unless something holds it, its chance to
    // take off, in percent, and how high over the ground it flies.
    bool walks_and_flies_ = false;
    bool flies_ = false;
    int fly_chance_ = 0;
    float flying_height_ = 0;
    float flight_roll_timer_ = 0;
    // For a body type that stays at the surface of the water: how deep its feet are there.
    std::optional<float> riding_depth_;
    // The height of its feet that it keeps while it flies, or at the surface of the water, and whether it is wholly
    // under water.
    float cruise_height_ = 0;
    bool submerged_ = false;
    // `lit_claws`, and the seconds until both go out.
    std::array<std::optional<std::uint8_t>, 2> lit_claws_{};
    std::optional<float> claws_timer_;
    // The hits of its attacks that have not landed, with the seconds until each lands, and those that landed in this
    // update.
    struct Coming {
        float after = 0;
        Landing hit;
    };
    std::vector<Coming> coming_;
    std::optional<rules::Move> begun_attack_;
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
    float step_timer_ = 0;
    float stand_timer_ = 0;
    // Whether the one that it follows is far enough away for it to run.
    bool is_distant_follower_ = false;
    // Whether it has stopped closing in on its target until it can attack again.
    bool is_holding_back_ = false;
    bool is_stepping_back_ = false;
    // See `Seen`: of its target, or of whom it may take for it, and of the player character.
    float distance_ = std::numeric_limits<float>::infinity();
    bool in_sight_ = false;
    bool in_front_ = false;
    std::optional<std::uint32_t> watched_creature_;
    Seen player_seen_;
    float look_timer_ = 0;
    Disposition disposition_;
    rules::StatusRules status_rules_{false};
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
    float choice_timer_ = 0;
    float get_up_timer_ = 0;
    float run_timer_ = 0;
    // The current movement action, if it is moving, and the action that it started last.
    std::optional<std::size_t> gait_;
    std::size_t doing_ = 0;
    std::optional<std::size_t> action_;
    float action_rate_ = 1;
};

} // namespace odl::simulation
