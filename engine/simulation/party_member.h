#pragma once

#include "engine/data/action_table.h"
#include "engine/level/creatures.h"
#include "engine/model/playback.h"
#include "engine/rules/creature_moves.h"
#include "engine/rules/fight.h"
#include "engine/simulation/acting_creature.h"
#include "engine/simulation/party_movement.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <utility>

namespace odl::simulation {

class PartyMember {
public:
    // `body_type` is an index into the body table, and `style` is its weapon stance (rules::way_of_holding). The table
    // of actions has to outlive it.
    PartyMember(std::size_t body_type, const formats::Vec3& feet, float heading, const data::ActionTable& actions,
                std::uint8_t style = 0);

    // Starts its animation, once its model is loaded. To be called again when its model changes, which does not
    // interrupt the animation. The animations have to outlive the member.
    void start(const model::AnimationSet& animations, double now);
    // Changes its weapon stance, which breaks off a swing. `start` has to follow, with the animations of the new
    // stance.
    void change_style(std::uint8_t style);
    // Advances it by `seconds`, up to `now`.
    void update(float seconds, double now, const Steering& steering, const Paths& paths);

    std::set<std::uint8_t> animations() const;
    const model::Playback& playing() const { return playback_; }
    // The member as a `level::Creature`, for drawing.
    level::Creature drawn() const;
    Member as_member() const {
        return {movement.feet(), movement.body(), character, swings_ && until_ready_ > 0.0F, foe_};
    }
    // It loses hit points and staggers by the rules of a release, or dies when none are left. A member without a
    // character loses none. `from_a_big_body_type`: the attacker's body type is one of
    // `rules::is_felt_though_stopped`, whose damage staggers a member that was hurt a moment ago like any other.
    void lose(std::int32_t hit_points, const rules::Fights& fights, bool from_a_big_body_type = false);
    // A blow that does no damage still staggers it, like a blow of 0 damage.
    void feel(const rules::Fights& fights);
    // Advances its breathing by `seconds`. `most` is how long it can hold its breath, in seconds. Out of the water
    // the breath refills at once. Requires a character.
    enum class Breath : std::uint8_t { Lasts, Bubbles, Drowns };
    Breath breathe(float seconds, bool under_water, std::int32_t most);
    // The breath used up, in seconds. It reaches the maximum or more when the member drowns.
    std::int32_t breath_spent() const;
    bool dead() const { return character != nullptr && character->hit_points <= 0; }
    // Swings at what is ahead, if it is on its feet and the attack delay is over. `wait` is the minimum delay after
    // an attack, in seconds. Swing times are divided by `quickness` (rules::Fights).
    void strike(float wait, float quickness);
    // Swings once to break the prop with this number, if it can attack.
    void strike_at(std::uint32_t prop);
    // Shoots or throws, if it can attack. `wait` is the minimum delay after the shot, in seconds.
    void shoot(const rules::Shot& shot, float wait);
    // Whether its missile leaves its hand in this update. Returned once.
    bool take_shot() { return std::exchange(shot_leaves_, false); }
    // Whether it can use an item (1.5C `0048ed70`): it is well, its guard is down and no delay is left.
    bool can_use_items() const {
        return !dead() && until_recovered_ <= 0.0F && until_ready_ <= 0.0F && !guards_;
    }
    // Plays the animation of using an item, which keeps it busy for `seconds`.
    void use_item(float seconds);
    // Raises the guard by the rules of a release while the block button is `held`. The guard goes up once the member
    // is on its feet and the attack delay is over. Staggering lowers it. A guard raised by a press lowers by itself
    // after a time.
    void hold_guard(bool held, const rules::Guard& rules);
    bool guards() const { return guards_; }
    // The number of the creature ahead that is its foe. With a foe it takes the fighting stance, which is another one
    // with a bow in hand.
    void face(std::optional<std::uint32_t> foe, bool holds_bow) {
        foe_ = foe;
        holds_bow_ = holds_bow;
    }
    // Whether its attack hits in this update (true only once), and the extra reach of that swing.
    bool take_blow() { return std::exchange(blow_lands_, false); }
    // The prop that this blow is for. Nothing when the blow is for whatever creature it hits.
    std::optional<std::uint32_t> prop_struck() const { return struck_prop_; }
    float more_reach() const { return more_reach_; }
    // The weapon stance that its animations and swings belong to.
    std::uint8_t style() const { return style_; }
    std::size_t body_type() const { return body_type_; }

    PartyMovement movement;
    // Its character sheet, which has to outlive it. Null for a member that the scripts store nothing about.
    data::Character* character = nullptr;

private:
    std::size_t action_now() const;
    bool on_its_feet() const;
    bool gets_ready_to_strike();
    void reel(const rules::Reeling& reeling);
    std::optional<std::size_t> step_behind_the_guard(const Steering& steering) const;
    std::size_t next_idle();

    std::size_t body_type_;
    std::uint8_t style_;
    const data::ActionTable* actions_;
    const model::AnimationSet* animations_;
    model::Playback playback_;
    // The last action started, of those that last as long as the movement does.
    std::optional<std::size_t> action_;
    float until_idle_;
    std::size_t idle_row_ = 0;
    std::size_t idle_ = 0;
    std::minstd_rand random_;
    // The seconds until it recovers from a stagger and from the last damage, and the stagger action to start in the
    // next update.
    float until_recovered_ = 0;
    float until_steady_ = 0;
    std::optional<std::size_t> reels_;
    // The index of the next swing in the combo, and the action of a swing or of using an item to start in the next
    // update.
    std::size_t next_swing_ = 0;
    std::optional<std::size_t> starts_action_;
    // Whether the current swing is an attack with a delay after it.
    bool swings_ = false;
    // The seconds until the attack delay is over, until the swing itself ends, and after that until the combo ends.
    // Then the seconds until the blow hits, and the extra reach of the swing.
    float until_ready_ = 0;
    float until_swung_ = 0;
    float until_row_ends_ = 0;
    std::optional<float> until_blow_;
    float more_reach_ = 0;
    bool blow_lands_ = false;
    std::optional<float> until_shot_;
    bool shot_leaves_ = false;
    std::optional<std::uint32_t> struck_prop_;
    // Whether the guard is up, whether it should go up when possible, and whether the button was held at the last
    // call. Then the seconds until a guard raised by a press lowers, and the guard step that the movement keys ask
    // for.
    bool guards_ = false;
    bool raises_guard_ = false;
    bool held_guard_ = false;
    rules::Guard guard_;
    float until_guard_falls_ = 0;
    std::optional<std::size_t> guard_step_;
    std::optional<std::uint32_t> foe_;
    bool holds_bow_ = false;
};

} // namespace odl::simulation
