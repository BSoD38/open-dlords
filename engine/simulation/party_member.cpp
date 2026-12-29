#include "engine/simulation/party_member.h"

#include "engine/rules/fight.h"
#include "engine/simulation/creature_animation.h"
#include "engine/simulation/walking.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <utility>

namespace odl::simulation {

namespace {

namespace action = level::creature_action;

const model::AnimationSet no_animations;

constexpr float hard_landing = 2048.0F;
// An idle animation plays after two to four seconds of doing nothing.
constexpr float least_time_until_idle = 2.0F;
constexpr std::size_t more_milliseconds_until_idle = 2000;
// The idle actions, played in the order of a sequence. After a sequence, either of the two follows at random (1.5C
// `00490760`).
constexpr std::array<std::array<std::size_t, 4>, 2> idles{{{32, 37, 33, 39}, {38, 33, 32, 39}}};
// The game skips these two for a member with an empty hand.
constexpr bool needs_a_full_hand(std::size_t idle) {
    return idle == 37 || idle == 38;
}

// A swing: its action, the seconds until its blow hits, the seconds that it occupies the member, the seconds after
// those in which a click starts the next swing of the combo at once, and its extra reach.
struct Swing {
    std::size_t action = 0;
    float lands_after = 0;
    float takes = 0;
    float followed_within = 0;
    float more_reach = 0;
};
// The combos by weapon stance (1.5C `0042cbb0`, styles 0x15 to 0x18; the Steam release has the same numbers): empty
// hand, one hand, two hands, a weapon in each hand, and staff or pole.
// shortcut: skills are ignored, so the finishing blow of a member with 5 in the skill of its weapon never happens,
// and the second weapon of a pair deals no damage. The same routine has the combos for stepping aside or back and for
// Kung Fu. Add them once members can learn these.
constexpr std::array<Swing, 2> punches{{{101, 0.65F, 0.8F, 0.3F, 256.0F}, {102, 0.5F, 0.0F, 0.0F, 0.0F}}};
constexpr std::array<Swing, 3> one_handed{
    {{101, 0.43F, 0.4F, 0.4F, 256.0F}, {102, 0.36F, 0.4F, 0.4F, 0.0F}, {103, 0.33F, 0.5F, 0.4F, 0.0F}}};
constexpr std::array<Swing, 4> two_handed{{{101, 0.5F, 0.75F, 0.35F, 256.0F},
                                           {102, 0.3F, 0.5F, 0.4F, 0.0F},
                                           {103, 0.36F, 0.5F, 0.4F, 0.0F},
                                           {104, 0.36F, 0.5F, 0.4F, 0.0F}}};
constexpr std::array<Swing, 3> paired{
    {{101, 0.3F, 0.8F, 0.3F, 256.0F}, {102, 0.2F, 0.65F, 0.3F, 0.0F}, {103, 0.36F, 0.4F, 0.3F, 0.0F}}};
constexpr std::array<Swing, 4> with_a_pole{{{101, 0.66F, 0.7F, 0.4F, 256.0F},
                                            {102, 0.76F, 0.7F, 0.4F, 0.0F},
                                            {103, 0.66F, 0.8F, 0.4F, 0.0F},
                                            {104, 0.53F, 0.6F, 0.4F, 0.0F}}};

constexpr std::int32_t seconds_between_breaths = 4;

std::int32_t breaths_in(float seconds) {
    constexpr float longest = 3600.0F;
    return static_cast<std::int32_t>(std::min(seconds, longest)) / seconds_between_breaths;
}

const rules::Guard::Step* step_of(const rules::Guard& guard, std::size_t step) {
    switch (step) {
    case action::guard_forward: return &guard.forward;
    case action::guard_back: return &guard.back;
    case action::guard_to_the_left:
    case action::guard_to_the_right: return &guard.sideways;
    default: return nullptr;
    }
}

constexpr std::span<const Swing> row_of(std::uint8_t style) {
    switch (style) {
    case 0: return punches;
    case 2: return two_handed;
    case 3:
    case 4: return paired;
    case 5: return with_a_pole;
    default: return one_handed;
    }
}

} // namespace

PartyMember::PartyMember(std::size_t body_type, const formats::Vec3& feet, float heading,
                         const data::ActionTable& actions, std::uint8_t style)
    : movement(feet, heading, member_at(feet).body), body_type_(body_type), style_(style), actions_(&actions),
      animations_(&no_animations), until_idle_(least_time_until_idle) {}

std::set<std::uint8_t> PartyMember::animations() const {
    std::set<std::size_t> does{action::stand,
                               action::walk,
                               action::run,
                               action::step_right,
                               action::step_left,
                               action::step_back,
                               action::jump,
                               action::land,
                               action::strike,
                               action::swim,
                               action::wade,
                               action::land_hard,
                               action::fall,
                               action::flinch,
                               action::wince,
                               action::stagger,
                               action::die,
                               action::guard,
                               action::guard_to_the_right,
                               action::guard_to_the_left,
                               action::guard_back,
                               action::guard_forward,
                               action::use_item};
    for (const auto& row : idles) {
        does.insert(row.begin(), row.end());
    }
    for (const auto& swing : row_of(style_)) {
        does.insert(swing.action);
    }
    for (const bool thrown : {false, true}) {
        does.insert(rules::shot_of_a_member(thrown).action);
    }
    auto numbers = animations_of(does, body_type_, *actions_);
    numbers.insert({creature_stance::at_ease, creature_stance::fighting, creature_stance::fighting_with_bow,
                    creature_stance::swimming});
    return numbers;
}

void PartyMember::start(const model::AnimationSet& animations, double now) {
    animations_ = &animations;
    if (playback_.layers.empty()) {
        playback_.play(animations, creature_stance::at_ease, now);
        action_ = action::stand;
    }
}

void PartyMember::change_style(std::uint8_t style) {
    if (std::exchange(style_, style) == style) {
        return;
    }
    playback_ = {};
    next_swing_ = 0;
    swings_ = false;
    starts_action_.reset();
    until_blow_.reset();
}

std::size_t PartyMember::next_idle() {
    for (;;) {
        const auto idle = idles[idle_row_][idle_];
        if (++idle_ == idles[idle_row_].size()) {
            idle_ = 0;
            idle_row_ = random_below(random_, idles.size());
        }
        if (style_ != 0 || !needs_a_full_hand(idle)) {
            return idle;
        }
    }
}

bool PartyMember::on_its_feet() const {
    using Motion = PartyMovement::Motion;
    const auto motion = movement.motion();
    return motion != Motion::Jumps && motion != Motion::Falls && motion != Motion::Swims;
}

// 1.5C `00442420`, Steam `0044ab40`: forward has priority. `back_before_sideways` decides between back and sideways.
std::optional<std::size_t> PartyMember::step_behind_the_guard(const Steering& steering) const {
    const bool sideways = steering.left != steering.right;
    if (steering.forward != steering.back && (steering.forward || !sideways || guard_.back_before_sideways)) {
        return steering.forward ? action::guard_forward : action::guard_back;
    }
    if (sideways) {
        return steering.right ? action::guard_to_the_right : action::guard_to_the_left;
    }
    return std::nullopt;
}

std::size_t PartyMember::action_now() const {
    using Motion = PartyMovement::Motion;
    if (guards_) {
        // When the member still moves but no movement key is held, keep the step that matches the movement.
        switch (movement.motion()) {
        case Motion::Stands: return action::guard;
        case Motion::Walks:
        case Motion::Runs: return guard_step_.value_or(action::guard_forward);
        case Motion::StepsBack: return guard_step_.value_or(action::guard_back);
        case Motion::StepsLeft: return guard_step_.value_or(action::guard_to_the_left);
        case Motion::StepsRight: return guard_step_.value_or(action::guard_to_the_right);
        default: break;
        }
    }
    const auto motion = movement.motion();
    if (movement.wades() && (motion == Motion::Walks || motion == Motion::Runs)) {
        return action::wade;
    }
    switch (motion) {
    case Motion::Walks: return action::walk;
    case Motion::Runs: return action::run;
    case Motion::StepsBack: return action::step_back;
    case Motion::StepsLeft: return action::step_left;
    case Motion::StepsRight: return action::step_right;
    case Motion::Jumps: return action::jump;
    case Motion::Falls: return action::fall;
    case Motion::Swims: return action::swim;
    case Motion::Stands: break;
    }
    return action::stand;
}

void PartyMember::lose(std::int32_t hit_points, const rules::Fights& fights, bool from_a_big_body_type) {
    if (character == nullptr || dead() || hit_points <= 0) {
        return;
    }
    character->hit_points = std::max(character->hit_points - hit_points, 0);
    if (dead()) {
        until_blow_.reset();
        return;
    }
    const bool shaken = std::exchange(until_steady_, fights.seconds_shaken()) > 0.0F && !from_a_big_body_type;
    if (const auto reeling = fights.reeling({hit_points, character->hit_points, fights.most_hit_points(*character)},
                                            shaken, body_type_, random_)) {
        reel(*reeling);
    }
}

std::int32_t PartyMember::breath_spent() const {
    return character != nullptr ? breaths_in(character->under_water_for) * seconds_between_breaths : 0;
}

// 1.5C `00496ac0`, Steam `004ac530`.
PartyMember::Breath PartyMember::breathe(float seconds, bool under_water, std::int32_t most) {
    auto& held_for = character->under_water_for;
    if (!under_water) {
        held_for = 0.0F;
        return Breath::Lasts;
    }
    const auto before = breath_spent();
    held_for += seconds;
    if (breath_spent() == before) {
        return Breath::Lasts;
    }
    return breath_spent() < most ? Breath::Bubbles : Breath::Drowns;
}

void PartyMember::feel(const rules::Fights& fights) {
    if (character == nullptr || dead()) {
        return;
    }
    if (const auto reeling = fights.reeling({0, character->hit_points, fights.most_hit_points(*character)}, false,
                                            body_type_, random_)) {
        reel(*reeling);
    }
}

// 1.5C `0041b760`: a light stagger only delays the next attack, and its animation plays over the current one.
void PartyMember::reel(const rules::Reeling& reeling) {
    using How = rules::Reeling::How;
    until_blow_.reset();
    swings_ = false;
    guards_ = false;
    raises_guard_ = false;
    if (reeling.how == How::Lightly) {
        reels_ = action::wince;
        until_ready_ = std::max(until_ready_, reeling.seconds);
        return;
    }
    reels_ = reeling.how == How::Hard ? action::stagger : action::flinch;
    until_recovered_ = std::max(until_recovered_, reeling.seconds);
}

// 1.5C `00443af0` handles the click, and `0048ed70` decides who is able to attack.
bool PartyMember::gets_ready_to_strike() {
    if (dead() || until_recovered_ > 0.0F || !on_its_feet() || (guards_ && !guard_.while_held)) {
        return false;
    }
    guards_ = false;
    if (next_swing_ != 0 && until_swung_ <= 0.0F) {
        until_ready_ = 0.0F;
    }
    return until_ready_ <= 0.0F;
}

// Combo timings: 1.5C `0049a4a0`.
void PartyMember::strike(float wait, float quickness) {
    if (!gets_ready_to_strike()) {
        return;
    }
    const auto row = row_of(style_);
    const auto& swing = row[next_swing_];
    starts_action_ = swing.action;
    swings_ = true;
    next_swing_ = (next_swing_ + 1) % row.size();
    until_swung_ = swing.takes / quickness;
    until_row_ends_ = swing.followed_within;
    until_ready_ = std::max(wait, until_swung_);
    until_blow_ = swing.lands_after / quickness;
    more_reach_ = swing.more_reach;
    struck_prop_.reset();
}

// 1.5C `0042a640`, Steam `004363b0`.
void PartyMember::strike_at(std::uint32_t prop) {
    constexpr float takes = 0.5F;
    constexpr float lands_after = 0.35F;
    if (!gets_ready_to_strike()) {
        return;
    }
    starts_action_ = action::strike;
    swings_ = false;
    next_swing_ = 0;
    until_ready_ = takes;
    until_blow_ = lands_after;
    struck_prop_ = prop;
}

// A stagger does not stop a missile that is about to leave, as for a creature.
void PartyMember::shoot(const rules::Shot& shot, float wait) {
    if (!gets_ready_to_strike()) {
        return;
    }
    starts_action_ = shot.action;
    swings_ = false;
    next_swing_ = 0;
    until_ready_ = std::max(wait, shot.leaves);
    until_shot_ = shot.leaves;
}

void PartyMember::use_item(float seconds) {
    starts_action_ = action::use_item;
    swings_ = false;
    next_swing_ = 0;
    until_ready_ = seconds;
}

void PartyMember::hold_guard(bool held, const rules::Guard& rules) {
    guard_ = rules;
    raises_guard_ = held && (raises_guard_ || rules.while_held || !held_guard_);
    guards_ = guards_ && held;
    held_guard_ = held;
}

void PartyMember::update(float seconds, double now, const Steering& steering, const Paths& paths) {
    until_steady_ -= seconds;
    until_recovered_ -= seconds;
    until_ready_ -= seconds;
    if (until_swung_ > 0.0F) {
        until_swung_ -= seconds;
    } else if (next_swing_ != 0 && (until_row_ends_ -= seconds) <= 0.0F) {
        next_swing_ = 0;
    }
    if (until_blow_ && (*until_blow_ -= seconds) <= 0.0F) {
        until_blow_.reset();
        blow_lands_ = true;
    }
    if (until_shot_ && (*until_shot_ -= seconds) <= 0.0F) {
        until_shot_.reset();
        shot_leaves_ = !dead();
    }
    const bool reels_on = until_recovered_ > 0.0F && !dead();
    // 1.5C `00424d70` raises the guard. The game calls it only once the member can act (`0048ed70`), and only for a
    // press on the ground (`00443a40`). `00497f80` lowers the guard when its time is over.
    const bool was_up = guards_;
    const bool can_raise = raises_guard_ && on_its_feet() && until_ready_ <= 0.0F;
    guards_ = !dead() && !reels_on && !movement.swims() && (guards_ || can_raise);
    raises_guard_ = raises_guard_ && !guards_;
    if (guards_ && !was_up) {
        until_guard_falls_ =
            guard_.seconds + guard_.more_seconds * static_cast<float>(random_below(random_, 1000)) / 1000.0F;
    } else if (guards_ && guard_.seconds > 0.0F && (until_guard_falls_ -= seconds) <= 0.0F) {
        guards_ = false;
    }
    auto steered = dead() || reels_on ? Steering{} : steering;
    const rules::Guard::Step* step = nullptr;
    if (guards_) {
        guard_step_ = step_behind_the_guard(steered);
        step = guard_step_ ? step_of(guard_, *guard_step_) : nullptr;
        steered.runs = false;
        steered.jumps = steered.jumps && guard_.while_held;
        steered.pace = step != nullptr ? step->pace : 1.0F;
    }
    movement.update(seconds, steered, paths);
    const Performer performer{body_type_, false,
                              movement.swims() ? creature_stance::swimming
                              : foe_           ? holds_bow_ ? creature_stance::fighting_with_bow
                                                            : creature_stance::fighting
                                               : creature_stance::at_ease};
    const auto does = [&](std::size_t number) {
        const auto* of_the_guard = guards_ ? step_of(guard_, number) : nullptr;
        return act(playback_, *animations_, *actions_, number, performer, now, 0.0F,
                   of_the_guard != nullptr ? of_the_guard->speed : 1.0F);
    };
    const auto next = dead() ? action::die : action_now();
    const auto landed_after = movement.landed_after();
    if (const auto started = std::exchange(starts_action_, std::nullopt)) {
        does(*started);
        until_idle_ = least_time_until_idle;
    }
    const auto reels = std::exchange(reels_, std::nullopt);
    if (reels) {
        does(*reels);
    }
    if (reels && *reels != action::wince) {
        action_.reset();
    } else if (!reels_on && (next != action_ || (landed_after && next == action::stand))) {
        const bool lands = landed_after && next == action::stand;
        const auto number = !lands ? next : *landed_after > hard_landing ? action::land_hard : action::land;
        if (!does(number)) {
            does(action::stand);
        }
        action_ = next;
        until_idle_ = least_time_until_idle;
    }
    const auto* base = playback_.find(model::Playback::Role::Base);
    if (next == action::stand && base != nullptr && base->number == creature_stance::at_ease) {
        until_idle_ -= seconds;
    }
    if (until_idle_ <= 0.0F) {
        does(next_idle());
        until_idle_ = least_time_until_idle +
                      static_cast<float>(random_below(random_, more_milliseconds_until_idle)) / 1000.0F;
    }
    simulation::update(playback_, *animations_, *actions_, performer, now);
}

level::Creature PartyMember::drawn() const {
    level::Creature creature;
    creature.body_type = body_type_;
    creature.position = movement.drawn_feet();
    creature.heading = std::fmod(movement.heading() + movement.body_turn() + heading_units_per_turn,
                                 heading_units_per_turn);
    return creature;
}

} // namespace odl::simulation
