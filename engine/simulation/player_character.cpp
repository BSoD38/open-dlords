#include "engine/simulation/player_character.h"

#include "engine/rules/casting.h"
#include "engine/rules/combat.h"
#include "engine/rules/inventory.h"
#include "engine/simulation/creature_animation.h"
#include "engine/simulation/walking.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace odl::simulation {

namespace {

namespace action = level::creature_action;

const model::AnimationSet no_animations;

constexpr float hard_landing = 2048.0F;
// An idle animation plays after two to four seconds of doing nothing.
constexpr float min_time_until_idle = 2.0F;
constexpr std::size_t more_milliseconds_until_idle = 2000;
// The idle actions, played in the order of a sequence. After a sequence, either of the two follows at random (1.5C
// `00490760`).
constexpr std::array<std::array<std::size_t, 4>, 2> idles{{{32, 37, 33, 39}, {38, 33, 32, 39}}};
// The game skips these two for a player with an empty hand.
constexpr bool needs_a_full_hand(std::size_t idle) {
    return idle == 37 || idle == 38;
}

constexpr std::int32_t seconds_between_breaths = 4;

std::int32_t breaths_in(float seconds) {
    constexpr float max_seconds = 3600.0F;
    return static_cast<std::int32_t>(std::min(seconds, max_seconds)) / seconds_between_breaths;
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

} // namespace

PlayerCharacter::PlayerCharacter(std::size_t body_type, const formats::Vec3& feet, float heading,
                                 const data::ActionTable& actions, std::uint8_t style)
    : movement(feet, heading, target_at(feet).body), body_type_(body_type), style_(style), actions_(&actions),
      animations_(&no_animations), until_idle_(min_time_until_idle) {}

std::set<std::uint8_t> PlayerCharacter::animations(std::uint8_t style) const {
    std::set<std::size_t> does{action::stand,
                               action::walk,
                               action::run,
                               action::step_right,
                               action::step_left,
                               action::step_back,
                               action::jump,
                               action::hop_left,
                               action::hop_right,
                               action::backflip,
                               action::roll_forward,
                               action::roll_left,
                               action::roll_right,
                               action::climb,
                               action::climb_a_ladder,
                               action::land,
                               action::strike,
                               action::swim,
                               action::wade,
                               action::land_hard,
                               action::fall,
                               action::stagger_medium,
                               action::stagger_light,
                               action::stagger_heavy,
                               action::die,
                               action::guard,
                               action::guard_to_the_right,
                               action::guard_to_the_left,
                               action::guard_back,
                               action::guard_forward,
                               action::use_item,
                               action::work_at_a_prop,
                               rules::action::frozen,
                               rules::action::coughing,
                               rules::action::paralysed,
                               rules::action::gets_up_from_paralysis,
                               rules::action::stunned,
                               rules::action::gets_up_from_stun,
                               rules::action::asleep};
    for (const auto& row : idles) {
        does.insert(row.begin(), row.end());
    }
    for (const bool steam_version : {false, true}) {
        does.merge(
            rules::attack_actions(rules::PlayerAttacker{.steam_version = steam_version, .weapon_stance = style}));
    }
    for (const bool thrown : {false, true}) {
        does.insert(rules::shot_of_a_player(thrown).action);
    }
    does.merge(rules::cast_actions_of_a_player());
    auto numbers = animations_of(does, body_type_, *actions_);
    numbers.insert({creature_stance::at_ease, creature_stance::fighting, creature_stance::fighting_with_bow,
                    creature_stance::swimming});
    return numbers;
}

void PlayerCharacter::start(const model::AnimationSet& animations, double now) {
    animations_ = &animations;
    if (!playback_.layers.empty()) {
        return;
    }
    const Performer at_ease{body_type_, mirrored_, creature_stance::at_ease, true};
    if (!std::exchange(stands_anew_, false) || !act(playback_, animations, *actions_, action::stand, at_ease, now)) {
        playback_.play(animations, creature_stance::at_ease, now);
    }
    action_ = action::stand;
}

void PlayerCharacter::dress_again(std::uint8_t style, bool mirrored) {
    playback_ = {};
    mirrored_ = mirrored;
    stands_anew_ = true;
    if (std::exchange(style_, style) == style) {
        return;
    }
    combo_state_ = 0;
    combo_state_if_held_ = 0;
    held_combo_state_.reset();
    swings_ = false;
    starts_action_.reset();
    coming_.clear();
    attack_sounds.clear();
}

std::size_t PlayerCharacter::next_idle() {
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

bool PlayerCharacter::on_its_feet() const {
    using Motion = PlayerMovement::Motion;
    switch (movement.motion()) {
    case Motion::Stands:
    case Motion::Walks:
    case Motion::Runs:
    case Motion::StepsBack:
    case Motion::StepsLeft:
    case Motion::StepsRight: return true;
    default: return false;
    }
}

float PlayerCharacter::rate_of_going(const Steering& steering) const {
    switch (movement.motion()) {
    case PlayerMovement::Motion::Runs: return steering.pace * (movement.goes_diagonally(steering) ? 1.215F : 1.35F);
    case PlayerMovement::Motion::StepsBack: return steering.pace * 1.65F;
    default: return steering.pace;
    }
}

// 1.5C `00442420`, Steam `0044ab40`: forward has priority. `back_before_sideways` decides between back and sideways.
std::optional<std::size_t> PlayerCharacter::step_behind_the_guard(const Steering& steering) const {
    const bool sideways = steering.left != steering.right;
    if (steering.forward != steering.back && (steering.forward || !sideways || guard_.back_before_sideways)) {
        return steering.forward ? action::guard_forward : action::guard_back;
    }
    if (sideways) {
        return steering.right ? action::guard_to_the_right : action::guard_to_the_left;
    }
    return std::nullopt;
}

std::size_t PlayerCharacter::action_now() const {
    using Motion = PlayerMovement::Motion;
    if (works_at_a_prop_) {
        return action::work_at_a_prop;
    }
    if (guards_) {
        // When the player still moves but no movement key is held, keep the step that matches the movement.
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
    const bool goes_aside = motion == Motion::StepsLeft || motion == Motion::StepsRight;
    // In the Steam release a player that goes to the side runs, with its body turned that way (`004af370`).
    const bool runs_aside = movement.is_steam_version() && goes_aside;
    if (movement.wades() && (motion == Motion::Walks || motion == Motion::Runs || runs_aside)) {
        return action::wade;
    }
    if (runs_aside) {
        return action::run;
    }
    switch (motion) {
    case Motion::Walks: return action::walk;
    case Motion::Runs: return action::run;
    case Motion::StepsBack: return action::step_back;
    case Motion::StepsLeft: return action::step_left;
    case Motion::StepsRight: return action::step_right;
    case Motion::Jumps: return action::jump;
    case Motion::HopsLeft: return action::hop_left;
    case Motion::HopsRight: return action::hop_right;
    case Motion::Backflips: return action::backflip;
    case Motion::RollsForward: return action::roll_forward;
    case Motion::RollsLeft: return action::roll_left;
    case Motion::RollsRight: return action::roll_right;
    case Motion::Climbs: return action::climb;
    case Motion::ClimbsALadder: return action::climb_a_ladder;
    case Motion::Falls: return action::fall;
    case Motion::Swims: return action::swim;
    case Motion::Stands: break;
    }
    return action::stand;
}

const data::StatusEffects& PlayerCharacter::status_effects() const {
    static const data::StatusEffects none;
    return character != nullptr ? character->status_effects : none;
}

int PlayerCharacter::lose(std::int32_t hit_points, const rules::CombatRules& combat_rules, bool from_a_big_body_type) {
    if (character == nullptr || dead()) {
        return 0;
    }
    const rules::StatusRules status_rules(combat_rules.is_steam_version());
    hit_points = status_rules.past_the_aura(character->status_effects, hit_points);
    if (hit_points <= 0) {
        return 0;
    }
    character->hit_points = std::max(character->hit_points - hit_points, 0);
    recently_damaged_for_ = combat_timeout;
    in_pain_ = true;
    if (dead()) {
        coming_.clear();
        attack_sounds.clear();
        casting_.stop();
        status_rules.die(character->status_effects);
        return hit_points;
    }
    status_rules.wake(character->status_effects);
    if (casting_.bears(hit_points, combat_rules.max_hit_points(*character)) || movement.stands_firm()) {
        until_steady_ = combat_rules.seconds_recently_hurt();
        return hit_points;
    }
    const bool recently_hurt =
        std::exchange(until_steady_, combat_rules.seconds_recently_hurt()) > 0.0F && !from_a_big_body_type;
    if (const auto reaction =
            combat_rules.stagger({hit_points, character->hit_points, combat_rules.max_hit_points(*character)},
                                 recently_hurt, body_type_, random_, iron_will(combat_rules))) {
        stagger(*reaction, combat_rules);
    }
    return hit_points;
}

void PlayerCharacter::land_after(float height, const rules::CombatRules& combat_rules) {
    if (lose(combat_rules.fall_damage(*character, height, random_), combat_rules) > 0 && !dead()) {
        stagger(combat_rules.stagger_of_a_fall(), combat_rules);
    }
}

void PlayerCharacter::take_poison_damage() {
    if (character != nullptr && !dead() && --character->hit_points == 0) {
        in_pain_ = true;
        break_off();
        rules::StatusRules(false).die(character->status_effects);
    }
}

// What a hold and death end.
void PlayerCharacter::break_off() {
    coming_.clear();
    attack_sounds.clear();
    casting_.stop();
    until_shot_.reset();
    combo_state_ = 0;
    combo_state_if_held_ = 0;
    held_combo_state_.reset();
    swings_ = false;
    guards_ = false;
    raises_guard_ = false;
}

std::int32_t PlayerCharacter::breath_spent() const {
    return character != nullptr ? breaths_in(character->under_water_for) * seconds_between_breaths : 0;
}

// 1.5C `00496ac0`, Steam `004ac530`.
PlayerCharacter::Breath PlayerCharacter::breathe(float seconds, bool under_water, std::int32_t max_breath) {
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
    return breath_spent() < max_breath ? Breath::Bubbles : Breath::Drowns;
}

void PlayerCharacter::feel(const rules::CombatRules& combat_rules) {
    if (character == nullptr || dead()) {
        return;
    }
    in_pain_ = true;
    if (casting_.is_steady() || movement.stands_firm()) {
        return;
    }
    if (const auto reaction = combat_rules.stagger({0, character->hit_points, combat_rules.max_hit_points(*character)},
                                                   false, body_type_, random_, iron_will(combat_rules))) {
        stagger(*reaction, combat_rules);
    }
}

// 1.5C `0041b760`: a light stagger only delays the next attack, and its animation plays over the current one.
void PlayerCharacter::stagger(const rules::Stagger& stagger, const rules::CombatRules& combat_rules) {
    using Severity = rules::Stagger::Severity;
    if (!combat_rules.is_steam_version()) {
        casting_.stop();
    }
    coming_.clear();
    attack_sounds.clear();
    combo_state_if_held_ = 0;
    swings_ = false;
    guards_ = false;
    raises_guard_ = false;
    if (stagger.severity == Severity::Light) {
        stagger_action_ = action::stagger_light;
        until_ready_ = std::max(until_ready_, stagger.seconds);
        return;
    }
    stagger_action_ = stagger.severity == Severity::Heavy ? action::stagger_heavy : action::stagger_medium;
    until_recovered_ = std::max(until_recovered_, stagger.seconds);
    combo_state_ = 0;
    hold_action_ = 0;
}

// 1.5C `00443af0` handles the click, and `0048ed70` decides who is able to attack.
bool PlayerCharacter::gets_ready_to_strike() {
    if (!can_act() || until_recovered_ > 0.0F || movement.stands_firm() ||
        movement.motion() == PlayerMovement::Motion::Swims || (guards_ && !guard_.while_held)) {
        return false;
    }
    guards_ = false;
    if (combo_state_ != 0 && until_swung_ <= 0.0F) {
        until_ready_ = 0.0F;
    }
    return until_ready_ <= 0.0F;
}

rules::Footing PlayerCharacter::footing() const {
    using Motion = PlayerMovement::Motion;
    switch (movement.motion()) {
    case Motion::StepsLeft:
    case Motion::HopsLeft: return rules::Footing::Left;
    case Motion::StepsRight:
    case Motion::HopsRight: return rules::Footing::Right;
    case Motion::StepsBack:
    case Motion::Backflips: return rules::Footing::Back;
    case Motion::Jumps: return rules::Footing::Jump;
    default: return rules::Footing::Ahead;
    }
}

// Combo timings: 1.5C `0049a4a0`. The Steam release takes no click while the time of a held button runs
// (`0044bd70`), and starts the move of a held button whatever is left of the attack delay (`0044be60`).
void PlayerCharacter::strike(float wait, float attack_speed, rules::PlayerAttacker who, const InArc& in_arc) {
    const bool held = who.combo_state != 0;
    if (combo_state_if_held_ != 0) {
        return;
    }
    if (held && until_recovered_ <= 0.0F) {
        until_ready_ = 0.0F;
    }
    if (!gets_ready_to_strike()) {
        return;
    }
    who.weapon_stance = style_;
    who.combo_state = held ? who.combo_state : combo_state_;
    who.footing = footing();
    const auto move =
        rules::next_move(who, [this](std::size_t below) { return random_below(random_, below); });
    if (move.action) {
        starts_action_ = Start{*move.action};
    }
    swings_ = true;
    combo_state_ = move.combo_state;
    combo_state_if_held_ = move.combo_state_if_held;
    until_held_ = move.held_for;
    until_swung_ = move.takes / attack_speed;
    until_combo_ends_ = move.window;
    until_free_ = move.busy;
    until_ready_ = std::max({wait, until_swung_, until_free_});
    attack_sounds.start(rules::sounds_of(move, body_type_, status_effects().enchantment.spell != 0), attack_speed);
    for (const auto& hit : move.hits) {
        PlayerLanding landing{move.bonus, move.style, hit.second, move.pushes_less(hit)};
        if (!hit.sweep) {
            coming_.push_back({hit.after / attack_speed, landing});
        } else if (in_arc) {
            for (const auto& reached : in_arc(*hit.sweep)) {
                landing.swept = reached.number;
                coming_.push_back({(hit.after + reached.along * hit.sweep->seconds) / attack_speed, landing});
            }
        }
    }
}

std::optional<PlayerLanding> PlayerCharacter::take_hit() {
    if (landed_.empty()) {
        return std::nullopt;
    }
    const auto landing = landed_.front();
    landed_.erase(landed_.begin());
    return landing;
}

int PlayerCharacter::iron_will(const rules::CombatRules& combat_rules) const {
    return rules::skill_of(*character, combat_rules.skills().iron_will);
}

// 1.5C `0042a640`, Steam `004363b0`.
void PlayerCharacter::strike_at(std::uint32_t prop) {
    constexpr float takes = 0.5F;
    constexpr float swings_after = 0.25F;
    constexpr float lands_after = 0.35F;
    if (!gets_ready_to_strike()) {
        return;
    }
    starts_action_ = Start{action::strike};
    swings_ = false;
    combo_state_ = 0;
    until_ready_ = takes;
    coming_.push_back({lands_after, {.prop = prop}});
    attack_sounds.start({{rules::AttackSound::Of::Swing, swings_after}});
}

// A stagger does not stop a missile that is about to leave, as for a creature.
bool PlayerCharacter::shoot(const rules::Shot& shot, float wait) {
    if (!gets_ready_to_strike()) {
        return false;
    }
    starts_action_ = Start{shot.action};
    swings_ = false;
    combo_state_ = 0;
    until_ready_ = std::max(wait, shot.leaves);
    until_shot_ = shot.leaves;
    attack_sounds.start(rules::sounds_of(shot));
    return true;
}

void PlayerCharacter::use_item(float seconds) {
    starts_action_ = Start{action::use_item};
    swings_ = false;
    guards_ = false;
    combo_state_ = 0;
    until_ready_ = seconds;
}

void PlayerCharacter::cast(const rules::Cast& cast) {
    if (cast.action) {
        starts_action_ = Start{*cast.action, cast.rate};
    }
    swings_ = false;
    guards_ = false;
    combo_state_ = 0;
    until_ready_ = cast.ready_after;
    until_free_ = cast.busy;
    casting_.begin(cast);
}

void PlayerCharacter::hold_guard(bool held, const rules::Guard& rules) {
    guard_ = rules;
    raises_guard_ = held && (raises_guard_ || rules.while_held || !held_guard_);
    guards_ = guards_ && held;
    held_guard_ = held;
}

void PlayerCharacter::update(float seconds, double now, const Steering& steering, const Paths& paths) {
    crushing.update(seconds);
    attack_sounds.pass_time(seconds);
    until_steady_ -= seconds;
    until_recovered_ -= seconds;
    until_ready_ -= seconds;
    until_free_ -= seconds;
    until_out_of_combat_ -= seconds;
    recently_damaged_for_ -= seconds;
    casting_.update(seconds);
    if (until_swung_ > 0.0F) {
        until_swung_ -= seconds;
    } else if (combo_state_ != 0 && (until_combo_ends_ -= seconds) <= 0.0F) {
        combo_state_ = 0;
    }
    if (combo_state_if_held_ != 0 && (until_held_ -= seconds) <= 0.0F) {
        held_combo_state_ = steering.holds_strike ? std::optional(combo_state_if_held_) : std::nullopt;
        combo_state_if_held_ = 0;
    }
    std::erase_if(coming_, [&](Coming& coming) {
        if ((coming.after -= seconds) > 0.0F) {
            return false;
        }
        landed_.push_back(coming.landing);
        if (movement.motion() == PlayerMovement::Motion::Jumps) {
            landed_.back().bonus.damage_bonus_percent += rules::damage_bonus_of_a_jump;
        }
        return true;
    });
    if (until_shot_ && (*until_shot_ -= seconds) <= 0.0F) {
        until_shot_.reset();
        shot_leaves_ = !dead();
    }
    const auto& statuses = status_effects();
    const bool was_held = std::exchange(held_, !dead() && !rules::can_walk(statuses));
    const bool held_anew = std::exchange(held_for_, statuses.rooted) < statuses.rooted;
    std::optional<std::uint16_t> gets_up;
    if (held_ && (!was_held || held_anew)) {
        break_off();
        hold_action_ = statuses.hold_action;
        stagger_action_ = hold_action_ != 0 ? hold_action_ : action::stand;
    } else if (held_ && (gets_up = rules::getting_up(hold_action_, statuses.rooted))) {
        hold_action_ = 0;
        stagger_action_ = *gets_up;
    }
    if (!dead() && (statuses.has(data::Condition::Frozen) || statuses.has(data::Condition::InVines))) {
        playback_.wait(seconds);
    }
    const bool is_staggered = (until_recovered_ > 0.0F || held_) && !dead();
    works_at_a_prop_ = works_at_a_prop_ && !dead() && !is_staggered;
    // 1.5C `00424d70` raises the guard. The game calls it only once the player can act (`0048ed70`), and only for a
    // press on the ground (`00443a40`). `00497f80` lowers the guard when its time is over.
    const bool was_up = guards_;
    const bool can_raise = raises_guard_ && can_act() && on_its_feet() && until_ready_ <= 0.0F;
    guards_ = !dead() && !is_staggered && !movement.swims() && !movement.is_on_a_ladder() && (guards_ || can_raise);
    raises_guard_ = raises_guard_ && !guards_;
    if (guards_ && !was_up) {
        until_guard_falls_ =
            guard_.seconds + guard_.more_seconds * static_cast<float>(random_below(random_, 1000)) / 1000.0F;
    } else if (guards_ && guard_.seconds > 0.0F && (until_guard_falls_ -= seconds) <= 0.0F) {
        guards_ = false;
    }
    auto steered = dead() || is_staggered || works_at_a_prop_ ? Steering{} : steering;
    // 1.5C `00442420`: a move that roots the player stops its walk and leaves it free to turn.
    if (until_free_ > 0.0F) {
        steered.forward = steered.back = steered.left = steered.right = steered.jumps = false;
        steered.rolls.reset();
    }
    const rules::Guard::Step* step = nullptr;
    if (guards_) {
        guard_step_ = step_behind_the_guard(steered);
        step = guard_step_ ? step_of(guard_, *guard_step_) : nullptr;
        steered.runs = false;
        if (!guard_.while_held) {
            steered.jumps = false;
            steered.rolls.reset();
        }
        steered.pace *= step != nullptr ? step->pace : 1.0F;
    }
    // A stagger does not stop it on a ladder, and a hold keeps it where it is.
    const bool is_on_a_ladder = movement.is_on_a_ladder();
    if (dead() || (is_staggered && !is_on_a_ladder) || works_at_a_prop_) {
        movement.break_off();
    }
    const auto was = movement.motion();
    movement.update(held_ && is_on_a_ladder ? 0.0F : seconds, steered, paths);
    const Performer performer{body_type_, mirrored_,
                              movement.swims() ? creature_stance::swimming
                              : foe_           ? holds_bow_ ? creature_stance::fighting_with_bow
                                                            : creature_stance::fighting
                                               : creature_stance::at_ease,
                              true};
    const auto does = [&](std::size_t number, float rate = 1.0F) {
        const auto* of_the_guard = guards_ ? step_of(guard_, number) : nullptr;
        return act(playback_, *animations_, *actions_, number, performer, now, 0.0F,
                   of_the_guard != nullptr ? of_the_guard->speed : rate);
    };
    const auto next = dead() ? action::die : action_now();
    const auto landed_after = movement.landed_after();
    if (const auto started = std::exchange(starts_action_, std::nullopt)) {
        does(started->action, started->rate);
        until_idle_ = min_time_until_idle;
    }
    const auto stagger_action = std::exchange(stagger_action_, std::nullopt);
    const bool shows_it = stagger_action && does(*stagger_action);
    if (stagger_action && *stagger_action != action::stagger_light) {
        // Getting up ends in standing by itself.
        action_ = gets_up && shows_it ? std::optional(action::stand) : std::nullopt;
    } else if (!is_staggered && (next != action_ || (landed_after && next == action::stand))) {
        // A climb ends in standing by itself.
        const bool climbed = was == PlayerMovement::Motion::Climbs && next == action::stand;
        const bool hopped = was == PlayerMovement::Motion::HopsLeft || was == PlayerMovement::Motion::HopsRight;
        const bool lands = landed_after && next == action::stand && !hopped;
        const auto number = !lands ? next : *landed_after > hard_landing ? action::land_hard : action::land;
        if (!climbed && !does(number)) {
            does(action::stand);
        }
        action_ = next;
        until_idle_ = min_time_until_idle;
    }
    if (movement.is_steam_version() && action_ == next && on_its_feet() && !guards_ && next != action::stand) {
        playback_.set_speed(model::Playback::Role::Base, rate_of_going(steered), now);
    }
    const bool is_ill = !dead() && statuses.has(data::Condition::Ill);
    const bool coughs = playback_.find(model::Playback::Role::OverlayLoop) != nullptr;
    if (is_ill && !coughs) {
        does(rules::action::coughing);
        until_idle_ = min_time_until_idle;
    } else if (!is_ill && coughs) {
        playback_.let_go(now, ease_of_letting_go);
    }
    const auto* base = playback_.find(model::Playback::Role::Base);
    if (next == action::stand && base != nullptr && base->number == creature_stance::at_ease) {
        until_idle_ -= seconds;
    }
    if (until_idle_ <= 0.0F) {
        does(next_idle());
        until_idle_ =
            min_time_until_idle + static_cast<float>(random_below(random_, more_milliseconds_until_idle)) / 1000.0F;
    }
    simulation::update(playback_, *animations_, *actions_, performer, now);
}

// 1.5C `0048ffa0`.
std::optional<std::string_view> PlayerCharacter::holds_on_with() const {
    const auto climb = movement.climb();
    if (!climb) {
        return std::nullopt;
    }
    return climb->seconds < 1.2F ? "Bip01 L Hand" : climb->seconds < 1.4F ? "Bip01 R Calf" : "Bip01 L Toe0";
}

level::Creature PlayerCharacter::drawn() const {
    level::Creature creature;
    creature.body_type = body_type_;
    creature.mirrored = mirrored_;
    // The tilt turns the body about its feet. Moving it back and up keeps its head in place (1.5C `00490760`).
    const float moved = movement.body().height * movement.tilt() / 256.0F;
    creature.position = movement.drawn_feet() - direction_of(movement.heading()) * moved;
    creature.position.y += std::abs(moved);
    if (const auto climb = movement.climb()) {
        creature.position = climb->stands;
    }
    creature.pitch = movement.tilt();
    creature.heading = std::fmod(movement.heading() + movement.body_turn() + heading_units_per_turn,
                                 heading_units_per_turn);
    return creature;
}

} // namespace odl::simulation
