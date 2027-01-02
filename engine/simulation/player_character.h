#pragma once

#include "engine/data/action_table.h"
#include "engine/level/creatures.h"
#include "engine/model/playback.h"
#include "engine/rules/attack_sounds.h"
#include "engine/rules/status_effects.h"
#include "engine/rules/combat.h"
#include "engine/rules/creature_moves.h"
#include "engine/simulation/acting_creature.h"
#include "engine/simulation/casting.h"
#include "engine/simulation/crushing.h"
#include "engine/simulation/player_movement.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace odl::simulation {

// A hit of a player's attack that lands.
struct PlayerLanding {
    rules::StyleBonus bonus{};
    // `rules::Move::style` and `rules::Hit::second`.
    std::uint8_t style = 0;
    bool second = false;
    // `rules::Move::has_reduced_push`.
    bool has_reduced_push = false;
    // What a sweep found inside its arc when the move started: a number of `InArc`. Nothing for a hit that meets
    // whatever is ahead of the player when it lands.
    std::optional<std::size_t> swept{};
    // The number of the prop that the hit is to break.
    std::optional<std::uint32_t> prop{};
};
// Everything that a sweep of the player reaches now: a number for each, and how far along the arc it is, from 0 to 1
// (`rules::arc_position`).
struct Swept {
    std::size_t number = 0;
    float along = 0;
};
using InArc = std::function<std::vector<Swept>(const rules::Hit::Sweep&)>;

class PlayerCharacter {
public:
    // `body_type` is an index into the body table, and `style` is its weapon stance (rules::weapon_stance). The table
    // of actions has to outlive it.
    PlayerCharacter(std::size_t body_type, const formats::Vec3& feet, float heading, const data::ActionTable& actions,
                    std::uint8_t style = 0);

    // Starts its animation, once its model is loaded. To be called again when its model changes, which does not
    // interrupt the animation unless `redress` came before. The animations have to outlive the player.
    void start(const model::AnimationSet& animations, double now);
    // Its model is built anew from what it wears: everything that the model plays stops, and the next `start` eases
    // it into standing at ease as the action of standing has it (1.5C `004825a0`, Steam `00498fb0`). An attack that is
    // on its way still lands. `style` is its weapon stance, and another one breaks off the swing as well. `start`
    // has to follow, with the animations of the stance. A mirrored player plays the animations of the other side.
    void redress(std::uint8_t style, bool mirrored);
    // Advances it by `seconds`, up to `now`.
    void update(float seconds, double now, const Steering& steering, const Paths& paths);

    std::set<std::uint8_t> animations() const { return animations(style_); }
    // Those that it would play in another weapon stance.
    std::set<std::uint8_t> animations(std::uint8_t style) const;
    const model::Playback& playing() const { return playback_; }
    const model::AnimationSet& animation_set() const { return *animations_; }
    // The player as a `level::Creature`, for drawing. While it climbs a ledge it is at the height of the ledge, and has
    // to be lowered until the bone `ledge_grip_bone` is there.
    level::Creature drawn() const;
    std::optional<std::string_view> ledge_grip_bone() const;
    Target to_target() const {
        return {movement.feet(), movement.body(), character, swings_ && ready_timer_ > 0.0F, target};
    }
    // It loses hit points and staggers by the rules of a release, or dies when none are left. A player without a
    // character loses none. `is_from_big_body`: the attacker's body type is one of
    // `rules::is_felt_when_stopped`, whose damage staggers a player that was hurt a moment ago like any other.
    // Returns what it lost.
    int lose(std::int32_t hit_points, const rules::CombatRules& combat_rules, bool is_from_big_body = false);
    // It lands `height` below the highest point of its fall. Requires a character.
    void land_after(float height, const rules::CombatRules& combat_rules);
    // Poison takes one hit point, which neither wakes it nor makes it stagger.
    void take_poison_damage();
    // A hit that does no damage still staggers it, like a hit of 0 damage.
    void feel(const rules::CombatRules& combat_rules);
    // Advances its breathing by `seconds`. `max_breath` is how long it can hold its breath, in seconds. Out of the
    // water the breath refills at once. Requires a character.
    enum class Breath : std::uint8_t { Lasts, Bubbles, Drowns };
    Breath breathe(float seconds, bool under_water, std::int32_t max_breath);
    // The breath used up, in seconds. It reaches the maximum or more when the player drowns.
    std::int32_t breath_spent() const;
    bool dead() const { return character != nullptr && character->hit_points <= 0; }
    // Starts the next move of its combo, if it is on its feet and the attack delay is over. `wait` is the minimum
    // delay after an attack, in seconds. The times of the move are divided by `attack_speed`
    // (`rules::CombatRules::attack_speed`), but for the time for which it cannot walk. Of `who` it reads the release
    // and the skill, and a `combo_state` that is not 0, which is that of `take_held_combo_state`. A sweep of the move
    // reaches what `in_arc` returns.
    void strike(float wait, float attack_speed, rules::PlayerAttacker who = {}, const InArc& in_arc = {});
    // Steam release: the combo of the move that it starts now because the attack button was held. Returned once.
    std::optional<std::uint8_t> take_held_combo_state() { return std::exchange(held_combo_state_, std::nullopt); }
    // Swings once to break the prop with this number, if it can attack.
    void strike_at(std::uint32_t prop);
    // Shoots or throws, and returns false if it cannot attack. `wait` is the minimum delay after the shot, in seconds.
    bool shoot(const rules::Shot& shot, float wait);
    // Whether its missile leaves its hand in this update. Returned once.
    bool take_shot() { return std::exchange(shot_leaves_, false); }
    // Whether it can use an item (1.5C `0048ed70`): it is well, its guard is down and no delay is left. In Steam the
    // use lowers the guard (`00424cf0`).
    bool can_use_items() const {
        return can_act() && recovery_timer_ <= 0.0F && ready_timer_ <= 0.0F && (!guards_ || guard_.is_held_guard) &&
               !movement.climb();
    }
    // Alive, on its own feet and not in a jump. `update` ignores the steering of any other player.
    bool can_turn() const { return can_go() && movement.can_turn(); }
    // See `PlayerMovement::can_climb`.
    bool can_climb(const Ladder& ladder, float reach) const { return can_go() && movement.can_climb(ladder, reach); }
    // The attack that a spell makes at once need not wait for the end of the cast.
    void get_ready() { ready_timer_ = 0.0F; }
    // It cannot walk, jump or roll for at least `seconds`.
    void root(float seconds) { busy_timer_ = std::max(busy_timer_, seconds); }
    // Plays the animation of using an item, which keeps it busy for `seconds`.
    void use_item(float seconds);
    // While it works at the lock or the trap of a prop it bends over the prop, and neither walks nor acts (1.5C
    // `0053c350`). A medium or heavy stagger, a hold and its death end the work as well.
    void set_working_at_prop(bool works) { is_working_at_prop_ = works; }
    bool is_working_at_prop() const { return is_working_at_prop_; }
    // Begins a cast, whose item has been paid for.
    void cast(const rules::Cast& cast);
    // Ends its attack, shot or cast at once.
    void break_off();
    Casting& casting() { return casting_; }
    const Casting& casting() const { return casting_; }
    // Whether it has attacked or cast at somebody, or somebody at it, in the last 5 s. Other damage does not count.
    // This is the timer of the Steam version (`03412360`), which only rules of that version read: mana, Sneak and
    // the healing by itself.
    bool in_combat() const { return combat_timer_ > 0.0F; }
    // A missile that the parry of its target stops starts no timer in the Collector's Edition (`00428ba0`).
    void enter_combat(bool is_parried_missile = false) {
        combat_timer_ = combat_timeout;
        if (!is_parried_missile) {
            long_combat_timer_ = long_combat_timeout;
        }
    }
    // Whether `incombat` of an NPC's script has it in combat: as `in_combat`, but for 20 s by the rules of the
    // Collector's Edition (the timer at `0315e5a0`). The Steam version has 5 s (`03412360`).
    bool is_in_combat_for_script(bool is_steam_version) const {
        return (is_steam_version ? combat_timer_ : long_combat_timer_) > 0.0F;
    }
    // Whether it has lost hit points a moment ago, by anything but poison.
    bool recently_damaged() const { return recent_damage_timer_ > 0.0F; }
    // Whether damage has hurt or killed it since the last call, or an attack that did none has staggered it. Poison
    // only counts when it kills.
    bool take_pain() { return std::exchange(is_in_pain_, false); }
    // Raises the guard by the rules of a release while the block button is `held`. The guard goes up once the player is
    // on its feet and the attack delay is over. Staggering lowers it. A guard raised by a press lowers by itself after
    // a time.
    void hold_guard(bool held, const rules::Guard& rules);
    bool guards() const { return guards_; }
    // The number of the creature ahead that is its foe. With a foe it takes the fighting stance, which is another one
    // with a bow in hand.
    void face(std::optional<std::uint32_t> foe, bool holds_bow) {
        foe_ = foe;
        holds_bow_ = holds_bow;
    }
    // Its target, or without one the foe ahead.
    std::optional<std::uint32_t> foe() const { return target ? target : foe_; }
    // Steam version: whether it is well enough to keep a target.
    bool can_have_target() const { return !dead() && !rules::is_helpless(status_effects()); }
    // The next hit of its attacks that has landed and was not taken yet.
    std::optional<PlayerLanding> take_hit();
    // The weapon stance that its animations and swings belong to.
    std::uint8_t style() const { return style_; }
    std::size_t body_type() const { return body_type_; }

    PlayerMovement movement;
    Crushing crushing;
    rules::ComingSounds attack_sounds;
    // The number of the creature that its attacks, shots and spells go at. In the Collector's Edition that is always
    // the foe ahead. In the Steam version it lasts: see `Simulation::target`.
    std::optional<std::uint32_t> target;
    // Its character sheet, which has to outlive it. Null for a player that the scripts store nothing about.
    data::Character* character = nullptr;
    // See `rules::CombatRules::natural_healing`. Both versions empty it when a segment is loaded.
    float healing_clock = 0;

private:
    static constexpr float combat_timeout = 5.0F;
    static constexpr float long_combat_timeout = 20.0F;

    // None for a player without a character.
    const data::StatusEffects& status_effects() const;
    // Alive, not at work at a prop, and neither held nor ill.
    bool can_act() const { return !dead() && !is_working_at_prop_ && rules::can_act(status_effects()); }

    // Alive, not at work at a prop, and neither held nor staggered.
    bool can_go() const {
        return !dead() && !is_working_at_prop_ && recovery_timer_ <= 0.0F && rules::can_walk(status_effects());
    }

    std::size_t action_now() const;
    bool is_on_feet() const;
    // Steam release: the playback rate of the animation of going, by how it goes (`004af370`).
    float rate_of_going(const Steering& steering) const;
    rules::Footing footing() const;
    int iron_will(const rules::CombatRules& combat_rules) const;
    bool prepare_strike();
    // In the Collector's Edition it ends a cast.
    void stagger(const rules::Stagger& stagger, const rules::CombatRules& combat_rules);
    std::optional<std::size_t> guarded_step(const Steering& steering) const;
    std::size_t next_idle();

    std::size_t body_type_;
    std::uint8_t style_;
    bool mirrored_ = false;
    const data::ActionTable* actions_;
    const model::AnimationSet* animations_;
    model::Playback playback_;
    // The last action started, of those that last as long as the movement does.
    std::optional<std::size_t> action_;
    // Whether the next `start` eases it into standing.
    bool restarts_standing_ = false;
    float idle_timer_;
    std::size_t idle_row_ = 0;
    std::size_t idle_ = 0;
    std::minstd_rand random_;
    // The seconds until it recovers from a stagger and from the last damage, and the stagger action to start in the
    // next update.
    float recovery_timer_ = 0;
    float steady_timer_ = 0;
    std::optional<std::size_t> stagger_action_;
    // `rules::Move::combo_state` of its last move while the combo can go on, and the action of a move or of using an
    // item to start in the next update.
    std::uint8_t combo_state_ = 0;
    struct Start {
        std::size_t action = 0;
        float rate = 1;
    };
    std::optional<Start> pending_start_;
    // Whether the current move is an attack with a delay after it.
    bool swings_ = false;
    // The seconds until the attack delay is over, until the move itself ends, and after that until the combo ends.
    // Then the seconds for which it cannot walk.
    float ready_timer_ = 0;
    float swing_timer_ = 0;
    float combo_timer_ = 0;
    float busy_timer_ = 0;
    float combat_timer_ = 0;
    float long_combat_timer_ = 0;
    float recent_damage_timer_ = 0;
    bool is_in_pain_ = false;
    Casting casting_;
    // Whether it could not walk at the last update, and for how many seconds more. `hold_action_` is the action of the
    // hold while its pose shows.
    bool held_ = false;
    float held_for_ = 0;
    std::uint16_t hold_action_ = 0;
    // Steam release: `rules::Move::combo_state_if_held` of its last move and the seconds until the held button counts.
    // `held_combo_state_` is that state once the button was held then.
    std::uint8_t combo_state_if_held_ = 0;
    float hold_timer_ = 0;
    std::optional<std::uint8_t> held_combo_state_;
    // The hits on their way, each with the seconds until it lands, and those that have landed.
    struct Coming {
        float after = 0;
        PlayerLanding landing;
    };
    std::vector<Coming> coming_;
    std::vector<PlayerLanding> landed_;
    std::optional<float> shot_timer_;
    bool shot_leaves_ = false;
    // Whether the guard is up, whether it should go up when possible, and whether the button was held at the last
    // call. Then the seconds until a guard raised by a press lowers, and the guard step that the movement keys ask
    // for.
    bool guards_ = false;
    bool is_raising_guard_ = false;
    bool held_guard_ = false;
    rules::Guard guard_;
    float guard_timer_ = 0;
    std::optional<std::size_t> guard_step_;
    std::optional<std::uint32_t> foe_;
    bool holds_bow_ = false;
    bool is_working_at_prop_ = false;
};

} // namespace odl::simulation
