#pragma once

#include "engine/data/action_table.h"
#include "engine/level/creatures.h"
#include "engine/model/playback.h"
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

// The item that a member no longer has once what is drawn of it is to go: 0 for what is its own, like its hair.
std::uint16_t item_it_can_lose(const level::Attachment& drawn, std::span<const std::uint16_t> worn);

// A member of the party, and what it plays.
class PartyMember {
public:
    // `body` is a number of the table of bodies, and `style` the way in which it holds what is in its hands
    // (rules::way_of_holding). The table of actions has to outlive it.
    PartyMember(std::size_t body, const formats::Vec3& feet, float heading, const data::ActionTable& actions,
                std::uint8_t style = 0);

    // Has it play what it is doing, once its model is there. The animations have to outlive it.
    void start(const model::AnimationSet& animations, double now);
    // Has it go on for the last `seconds` before `now`.
    void update(float seconds, double now, const Steering& steering, const Paths& paths);

    // The numbers of the animations that it may play.
    std::set<std::uint8_t> animations() const;
    const model::Playback& playing() const { return playback_; }
    // As those that draw it have it.
    level::Creature drawn() const;
    Member as_member() const {
        return {movement.feet(), movement.body(), character, swings_ && until_ready_ > 0.0F, foe_};
    }
    // It loses hit points and reels by the rules of a release, or dies when none are left. One without a
    // character loses none.
    void lose(std::int32_t hit_points, const rules::Fights& fights);
    // It feels a blow that does it no harm, and reels as of the least.
    void feel(const rules::Fights& fights);
    // What comes of the last `seconds` with its head under water, `most` being those for which it can hold its
    // breath. Out of the water it has all of it again at once. For one with a character alone.
    enum class Breath : std::uint8_t { Lasts, Bubbles, Drowns };
    Breath breathe(float seconds, bool under_water, std::int32_t most);
    // In seconds, and more than it can hold for one that drowns.
    std::int32_t breath_spent() const;
    // Whether it no longer wears an item: see `item_it_can_lose`.
    bool has_lost(std::uint16_t item) const { return item != 0 && character != nullptr && !character->wears(item); }
    bool dead() const { return character != nullptr && character->hit_points <= 0; }
    // Has it swing at what is ahead, if it is on its feet and its wait is over. It waits `wait` seconds
    // after a blow at the least, and the times of its swings are divided by `quickness` (rules::Fights).
    void strike(float wait, float quickness);
    // Has it break the prop of a number with one swing, if it could strike.
    void strike_at(std::uint32_t prop);
    // Has it hold its guard up by the rules of a release while the button for it is `held`: the guard
    // goes up once it is on its feet and its wait is over, and who reels loses it. A guard that goes up at
    // a press comes down by itself after a time.
    void hold_guard(bool held, const rules::Guard& rules);
    bool guards() const { return guards_; }
    // The number of the creature that it has ahead to fight, which has it stand as in a fight.
    void face(std::optional<std::uint32_t> foe) { foe_ = foe; }
    // Whether a blow of its lands with this update, once, and what its swing adds to the reach of its weapon.
    bool take_blow() { return std::exchange(blow_lands_, false); }
    // The prop that this blow is for. Nothing for one that is for whomever it meets.
    std::optional<std::uint32_t> prop_struck() const { return struck_prop_; }
    float more_reach() const { return more_reach_; }
    // The way of holding a weapon that its animations and its swings are those of.
    std::uint8_t style() const { return style_; }
    std::size_t body() const { return body_; }

    PartyMovement movement;
    // What it is, has and knows, which has to outlive it. Null for one that the scripts keep nothing of.
    data::Character* character = nullptr;

private:
    std::size_t action_now() const;
    bool on_its_feet() const;
    bool gets_ready_to_strike();
    void reel(const rules::Reeling& reeling);
    std::optional<std::size_t> step_behind_the_guard(const Steering& steering) const;
    std::size_t next_idle();

    std::size_t body_;
    std::uint8_t style_;
    const data::ActionTable* actions_;
    const model::AnimationSet* animations_;
    model::Playback playback_;
    // What it did last, of the actions that go on for as long as it moves so.
    std::optional<std::size_t> action_;
    float until_idle_;
    std::size_t idle_row_ = 0;
    std::size_t idle_ = 0;
    std::minstd_rand random_;
    // The seconds until it has got over a blow and over the harm done to it last, and the action that it
    // reels with from the next update on.
    float until_recovered_ = 0;
    float until_steady_ = 0;
    std::optional<std::size_t> reels_;
    // The swing of its row that comes next, and the one that it starts with the next update.
    std::size_t next_swing_ = 0;
    std::optional<std::size_t> starts_swing_;
    // Whether it is a swing that its wait follows.
    bool swings_ = false;
    // The seconds until its wait is over, for which its swing still keeps it, and after those in which the
    // next of the row follows; then those until its blow lands, and what the swing adds to its reach.
    float until_ready_ = 0;
    float until_swung_ = 0;
    float until_row_ends_ = 0;
    std::optional<float> until_blow_;
    float more_reach_ = 0;
    bool blow_lands_ = false;
    std::optional<std::uint32_t> struck_prop_;
    // Whether its guard is up, is to go up once it can, and whether the button was held at the last call;
    // the seconds until one that went up at a press comes down, and the step that the keys ask for behind it.
    bool guards_ = false;
    bool raises_guard_ = false;
    bool held_guard_ = false;
    rules::Guard guard_;
    float until_guard_falls_ = 0;
    std::optional<std::size_t> guard_step_;
    std::optional<std::uint32_t> foe_;
};

} // namespace odl::simulation
