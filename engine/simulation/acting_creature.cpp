#include "engine/simulation/acting_creature.h"

#include "engine/simulation/collision.h"
#include "engine/simulation/creature_animation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <tuple>

namespace odl::simulation {

namespace {

using formats::MonsterRecord;
using formats::Vec3;

constexpr float time_between_choices = 1.0F;
// The delay before it searches for a path to its target again, after it found none.
constexpr float time_between_tries = 0.5F;
// A wandering creature picks its next destination when it is this close to the current one.
constexpr float arrival_distance = 1024.0F;
constexpr float time_to_stand = 0.25F;
// World units a second.
constexpr float climbing_speed = 2048.0F;

// Flying (1.5C `00497f80`, Steam `004b1470`). Speeds are in world units a second.
constexpr float usual_flying_height = 1536.0F;
constexpr float time_between_flight_rolls = 15.0F;
constexpr float max_landing_height = 1024.0F;
constexpr float rising_speed_in_flight = 2048.0F;
constexpr float sinking_speed_in_flight = 1024.0F;
constexpr float max_step_height_in_flight = 64.0F;
// What flies or swims goes for a point this far under the top of its target.
constexpr float top_margin = 128.0F;
// The fall of a body that is still being pushed: see `fall_drop`.
constexpr float push_drop = 2048.0F;
constexpr float world_limit = 65536.0F;

// Swimming (1.5C `0048f570` and `005419f0`, Steam `004a99b0` and `00575b10`). It swims once this share of its height is
// under water, and stays at the surface with a little more than that under.
constexpr float swim_depth_share = 0.75F;
constexpr float surface_submersion = 0.8F;
constexpr float sinking_speed_in_water = 500.0F;
constexpr float rising_speed_in_water = 1500.0F;
constexpr float rider_rising_speed = 2000.0F;
constexpr float swimmer_slack = 128.0F;

// The body types that stay on top of the water: the naga queen and the slimes.
std::optional<float> riding_depth_of(std::size_t body_type) {
    switch (body_type) {
    case 37: return 256.0F;
    case 29:
    case 50: return 4.0F;
    default: return std::nullopt;
    }
}

// Sight (1.5C `004957e0`). Angles are in units of angle to either side.
constexpr float time_between_looks = 0.1F;
constexpr std::uint32_t look_groups = 8;
constexpr float max_sight_distance = 49152.0F;
constexpr float half_view_arc = 288.0F;
// That of a creature on the side of the player (1.5C `00494f20`).
constexpr float ally_half_view_arc = 416.0F;
constexpr float rear_notice_range = 4096.0F;
// When it finds no path, it gives up a target that is farther away than this and that it no longer notices.
constexpr float max_waiting_distance = 24576.0F;

// It starts to run when its target is `run_distance` away or farther, and walks again when nearer than `walk_distance`.
constexpr float run_distance = 4096.0F;
constexpr float walk_distance = 1536.0F;
constexpr float time_between_runs = 4.0F;
// It stays this far from the one that it follows, the radii of the two aside, and runs after that one from
// `chase_run_distance` (1.5C `00495e70`, `00497f80`).
constexpr float follow_gap = 1536.0F;
constexpr float chase_run_distance = 6144.0F;
constexpr std::size_t borloth = 73;
constexpr float borloth_run_pace = 3.0F;
// A thief reaches for gold that is within `theft_reach` world units, and its hand gets there after
// `theft_seconds`, that of body type 22 sooner. It then waits half a second longer than after an attack (1.5C
// `0042ac30`).
constexpr float theft_reach = 1664.0F;
constexpr float theft_seconds = 0.75F;
constexpr float quick_theft_seconds = 0.4F;
constexpr float swing_to_theft_seconds = 0.1F;
constexpr std::size_t quick_thief_body_type = 22;
constexpr float extra_wait_after_theft = 0.5F;
// It runs off for `flee_seconds`, at first to a place `flee_start_distance` behind it. One without a script, or
// with the script `vanishing_script`, is gone once the player is `vanish_distance` away (1.5C `0042ad90`,
// `004965c0`).
constexpr float flee_seconds = 60.0F;
constexpr float flee_start_distance = 480.0F;
constexpr float vanish_distance = 8192.0F;
constexpr std::int32_t vanishing_script = 157;
constexpr std::size_t one_weapon_leap_body_type = 16;
// A creature that never runs uses the combat walk only when its target is nearer than this, or for a big body type
// twice this.
constexpr float combat_walk_range = 4096.0F;
constexpr std::array<std::size_t, 14> big_body_types{8, 16, 25, 35, 36, 40, 44, 63, 69, 72, 73, 74, 79, 83};

// How close it approaches (1.5C `0053ae90`, and `0049a0b6` for one that only wants to talk).
constexpr float min_radius = 512.0F;
constexpr float talking_distance = 2560.0F;
constexpr float adjacent_distance = 64.0F;

// It chooses its next action in a fight only while its target is within this angle to either side (1.5C `00492010`).
constexpr float choice_half_arc = 192.0F;
// A melee weapon counts as usable from this much nearer than the distance it attacks from (1.5C `0053afd0`).
constexpr float choice_hit_depth = 960.0F;
// A shot is aimed from and at this share of a body's height, and nothing may be this near its line.
constexpr float aim_height_share = 0.75F;
constexpr float clear_shot_width = 384.0F;
// Steps aside and back (1.5C `00429b80`, `00493bf0` and `00497f80`).
constexpr float time_between_steps = 0.5F;
constexpr float step_delay_after_retreat = 0.25F;
constexpr float step_length = 1024.0F;
constexpr float step_end_distance = 64.0F;
constexpr float pace_aside = 1.25F;
constexpr float stand_seconds_after_step_back = 0.5F;
// Beyond this distance a creature that holds back closes in on its target again.
constexpr float max_hold_back_distance = 6000.0F;
constexpr std::size_t relentless_body_type = 9;
constexpr float shield_decision_interval = 0.5F;
constexpr float seconds_after_guard = 0.2F;

// A hiding creature has its head this far under the ground. It rises at this speed, in world units per second.
constexpr float hiding_depth = 512.0F;
constexpr float rising_speed = 768.0F;
constexpr float emerge_seconds = 1.0F;
constexpr float step_hearing_range = 4096.0F;
constexpr float overworld_step_hearing_range = 8192.0F;
constexpr float recovery_seconds = 0.1F;
// How long a corpse stays (1.5C `0041ba50`).
constexpr float time_to_lie = 5.0F;
// Scripts that the game's code treats specially (1.5C `00449fb0`). After the NPC gets up, the mimic script makes it
// roam at once, and the other script makes it stay where it is.
constexpr std::int32_t script_of_mimics = 139;
constexpr std::int32_t staying_script = 93;

Medium medium_of(const MonsterRecord& kind) {
    if ((kind.flags & MonsterRecord::Amphibious) != 0) {
        return Medium::Both;
    }
    return (kind.flags & MonsterRecord::Swims) != 0 ? Medium::Water : Medium::Land;
}

} // namespace

ActingCreature::ActingCreature(const level::Creature& creature, const MonsterRecord& kind, float radius,
                               std::optional<NpcScript> script)
    : script_(std::move(script)), body_height_(height_of(kind)),
      record_radius_(kind.radius > 0 ? static_cast<float>(kind.radius) : min_radius), reach_(creature.reach),
      melee_reach_(creature.reach), can_run_((kind.flags & MonsterRecord::NeverRuns) == 0),
      long_combat_walk_(std::ranges::find(big_body_types, creature.body_type) != big_body_types.end()),
      never_holds_back_(creature.body_type == relentless_body_type),
      hunts_((kind.flags & MonsterRecord::Hunts) != 0), bystander_((kind.flags & MonsterRecord::Bystander) != 0),
      hides_(creature.hides), wakes_on_approach_(creature.wakes_on_approach),
      depth_(creature.hides ? body_height_ + hiding_depth : 0.0F), medium_(medium_of(kind)),
      walks_and_flies_((kind.flags & MonsterRecord::LandsAndFlies) != 0),
      flies_((kind.flags & MonsterRecord::StartsAirborne) != 0), fly_chance_(kind.chances.fly),
      flying_height_(kind.flying_height > 0 ? static_cast<float>(kind.flying_height) : usual_flying_height),
      flight_roll_timer_(time_between_flight_rolls), riding_depth_(riding_depth_of(creature.body_type)),
      look_timer_(time_between_looks * static_cast<float>(creature.number % look_groups) / look_groups),
      doing_(creature.action) {
    behaviour_.mode = creature.dormant ? Behaviour::dormant : Behaviour::roaming;
    behaviour_.provoked = !script_;
    walk_.position = creature.position;
    height_ = creature.position.y;
    walk_.heading = creature.heading;
    walk_.speed = speed_ = static_cast<float>(kind.speed);
    walk_.radius = radius;
    walk_.body = body_of(kind);
    auto solid = kind;
    solid.flags &= ~std::uint32_t{MonsterRecord::Passable};
    solid_body_ = body_of(solid);
    walk_.number = creature.number;
    walk_.turn_rate = turn_rate_of(creature.body_type);
    if (riding_depth_) {
        walk_.own_depth = *riding_depth_ / 2.0F;
    }
    if (creature.body_type == borloth) {
        walk_.run_pace = borloth_run_pace;
    }
}

void ActingCreature::start(std::size_t action, float rate) {
    if (action != level::creature_action::stand || doing_ != action) {
        doing_ = action;
        action_ = action;
        action_rate_ = rate;
    }
}

data::CreatureState ActingCreature::state() const {
    data::CreatureState state;
    state.position = walk_.position;
    state.heading = walk_.heading;
    state.action = gait_ || fights() || held_ ? level::creature_action::stand : doing_;
    if (corpse_timer_) {
        state.corpse_seconds = std::max(*corpse_timer_, 0.0F);
    }
    state.hides = hides_;
    state.cannot_be_hurt = cannot_be_hurt_;
    if (walks_and_flies_) {
        state.flies = flies_;
    }
    state.behaviour = behaviour_;
    if (script_) {
        state.script = script_->state();
    }
    if (status_effects != data::StatusEffects{}) {
        state.status_effects = status_effects;
    }
    return state;
}

void ActingCreature::resume(const data::CreatureState& was) {
    set_position(was.position);
    walk_.heading = was.heading;
    corpse_timer_ = was.corpse_seconds;
    hides_ = was.hides;
    cannot_be_hurt_ = was.cannot_be_hurt;
    flies_ = was.flies.value_or(flies_);
    depth_ = hides_ ? depth_ : 0.0F;
    behaviour_ = was.behaviour;
    status_effects = was.status_effects.value_or(data::StatusEffects{});
    if (script_ && was.script) {
        script_->resume(*was.script);
    }
    if (dead()) {
        doing_ = level::creature_action::die;
    } else if (was.action != doing_) {
        start(was.action);
    }
}

void ActingCreature::wake() {
    if (behaviour_.mode != Behaviour::dormant) {
        return;
    }
    hides_ = false;
    behaviour_.mode = depth_ > 0.0F ? Behaviour::waking : Behaviour::roaming;
    behaviour_.is_stationary = false;
    behaviour_.has_target = !behaviour_.ally && !behaviour_.target;
}

void ActingCreature::set_can_be_hurt(bool can) {
    if (script_) {
        script_->set_can_be_hurt(can);
    } else {
        cannot_be_hurt_ = !can;
    }
}

void ActingCreature::arrive(float seconds) {
    hides_ = false;
    behaviour_.mode = Behaviour::waking;
    wake_timer_ = seconds;
}

void ActingCreature::side_with_player(bool ally) {
    behaviour_.ally = ally;
    drop_target();
}

void ActingCreature::set_target(std::uint32_t whom) {
    behaviour_.has_target = whom == level::player_number;
    behaviour_.target = behaviour_.has_target ? std::nullopt : std::optional(whom);
}

void ActingCreature::drop_target() {
    behaviour_.has_target = false;
    behaviour_.target.reset();
}

void ActingCreature::die() {
    corpse_timer_ = time_to_lie;
    guard_timer_ = 0.0F;
    coming_.clear();
    attack_sounds.clear();
    landed_.clear();
    theft_timer_.reset();
    reload_timer_.reset();
    fire_timer_.reset();
    casting_.stop();
    step_.reset();
    combo_state_ = 0;
    drop_target();
    walk_.stay();
    gait_.reset();
    start(level::creature_action::die);
}

bool ActingCreature::is_waiting_for_conversation(const std::optional<Target>& player) const {
    return player && player->talks && (!script_ || script_->must_stand_in_conversation());
}

bool ActingCreature::is_ready() const {
    return !dead() && !gone() && !hidden() && behaviour_.mode == Behaviour::roaming && dares_ &&
           rules::can_act(status_effects) && ready_timer_ <= 0.0F && busy_timer_ <= 0.0F && recovery_timer_ <= 0.0F &&
           combo_state_ == 0 && !guards() && !airborne_seconds_ && !casting_.under_way() && !casting_.is_steady();
}

bool ActingCreature::is_ready_for(const Target& target) const {
    const float aside = heading_towards(walk_.position, target.feet) - walk_.heading;
    return fights() && is_ready() && watched_creature_ == target.number && in_sight_ &&
           std::abs(std::remainder(aside, heading_units_per_turn)) < choice_half_arc;
}

void ActingCreature::cast(const rules::Cast& cast) {
    casting_.begin(cast);
    ready_timer_ = cast.ready_after;
    busy_timer_ = cast.busy;
    is_holding_back_ = !never_holds_back_;
    step_.reset();
    choice_timer_ = 0.0F;
    walk_.stay();
    gait_.reset();
    start(cast.action.value_or(level::creature_action::stand), cast.rate);
}

// 1.5C `0041d8d0`, Steam `00428d80`.
void ActingCreature::stand_held() {
    casting_.stop();
    coming_.clear();
    attack_sounds.clear();
    theft_timer_.reset();
    fire_timer_.reset();
    guard_timer_ = 0.0F;
    combo_state_ = 0;
    step_.reset();
    walk_.stay();
    gait_.reset();
    start(status_effects.hold_action != 0 ? status_effects.hold_action : level::creature_action::stand);
}

void ActingCreature::counter() {
    if (dead()) {
        return;
    }
    // An attack in progress still hits.
    ready_timer_ = 0.0F;
    for (const auto& coming : coming_) {
        ready_timer_ = std::max(ready_timer_, coming.after);
    }
    busy_timer_ = std::min(busy_timer_, ready_timer_);
    shield_timer_ = seconds_after_guard;
    if (guards()) {
        guard_timer_ = 0.0F;
        start(level::creature_action::stand);
    }
}

void ActingCreature::stagger(float seconds, rules::Stagger::Severity severity) {
    using Severity = rules::Stagger::Severity;
    guard_timer_ = 0.0F;
    shield_timer_ = seconds_after_guard;
    recovery_timer_ = std::max(recovery_timer_, seconds);
    coming_.clear();
    attack_sounds.clear();
    theft_timer_.reset();
    busy_timer_ = 0.0F;
    if (severity != Severity::Light) {
        combo_state_ = 0;
    }
    step_.reset();
    step_timer_ = 0.0F;
    stand_timer_ = 0.0F;
    is_stepping_back_ = false;
    gait_.reset();
    start(severity == Severity::Knockdown ? level::creature_action::fall_down : level::creature_action::stagger_medium);
}

std::optional<Landing> ActingCreature::take_hit() {
    if (landed_.empty()) {
        return std::nullopt;
    }
    const auto landing = landed_.front();
    landed_.erase(landed_.begin());
    return landing;
}

void ActingCreature::set_position(const Vec3& feet) {
    walk_.position = feet;
    height_ = feet.y;
    unsettled_ = true;
}

void ActingCreature::send_to(const data::ScriptState::Destination& where) {
    behaviour_.mode = Behaviour::roaming;
    behaviour_.is_stationary = false;
    if (script_) {
        script_->send_to(where);
    }
}

void ActingCreature::stand_by() {
    behaviour_ = {.mode = Behaviour::stays, .is_stationary = true, .ignores = true};
    if (script_) {
        script_->send_to(std::nullopt);
    }
}

void ActingCreature::set_free() {
    behaviour_ = {.provoked = true};
    if (script_) {
        script_->send_to(std::nullopt);
    }
}

bool ActingCreature::speak() {
    if (dead()) {
        return false;
    }
    const float player_gap = player_seen_.distance - std::max(record_radius_ - min_radius, 0.0F);
    return script_ && script_->speak({player_gap, player_seen_.in_sight});
}

void ActingCreature::finish(std::size_t action) {
    if (action != level::creature_action::get_up || behaviour_.mode != Behaviour::dormant || !script_) {
        return;
    }
    switch (script_->number()) {
    case script_of_mimics:
        behaviour_.mode = Behaviour::roaming;
        behaviour_.is_stationary = false;
        break;
    case staying_script: behaviour_.mode = Behaviour::stays; break;
    default:
        behaviour_.mode = Behaviour::waking;
        wake_timer_ = recovery_seconds;
        break;
    }
}

float ActingCreature::away_from(const Target& somebody) const {
    return length(somebody.middle() - Vec3{walk_.position.x, height_ + body_height_ / 2.0F, walk_.position.z});
}

ActingCreature::Seen ActingCreature::look_at(const Target& somebody, const Paths& paths,
                                             std::optional<bool> known_in_sight) const {
    const Vec3 feet{walk_.position.x, height_, walk_.position.z};
    const float distance = away_from(somebody);
    const float aside = heading_towards(feet, somebody.feet) - walk_.heading;
    return {distance,
            known_in_sight
                ? *known_in_sight
                : distance <= max_sight_distance && paths.sees(feet, body_height_, somebody.feet, somebody.body.height),
            std::abs(std::remainder(aside, heading_units_per_turn)) <
                (behaviour_.ally ? ally_half_view_arc : half_view_arc)};
}

void ActingCreature::look(float seconds, const Surroundings& around) {
    look_timer_ -= seconds;
    const bool looks = look_timer_ <= 0.0F;
    if (looks) {
        look_timer_ = time_between_looks;
    }
    const auto known = [looks](bool before) { return looks ? std::nullopt : std::optional(before); };
    // A clear line to somebody else tells nothing about this one.
    const bool in_sight = in_sight_ && around.target && watched_creature_ == around.target->number;
    const auto seen = around.target ? look_at(*around.target, around.paths, known(in_sight)) : Seen{};
    distance_ = seen.distance;
    in_sight_ = seen.in_sight;
    in_front_ = seen.in_front;
    watched_creature_ = around.target ? std::optional(around.target->number) : std::nullopt;
    if (!around.target) {
        behaviour_.has_target = false;
    }
    if (!around.untargeted_player) {
        player_seen_ = seen;
    } else if (script_) {
        player_seen_ = look_at(*around.untargeted_player, around.paths, known(player_seen_.in_sight));
    }
}

bool ActingCreature::notices(const Seen& seen) {
    return seen.in_sight && (seen.in_front || seen.distance < rear_notice_range);
}

std::optional<float> ActingCreature::notices(const Target& somebody, float within, const Paths& paths) const {
    // The clear line is asked for last, as it costs the most.
    const auto seen = look_at(somebody, paths, true);
    return seen.distance < within && notices(seen) && look_at(somebody, paths, std::nullopt).in_sight
               ? std::optional(seen.distance)
               : std::nullopt;
}

std::optional<Vec3> ActingCreature::destination(const Surroundings& around) const {
    const auto& destination = script_ ? script_->orders().destination : std::nullopt;
    if (!destination || destination->level != around.level) {
        return std::nullopt;
    }
    if (!destination->waypoint) {
        return destination->position;
    }
    const auto waypoint = around.paths.with_id(*destination->waypoint);
    return waypoint ? std::optional(around.paths.position(*waypoint)) : std::nullopt;
}

void ActingCreature::follow_script(float seconds, const Surroundings& around, const std::optional<Vec3>& sent_to) {
    const bool sent_away = script_->orders().destination && !sent_to;
    const auto at_destination = [&](float range) {
        return !sent_away && (sent_to ? walk_.distance_to(*sent_to) : walk_.left_to_go()) <= range;
    };
    const auto& player = around.player();
    const auto player_in_script =
        player ? std::optional(NpcScript::Player{player_seen_.distance, player_seen_.in_sight, notices(player_seen_),
                                                 player->character, player->in_combat})
               : std::nullopt;
    const auto sees = [&](const Fellow& other) {
        return around.paths.sees(position(), body_height_, other.feet, other.height);
    };
    script_->update(seconds, {behaviour_, around.flags, around.random, at_destination, player_in_script, around.others,
                              walk_.number, sees, around.level});
    flies_ = script_->take_flight().value_or(flies_);
    walk_.heading = script_->take_heading().value_or(walk_.heading);
    // 1.5C `004caed0`: the flag 0x20 of the object, which the record of a monster sets too (`0047dff0`).
    if (const auto collides = script_->orders().collides) {
        walk_.body = *collides ? solid_body_ : Body{};
    }
    if (!gait_) {
        if (const auto asked = script_->take_action()) {
            start(*asked);
        }
    }
}

void ActingCreature::recover(float seconds, const Surroundings& around) {
    const float hearing_range =
        around.level == overworld_level ? overworld_step_hearing_range : step_hearing_range;
    const auto& player = around.player();
    if (behaviour_.mode == Behaviour::dormant && wakes_on_approach_ && player &&
        walk_.distance_to(player->feet) <= hearing_range) {
        wake();
        wake_timer_ = emerge_seconds;
    }
    if (behaviour_.mode != Behaviour::waking) {
        return;
    }
    wake_timer_ -= around.held ? 0.0F : seconds;
    depth_ = std::max(depth_ - rising_speed * seconds, 0.0F);
    if (wake_timer_ <= 0.0F && depth_ <= 0.0F) {
        behaviour_.mode = behaviour_.is_stationary ? Behaviour::stays : Behaviour::roaming;
    }
}

bool ActingCreature::is_near_enough(const Target& target) const {
    const float away = walk_.distance_to(target.feet);
    if (!behaviour_.provoked) {
        return away < talking_distance;
    }
    if (!in_sight_) {
        return false;
    }
    return can_reach(target, reach_, hit_depth_);
}

Vec3 ActingCreature::point_of(const Target& target) const {
    return walk_.floats ? target.feet + Vec3{0.0F, target.body.height - top_margin, 0.0F} : target.eyes();
}

bool ActingCreature::can_reach(const Target& target, float reach, float through) const {
    const float away = walk_.distance_to(target.feet);
    const bool is_same_height =
        height_ - reach <= target.feet.y + target.body.height && target.feet.y <= height_ + body_height_ + reach;
    const float strike_range =
        std::max(record_radius_, min_radius) + std::max(target.record_radius, min_radius) + reach - through;
    return (is_same_height && away < strike_range) ||
           away <= walk_.body.radius + target.body.radius + adjacent_distance;
}

bool ActingCreature::is_within(const Target& target, float reach) const {
    reach += std::max(record_radius_ - min_radius, 0.0F);
    const bool is_same_height =
        height_ - reach <= target.feet.y + target.body.height && target.feet.y <= height_ + body_height_ + reach;
    return is_same_height && walk_.distance_to(target.feet) - target.record_radius <= reach;
}

bool ActingCreature::reaches(const Target& target, float more_reach) const {
    const float aside =
        std::remainder(heading_towards(walk_.position, target.feet) - walk_.heading, heading_units_per_turn);
    return in_sight_ && std::abs(aside) < attack_half_arc && is_within(target, reach_ + more_reach);
}

float ActingCreature::reach_with(bool second) const {
    return second && melee_attack_ && melee_attack_->second ? melee_attack_->second->reach : reach_;
}

std::optional<float> ActingCreature::hit_score_on(const Target& struck, float more_reach, bool second,
                                                  const Paths& paths) const {
    const float aside = std::abs(
        std::remainder(heading_towards(walk_.position, struck.feet) - walk_.heading, heading_units_per_turn));
    if (aside >= attack_half_arc || !is_within(struck, reach_with(second) + more_reach) ||
        !(watched_creature_ == struck.number ? in_sight_ : look_at(struck, paths, std::nullopt).in_sight)) {
        return std::nullopt;
    }
    return 2.0F * aside + walk_.distance_to(struck.feet) - struck.record_radius;
}

void ActingCreature::attack(const Target& target, const Surroundings& around) {
    auto& random = around.random;
    auto who = melee_attack_->who;
    who.combo_state = combo_step_timer_ <= 0.0F ? combo_state_ : std::uint8_t{0};
    who.distance = distance_;
    who.leaps = leaps();
    who.flies = hovers();
    const auto& second = melee_attack_->second;
    const bool uses_second = second && who.combo_state == 0 && random_below(random, 3) == 0 &&
                             can_reach(target, second->reach, choice_hit_depth) &&
                             !(who.leaps && who.body_type == one_weapon_leap_body_type);
    if (uses_second) {
        who.weapon = second->weapon;
        who.stance = second->stance;
        who.claws = second->claws;
        who.bites = second->bites;
    }
    const auto move = rules::next_move(who, [&random](std::size_t below) { return random_below(random, below); });
    const auto light = rules::claw_light_of(who, move);
    if (light) {
        bool lit_one = false;
        for (std::size_t claw = 0; claw < lit_claws_.size(); ++claw) {
            if (light->lights[claw] && !lit_claws_[claw]) {
                lit_claws_[claw] = light->emitter;
                lit_one = true;
            }
        }
        if (lit_one && light->uses_attempt) {
            ready_timer_ = light->wait + light->wait_share * melee_attack_->wait;
            return;
        }
        claws_timer_ = light->claws_delay;
    }
    combo_state_ = move.combo_state;
    combo_step_timer_ = move.takes + move.extra_time * static_cast<float>(random_below(random, 100)) / 100.0F;
    busy_timer_ = move.busy;
    ready_timer_ = std::max({status_rules_.wait_after_attack(status_effects, melee_attack_->wait, true),
                             move.min_wait, move.busy, combo_step_timer_});
    is_holding_back_ = !never_holds_back_;
    step_.reset();
    for (const auto& hit : move.hits) {
        Landing landing{.bonus = move.bonus,
                        .style = move.style,
                        .has_reduced_push = move.has_reduced_push(hit),
                        .second_weapon = uses_second};
        if (!hit.sweep) {
            coming_.push_back({hit.after, landing});
            continue;
        }
        landing.sweeps = true;
        const auto sweep_over = [&](const Target& somebody, std::optional<bool> in_sight) {
            const auto swept =
                rules::arc_position(*hit.sweep, heading_towards(walk_.position, somebody.feet) - walk_.heading);
            if (swept && is_within(somebody, reach_with(uses_second)) &&
                look_at(somebody, around.paths, in_sight).in_sight) {
                landing.on = somebody.number;
                coming_.push_back({hit.after + *swept * hit.sweep->seconds, landing});
            }
        };
        sweep_over(target, in_sight_);
        if (around.untargeted_player) {
            sweep_over(*around.untargeted_player, std::nullopt);
        }
        // shortcut: the sweep reaches a big creature as late as one of the usual radius; have `Fellow` tell the radius
        // of its record once a sweep is seen to stop short.
        for (const auto& other : around.others) {
            if (other.alive && other.number != walk_.number && other.number != target.number) {
                sweep_over({.feet = other.feet, .body = {0.0F, other.height}, .number = other.number}, std::nullopt);
            }
        }
    }
    if (move.action) {
        start(*move.action);
    }
    attack_sounds.start(rules::sounds_of(move, who.body_type, light || status_effects.enchantment.spell != 0));
    begun_attack_ = move;
}

void ActingCreature::choose_weapon(const Target& target) {
    const bool can_strike = melee_attack_ && can_reach(target, melee_reach_, choice_hit_depth);
    const bool can_shoot = distance_ >= ranged_attack_->min_range && distance_ <= ranged_attack_->max_range;
    // A creature without a melee weapon keeps its ranged weapon once it has taken it.
    const bool ranged = can_shoot ? !can_strike : ranged_in_hand_ && !melee_attack_;
    if (ranged == ranged_in_hand_) {
        return;
    }
    ranged_in_hand_ = ranged;
    reach_ = ranged ? ranged_attack_->max_range : melee_reach_;
    reload_timer_.reset();
    if (ranged) {
        loaded_ = ranged_attack_->shot.ready;
    }
}

bool ActingCreature::has_clear_shot(const Target& target, const Paths& paths) const {
    const Vec3 from{walk_.position.x, height_ + body_height_ * aim_height_share, walk_.position.z};
    const Vec3 to{target.feet.x, target.feet.y + target.body.height * aim_height_share, target.feet.z};
    if (paths.meets(from, to)) {
        return false;
    }
    const auto met = paths.obstacles().first_creature_on(from, to, clear_shot_width, walk_.number);
    return !met || *met == target.number;
}

void ActingCreature::shoot_at(const Target& target, const Paths& paths) {
    const float aside = heading_towards(walk_.position, target.feet) - walk_.heading;
    if (std::abs(std::remainder(aside, heading_units_per_turn)) >= choice_half_arc ||
        !is_near_enough(target) || !has_clear_shot(target, paths)) {
        return;
    }
    const auto& shot = ranged_attack_->shot;
    ready_timer_ =
        std::max(status_rules_.wait_after_attack(status_effects, ranged_attack_->wait, false), shot.leaves);
    busy_timer_ = std::max(shot.busy, shot.leaves);
    is_holding_back_ = !never_holds_back_;
    step_.reset();
    combo_state_ = 0;
    if (!loaded_) {
        reload_timer_ = shot.appears;
    }
    fire_timer_ = shot.leaves;
    attack_sounds.start(rules::sounds_of(shot));
    start(shot.action);
}

// A stagger does not stop a missile that is about to leave, as in the game.
// shortcut: death stops it, which the game may not do; read what a death does to a pending shot once a missile is seen
// to leave a corpse there.
void ActingCreature::update_missile(float seconds) {
    if (reload_timer_ && (*reload_timer_ -= seconds) <= 0.0F) {
        reload_timer_.reset();
        loaded_ = true;
    }
    if (fire_timer_ && (*fire_timer_ -= seconds) <= 0.0F) {
        fire_timer_.reset();
        fired_ = std::exchange(loaded_, false);
        const auto& shot = ranged_attack_->shot;
        if (shot.reappear_delay && ranged_in_hand_) {
            reload_timer_ = *shot.reappear_delay - shot.leaves;
        }
    }
}

void ActingCreature::consider_step(const Surroundings& around) {
    // One that does not dare to attack holds back as if it could not (1.5C `00429b80`, Steam `00426570`).
    const bool can_attack = ready_timer_ <= 0.0F && dares_;
    if (can_attack) {
        is_holding_back_ = false;
    }
    const bool steps_back = std::exchange(is_stepping_back_, false);
    if (!fights() || !around.target || walk_.speed <= 0.0F) {
        return;
    }
    if (steps_back) {
        busy_timer_ = 0.0F;
        start_step(Side::Back, around);
        step_timer_ = step_delay_after_retreat;
        return;
    }
    if (can_attack || step_ || step_timer_ > 0.0F) {
        return;
    }
    step_timer_ = time_between_steps;
    const auto& target = *around.target;
    const std::size_t step_chance = 1 + (target.strikes ? 1 : 0) + (target.foe == walk_.number ? 2 : 0);
    auto& random = around.random;
    if (random_below(random, step_chance + 1) == 0) {
        is_holding_back_ = is_holding_back_ && distance_ <= max_hold_back_distance;
        return;
    }
    is_holding_back_ = !never_holds_back_;
    const auto wants = [&random](int chance) {
        return static_cast<int>(random_below(random, 100)) < chance;
    };
    if (random_below(random, 4) == 0) {
        if (wants(step_back_chance_)) {
            start_step(Side::Back, around);
        }
    } else if (wants(step_aside_chance_)) {
        start_step(random_below(random, 2) == 0 ? Side::Left : Side::Right, around);
    }
}

void ActingCreature::start_step(Side side, const Surroundings& around) {
    namespace action = level::creature_action;
    if (walk_.floats) {
        return;
    }
    constexpr float quarter_turn = heading_units_per_turn / 4.0F;
    const auto [turn, shown, pace] = side == Side::Back   ? std::tuple{2.0F * quarter_turn, action::step_back, 1.0F}
                                     : side == Side::Left ? std::tuple{-quarter_turn, action::step_left, pace_aside}
                                                          : std::tuple{quarter_turn, action::step_right, pace_aside};
    const auto& from = walk_.position;
    const float direction =
        (heading_towards(from, around.target->feet) + turn) * 2.0F * std::numbers::pi_v<float> / heading_units_per_turn;
    const Vec3 to{from.x + std::sin(direction) * step_length, from.y,
                  from.z + std::cos(direction) * step_length};
    const auto stands = around.paths.walkable(from, to) ? around.paths.footing(to) : std::nullopt;
    if (!stands || !around.paths.allows(from, *stands, walk_.depth(), walk_.medium)) {
        return;
    }
    step_ = Step{to, shown, pace};
    walk_.stay();
}

void ActingCreature::take_step(float seconds, const Surroundings& around) {
    const auto& paths = around.paths;
    const auto& from = walk_.position;
    walk_.turn_to(heading_towards(from, around.target->feet), seconds);
    const float left = walk_.distance_to(step_->to);
    const float stride = std::min(walk_.speed * Walk::speed_unit * step_->pace * seconds, left);
    const Vec3 by{(step_->to.x - from.x) * stride / left, 0.0F, (step_->to.z - from.z) * stride / left};
    const auto beside =
        resolve_overlap(paths, walk_.number, walk_.body, from,
                        slide(paths, walk_.body, from, by, Walk::max_step_height), Walk::max_step_height);
    const auto stands = beside ? paths.footing(*beside) : std::nullopt;
    constexpr float min_stride_share = 0.5F;
    if (!stands || !paths.allows(from, *stands, walk_.depth(), walk_.medium) ||
        walk_.distance_to(*stands) < min_stride_share * stride) {
        step_.reset();
        step_timer_ = time_between_steps;
        return;
    }
    walk_.position = *stands;
    if (gait_ != step_->action) {
        gait_ = step_->action;
        start(*gait_);
    }
    get_up_timer_ = time_to_stand;
    if (walk_.distance_to(step_->to) <= step_end_distance) {
        if (step_->action == level::creature_action::step_back) {
            stand_timer_ = std::max(step_timer_, stand_seconds_after_step_back);
        }
        step_timer_ = 0.0F;
        step_.reset();
    }
}

std::optional<float> ActingCreature::hit_score_from(const Target& player, float heading, float reach,
                                                    const Paths& paths) const {
    const Vec3 feet = position();
    const float within = reach + std::max(player.body.radius - min_radius, 0.0F);
    const bool is_same_height =
        player.feet.y - within <= feet.y + body_height_ && feet.y <= player.feet.y + player.body.height + within;
    const float aside = std::abs(std::remainder(heading_towards(player.feet, feet) - heading, heading_units_per_turn));
    const float away = std::max(walk_.distance_to(player.feet) - record_radius_, 0.0F);
    if (dead() || gone() || hidden() || !is_same_height || aside >= attack_half_arc || away > within ||
        !paths.sees(player.feet, player.body.height, feet, body_height_)) {
        return std::nullopt;
    }
    return 2.0F * aside + away;
}

std::optional<float> ActingCreature::foe_distance(const Target& player, float heading, float reach,
                                                  std::optional<float> arc, const Paths& paths) const {
    const Vec3 feet = position();
    const float aside = std::abs(std::remainder(heading_towards(player.feet, feet) - heading, heading_units_per_turn));
    const float away = walk_.distance_to(player.feet);
    const bool is_one = !dead() && !gone() && !hidden() && behaviour_.provoked && (!arc || !behaviour_.ally) &&
                        (!script_ || script_->can_be_struck()) && (!arc || aside <= *arc) && away <= reach &&
                        paths.sees(player.feet, player.body.height, feet, body_height_);
    return is_one ? std::optional(away + aside) : std::nullopt;
}

bool ActingCreature::be_struck(std::uint32_t by, bool hurts_protected) {
    const bool is_by_player = by == level::player_number;
    const bool struck = !script_ || script_->can_be_struck();
    // The script is told of every attack when the creature cannot be hit, and of the attack that provokes it.
    if (is_by_player && script_ && !(struck && behaviour_.provoked)) {
        script_->be_attacked();
    }
    if (!struck) {
        return false;
    }
    if (is_by_player) {
        behaviour_.provoked = true;
        behaviour_.has_target = !behaviour_.ally && !behaviour_.target;
    }
    if (!script_) {
        flee_timer_.reset();
        is_running_off_ = false;
    }
    if (!(hurts_protected ? !dead() && !gone() : can_be_hurt())) {
        return false;
    }
    wake();
    return true;
}

bool ActingCreature::is_in_theft_reach(const Target& player) const {
    return reaches(player, theft_reach - reach_);
}

bool ActingCreature::try_theft(const Surroundings& around) {
    if (steal_chance_ <= 0 || !melee_attack_ || target() != level::player_number || !around.target || flee_timer_ ||
        theft_timer_ || !is_ready_for(*around.target)) {
        return false;
    }
    const auto& target = *around.target;
    if (random_below(around.random, 100) >= static_cast<std::size_t>(steal_chance_) ||
        length(target.feet - position()) >= theft_reach || !is_in_theft_reach(target)) {
        return false;
    }
    const bool quick = melee_attack_->who.body_type == quick_thief_body_type;
    theft_timer_ = quick ? quick_theft_seconds : theft_seconds;
    busy_timer_ = *theft_timer_;
    attack_sounds.start({{rules::AttackSound::Of::Swing, *theft_timer_ - swing_to_theft_seconds}});
    ready_timer_ = melee_attack_->wait + extra_wait_after_theft;
    step_.reset();
    choice_timer_ = 0.0F;
    walk_.stay();
    gait_.reset();
    start(level::creature_action::steal);
    return true;
}

void ActingCreature::run_off(const Paths& paths) {
    flee_timer_ = flee_seconds;
    is_running_off_ = true;
    drop_target();
    pursues_ = false;
    ready_timer_ = 0.0F;
    busy_timer_ = 0.0F;
    combo_state_ = 0;
    choice_timer_ = time_between_choices;
    const float facing = walk_.heading * 2.0F * std::numbers::pi_v<float> / heading_units_per_turn;
    const auto& from = walk_.position;
    const Vec3 behind{from.x - std::sin(facing) * flee_start_distance, from.y,
                      from.z - std::cos(facing) * flee_start_distance};
    if (!paths.walkable(from, behind, walk_.floats.has_value()) || !walk_.go_to(behind, paths)) {
        walk_.stay();
    }
}

void ActingCreature::update_flight_from_foe(float seconds, const Surroundings& around) {
    if (!flee_timer_) {
        return;
    }
    drop_target();
    if ((*flee_timer_ -= seconds) <= 0.0F) {
        flee_timer_.reset();
        if (is_turning_back_) {
            is_running_off_ = false;
            notice();
        }
        return;
    }
    const bool vanishes = !script_ || script_->number() == vanishing_script;
    const auto& player = around.player();
    if (vanishes && (!player || walk_.distance_to(player->feet) > vanish_distance)) {
        leave();
    }
}

void ActingCreature::consider_leap(float seconds, const Surroundings& around, bool pursues) {
    namespace action = level::creature_action;
    leap_roll_timer_ = std::max(leap_roll_timer_ - seconds, 0.0F);
    const bool on_foot = gait_ == action::walk || gait_ == action::run;
    const bool sent = script_ && script_->orders().destination;
    if (leap_chance_ <= 0 || !pursues || airborne_seconds_ || walk_.floats || walk_.held() || leap_roll_timer_ > 0.0F ||
        !on_foot || step_ || sent || flee_timer_ || walk_.left_to_go() <= Walk::arrival ||
        distance_ <= rules::Leap::min_distance || distance_ >= rules::Leap::max_distance) {
        return;
    }
    leap_roll_timer_ = rules::Leap::leap_roll_interval;
    if (random_below(around.random, 100) >= static_cast<std::size_t>(leap_chance_)) {
        return;
    }
    airborne_seconds_ = 0.0F;
    takeoff_position_ = walk_.position;
    walk_.leaps = true;
    gait_ = action::jump;
    start(action::jump);
}

void ActingCreature::update_medium(const Paths& paths) {
    const auto& feet = walk_.position;
    const bool floated = walk_.floats.has_value();
    walk_.floats.reset();
    walk_.medium = medium_;
    if (flies()) {
        const auto ground = ground_below(paths, feet, max_step_height_in_flight);
        cruise_height_ = ground ? *ground + flying_height_ : feet.y;
        // On its way it only comes down. What lifts it is `update_height`.
        walk_.floats = {std::min(cruise_height_, feet.y), feet.y, max_step_height_in_flight};
        walk_.medium = Medium::Both;
    } else if (medium_ != Medium::Land && !dead() && rules::can_walk(status_effects)) {
        const float depth = depth_in(Liquid::Water, paths, {walk_.body.radius, body_height_}, feet);
        const float min_depth = riding_depth_.value_or(swim_depth_share * body_height_);
        const float slack = floated ? std::min(swimmer_slack, min_depth / 2.0F) : 0.0F;
        if (depth > 0.0F && depth >= min_depth - slack) {
            constexpr float anywhere = std::numeric_limits<float>::infinity();
            submerged_ = depth >= body_height_ && !riding_depth_;
            cruise_height_ = feet.y + depth - riding_depth_.value_or(surface_submersion * body_height_);
            walk_.floats = {-anywhere, submerged_ ? anywhere : cruise_height_, Walk::max_step_height};
        }
    }
    if (walk_.floats && !floated) {
        airborne_seconds_.reset();
        walk_.leaps = false;
    } else if (!walk_.floats && floated) {
        fall();
    }
    if (floated != walk_.floats.has_value()) {
        step_.reset();
        walk_.stay();
        choice_timer_ = 0.0F;
    }
    if (std::exchange(unsettled_, false) && !walk_.floats && !airborne_seconds_ && is_over_drop(paths, feet)) {
        fall();
    }
}

void ActingCreature::think_of_flying(float seconds, std::minstd_rand& random) {
    if (!walks_and_flies_ || fly_chance_ <= 0 || (flight_roll_timer_ -= seconds) > 0.0F) {
        return;
    }
    flight_roll_timer_ = time_between_flight_rolls;
    if (behaviour_.mode != Behaviour::roaming) {
        return;
    }
    const auto roll = static_cast<int>(random_below(random, 100));
    if (!flies_) {
        flies_ = roll < fly_chance_;
    } else if (roll > fly_chance_ && walk_.position.y < cruise_height_ + max_landing_height) {
        flies_ = false;
    }
}

void ActingCreature::fall() {
    airborne_seconds_ = 0.0F;
    takeoff_position_ = walk_.position;
    walk_.leaps = false;
    walk_.stay();
}

void ActingCreature::update_airborne(float seconds, const Paths& paths) {
    auto& feet = walk_.position;
    if (leaps() && walk_.held()) {
        fall();
    }
    const float from = *airborne_seconds_;
    const float to = from + seconds;
    airborne_seconds_ = to;
    float climb = leaps() ? leap_.height(to) - leap_.height(from)
                          : -drop_between(push_.over() ? fall_drop : push_drop, from, to);
    if (falls() && paths.liquid_at(feet) == Liquid::Water) {
        climb = -sinking_speed_in_water * seconds;
        airborne_seconds_ = 0.0F;
    }
    const auto moved = climbed(paths, walk_.body, feet, climb, max_airborne_step_height);
    feet = moved.feet;
    if (moved.hits_head) {
        fall();
    }
    if (takeoff_position_.y - feet.y > world_limit) {
        feet = takeoff_position_;
    } else if (!moved.floor) {
        return;
    }
    airborne_seconds_.reset();
    walk_.leaps = false;
    if (gait_ == level::creature_action::jump) {
        gait_.reset();
        if (!dead() && busy_timer_ <= 0.0F && recovery_timer_ <= 0.0F) {
            start(level::creature_action::land);
        }
    }
}

void ActingCreature::update_height(float seconds, const Surroundings& around) {
    auto& feet = walk_.position;
    const float left = cruise_height_ - feet.y;
    float climb = 0.0F;
    if (flies()) {
        const float sinks = walk_.has_destination() ? 0.0F : sinking_speed_in_flight;
        climb = std::clamp(left, -sinks * seconds, rising_speed_in_flight * seconds);
    } else if (!submerged_) {
        const float rises = riding_depth_ ? rider_rising_speed : rising_speed_in_water;
        climb = std::clamp(left, -sinking_speed_in_water * seconds, rises * seconds);
    } else if (!walk_.has_destination()) {
        const float max_step = walk_.speed * Walk::speed_unit * seconds;
        climb = target() && around.target
                    ? std::clamp(point_of(*around.target).y - body_height_ / 2.0F - feet.y, -max_step, max_step)
                    : -sinking_speed_in_water * seconds;
    }
    if (climb != 0.0F) {
        feet = climbed(around.paths, walk_.body, feet, climb, 0.0F).feet;
    }
}

std::optional<Vec3> ActingCreature::find_follow_position(const Surroundings& around) {
    is_distant_follower_ = false;
    const auto whom = behaviour_.follows;
    if (!whom || target() || behaviour_.mode != Behaviour::roaming ||
        (script_ && script_->orders().destination)) {
        return std::nullopt;
    }
    std::optional<std::pair<Vec3, float>> followed;
    if (*whom == level::player_number) {
        const auto& player = around.player();
        if (!player) {
            return std::nullopt;
        }
        followed = {player->feet, player->body.radius};
    } else {
        const auto found = std::ranges::find(around.others, *whom, &Fellow::number);
        if (found == around.others.end() || found->gone) {
            behaviour_.follows.reset();
            notice();
            return std::nullopt;
        }
        followed = {found->feet, found->radius};
    }
    const auto& [feet, radius] = *followed;
    const Vec3 apart = feet - walk_.position;
    const float away = length(apart);
    is_distant_follower_ = away >= chase_run_distance;
    if (away <= 0.0F) {
        return std::nullopt;
    }
    const Vec3 beside = feet - apart * ((radius + walk_.body.radius + follow_gap) / away);
    return around.paths.walkable(walk_.position, beside, walk_.floats.has_value()) ? beside : feet;
}

void ActingCreature::choose_path(const Surroundings& around, const std::optional<Vec3>& destination,
                                 const std::optional<Vec3>& beside) {
    const auto& paths = around.paths;
    walk_.pursued_creature = pursues_ ? std::optional(around.target->number) : behaviour_.follows;
    if (pursues_) {
        if (walk_.go_to(point_of(*around.target), paths)) {
            return;
        }
        choice_timer_ = time_between_tries;
        if (distance_ > max_waiting_distance && !hunts_ && !notices()) {
            drop_target();
        }
        return;
    }
    if (destination) {
        if (!walk_.has_destination() && walk_.distance_to(*destination) > Walk::arrival) {
            walk_.go_to(*destination, paths);
        }
        return;
    }
    if (beside) {
        if (walk_.distance_to(*beside) > Walk::arrival) {
            walk_.go_to(*beside, paths);
        }
        return;
    }
    const bool wanders =
        behaviour_.mode == Behaviour::roaming && !target() && !(script_ && script_->orders().destination);
    if (!wanders || walk_.left_to_go() >= arrival_distance) {
        return;
    }
    const auto from = paths.nearest(walk_.eyes(), walk_.medium);
    auto to = from ? paths.wander_destination(*from, walk_.medium, around.random) : std::nullopt;
    // shortcut: one that flees goes by the waypoint of a few that is the farthest from the player; read where the
    // Steam version sends it (`00436b30`) once it is seen to run another way there.
    if (to && status_effects.flees > 0.0F && around.player()) {
        const auto away = [&](std::size_t waypoint) {
            return length(paths.position(waypoint) - around.player()->feet);
        };
        for (int tried = 0; tried < 3; ++tried) {
            const auto other = paths.wander_destination(*from, walk_.medium, around.random);
            to = other && away(*other) > away(*to) ? other : to;
        }
    }
    if (to) {
        walk_.go_to(paths.position(*to), paths);
    }
}

void ActingCreature::choose_pace() {
    if (status_effects.flees > 0.0F) {
        walk_.runs = can_run_;
        return;
    }
    if (!can_run_) {
        return;
    }
    // An NPC that its script has sent somewhere never starts to run because its target is far away.
    const bool sent = script_ && script_->orders().destination;
    if (is_running_off_ || (script_ && (script_->orders().runs || script_->orders().flees))) {
        walk_.runs = true;
    } else if (!walk_.runs) {
        const bool is_far_from_target = target() && distance_ >= run_distance;
        walk_.runs = (is_far_from_target || is_distant_follower_) && !sent && run_timer_ <= 0.0F;
    } else if (!is_distant_follower_ && (!target() || distance_ < walk_distance)) {
        walk_.runs = false;
        run_timer_ = time_between_runs;
    }
}

std::size_t ActingCreature::gait() const {
    if (hovers()) {
        return level::creature_action::fly;
    }
    if (walk_.runs) {
        return level::creature_action::run;
    }
    const bool is_combat_walk =
        fights() && (can_run_ || distance_ < (long_combat_walk_ ? 2.0F * combat_walk_range : combat_walk_range));
    return is_combat_walk ? level::creature_action::combat_walk : level::creature_action::walk;
}

void ActingCreature::update(float seconds, const Surroundings& around) {
    if (gone()) {
        return;
    }
    const auto& paths = around.paths;
    update_medium(paths);
    const auto is_off_ground = [this] { return airborne_seconds_ || walk_.floats; };
    const bool was_off_ground = is_off_ground();
    const float earlier_height = walk_.position.y;
    act(seconds, around);
    if (around.held) {
        return;
    }
    if (!push_.over()) {
        be_thrown_back(seconds, paths);
    }
    if (airborne_seconds_) {
        update_airborne(seconds, paths);
    } else if (walk_.floats) {
        update_height(seconds, around);
    }
    const float moved = was_off_ground || is_off_ground() ? std::abs(walk_.position.y - earlier_height) : 0.0F;
    const float max_step = climbing_speed * seconds + moved;
    height_ += std::clamp(walk_.position.y - height_, -max_step, max_step);
}

void ActingCreature::be_thrown_back(float seconds, const Paths& paths) {
    constexpr float in_water = 0.5F;
    const auto& from = walk_.position;
    const auto offset = push_.step(seconds) * (paths.liquid_at(from) == Liquid::Water ? in_water : 1.0F);
    const float max_step_height = falls() ? max_airborne_step_height : walk_.max_step_up();
    const auto along = slide(paths, walk_.body, from, offset, max_step_height);
    const auto beside = resolve_overlap(paths, walk_.number, walk_.body, from, along, max_step_height);
    const bool is_off_ground = airborne_seconds_ || walk_.floats;
    const auto to = !beside || is_off_ground ? beside : paths.footing(*beside);
    if (to) {
        if (paths.allows(from, *to, walk_.depth(), walk_.medium)) {
            walk_.position = *to;
        }
    } else if (beside && is_over_drop(paths, *beside)) {
        walk_.position = *beside;
        fall();
    }
}

void ActingCreature::act(float seconds, const Surroundings& around) {
    if (corpse_timer_) {
        *corpse_timer_ -= seconds;
        return;
    }
    if (gone() || (behaviour_.mode == Behaviour::dormant && !script_ && !wakes_on_approach_)) {
        return;
    }
    walk_.speed = speed_ * status_rules_.pace(status_effects, false);
    dares_ = rules::dares(status_effects, around.random);
    if (!around.held) {
        ready_timer_ -= status_effects.has(data::Status::Slowed) ? 0.5F * seconds : seconds;
        busy_timer_ -= seconds;
    }
    step_timer_ = std::max(step_timer_ - seconds, 0.0F);
    stand_timer_ -= seconds;
    if (combo_state_ != 0 && combo_step_timer_ <= 0.0F) {
        combo_state_ = 0;
    } else if (combo_state_ != 0 && (combo_step_timer_ -= seconds) <= 0.0F) {
        // Two times in three the next move of the combo follows at once, if its target is then in reach.
        if (random_below(around.random, 3) != 0 && !rules::roll_combo_break(status_effects, around.random)) {
            ready_timer_ = 0.0F;
            busy_timer_ = 0.0F;
        } else {
            combo_state_ = 0;
        }
    }
    landed_.clear();
    std::erase_if(coming_, [&](Coming& coming) {
        coming.after -= seconds;
        if (coming.after <= 0.0F) {
            landed_.push_back(coming.hit);
        }
        return coming.after <= 0.0F;
    });
    if (claws_timer_ && (*claws_timer_ -= seconds) <= 0.0F) {
        claws_timer_.reset();
        lit_claws_ = {};
    }
    if (theft_timer_ && (*theft_timer_ -= seconds) <= 0.0F) {
        theft_timer_.reset();
        robs_ = true;
    }
    update_missile(seconds);
    casting_.update(seconds);
    look(seconds, around);
    update_flight_from_foe(seconds, around);
    if (script_) {
        follow_script(seconds, around, destination(around));
    }
    recover(seconds, around);
    if (around.held || is_waiting_for_conversation(around.player())) {
        shield_timer_ -= seconds;
        if (guards()) {
            update_guard(seconds);
        } else if (walks()) {
            gait_.reset();
            start(level::creature_action::stand);
        }
        return;
    }
    if (behaviour_.mode == Behaviour::dormant || behaviour_.mode == Behaviour::waking) {
        return;
    }
    const bool was_held = std::exchange(held_, !rules::can_walk(status_effects));
    const bool held_anew = std::exchange(held_for_, status_effects.rooted) < status_effects.rooted;
    if (held_) {
        if (!was_held || held_anew) {
            stand_held();
        }
        recovery_timer_ -= seconds;
        return;
    }
    if (was_held) {
        start(level::creature_action::stand);
    }
    if (recovery_timer_ > 0.0F) {
        recovery_timer_ -= seconds;
        return;
    }
    think_of_flying(seconds, around.random);
    if (falls()) {
        return;
    }
    if (behaviour_.mode == Behaviour::roaming && behaviour_.provoked && !behaviour_.ignores && !behaviour_.ally &&
        !behaviour_.target && !flee_timer_ && around.target) {
        const bool keeps_target = behaviour_.has_target && distance_ <= max_sight_distance;
        behaviour_.has_target = hunts_ || keeps_target || notices();
    }
    if (guards()) {
        if (target() && around.target) {
            walk_.turn_to(heading_towards(walk_.position, around.target->feet), seconds);
        }
        update_guard(seconds);
        return;
    }
    if (try_theft(around)) {
        return;
    }
    shield_timer_ -= seconds;
    if (raises_shield(around)) {
        guard_timer_ = 1.0F + static_cast<float>(random_below(around.random, 1000)) / 1000.0F;
        step_.reset();
        choice_timer_ = 0.0F;
        walk_.stay();
        gait_.reset();
        start(level::creature_action::guard);
        return;
    }
    if (ranged_attack_ && fights() && around.target && ready_timer_ <= 0.0F && busy_timer_ <= 0.0F) {
        choose_weapon(*around.target);
    }
    if (!leaps()) {
        consider_step(around);
    }
    if (step_ && around.target && busy_timer_ <= 0.0F) {
        take_step(seconds, around);
        return;
    }
    move(seconds, around, destination(around));
}

void ActingCreature::update_guard(float seconds) {
    guard_timer_ -= seconds;
    step_.reset();
    if (!guards()) {
        shield_timer_ = seconds_after_guard;
        start(level::creature_action::stand);
    }
}

bool ActingCreature::raises_shield(const Surroundings& around) {
    if (shield_chance_ <= 0 || !around.target || shield_timer_ > 0.0F || !is_ready_for(*around.target)) {
        return false;
    }
    const auto& target = *around.target;
    const bool wants_shield = random_below(around.random, 100) < static_cast<std::size_t>(shield_chance_);
    if (wants_shield || !melee_attack_ || !reaches(target)) {
        shield_timer_ = shield_decision_interval;
    }
    // It never raises its shield against a player that has another foe and is not attacking.
    const std::size_t strikes = target.strikes ? 1 : 0;
    const std::size_t foe_weight = target.foe == walk_.number ? 2 + strikes : 0;
    return wants_shield && random_below(around.random, 1 + strikes + foe_weight) != 0;
}

void ActingCreature::move(float seconds, const Surroundings& around, const std::optional<Vec3>& sent_to) {
    const bool pursues =
        target() && around.target && behaviour_.mode == Behaviour::roaming && (behaviour_.provoked || !sent_to);
    const auto beside = find_follow_position(around);
    if (walk_.speed > 0.0F) {
        choice_timer_ -= seconds;
        run_timer_ -= seconds;
        if (sent_to != sent_to_ || pursues != pursues_) {
            sent_to_ = sent_to;
            pursues_ = pursues;
            walk_.stay();
            choice_timer_ = 0.0F;
        }
        const bool stays = busy_timer_ > 0.0F || stand_timer_ > 0.0F;
        if (stays || (pursues && (is_holding_back_ || is_near_enough(*around.target)))) {
            walk_.stay();
        } else if (choice_timer_ <= 0.0F) {
            choice_timer_ = time_between_choices;
            choose_path(around, sent_to, beside);
        } else if (pursues) {
            walk_.follow(point_of(*around.target));
        }
        choose_pace();
        consider_leap(seconds, around, pursues);
    }
    const bool has_destination = walk_.has_destination();
    if (has_destination) {
        const bool patient = walk_.update(seconds, around.paths);
        if (!walk_.has_destination()) {
            choice_timer_ = patient ? 0.0F : time_between_choices;
        }
    }
    if (leaps()) {
        // In the air it strikes as soon as it is free to and reaches its target.
        const bool can_attack = fights() && around.target && melee_attack_ && !ranged_in_hand_ &&
                                ready_timer_ <= 0.0F && dares_ && rules::can_act(status_effects);
        if (can_attack && reaches(*around.target)) {
            attack(*around.target, around);
        }
        return;
    }
    if (has_destination && !walk_.held()) {
        if (gait_ != gait()) {
            gait_ = gait();
            start(*gait_);
        }
        get_up_timer_ = time_to_stand;
        return;
    }
    if (gait_) {
        get_up_timer_ -= seconds;
        if (get_up_timer_ <= 0.0F) {
            gait_.reset();
            start(level::creature_action::stand);
        }
    }
    if (has_destination) {
        return;
    }
    if (target() && around.target) {
        walk_.turn_to(heading_towards(walk_.position, around.target->feet), seconds);
        const bool can_attack = fights() && !gait_ && ready_timer_ <= 0.0F && dares_ && rules::can_act(status_effects);
        if (can_attack && ranged_in_hand_) {
            shoot_at(*around.target, around.paths);
        } else if (can_attack && melee_attack_ && reaches(*around.target)) {
            attack(*around.target, around);
        }
    } else if (script_ && script_->orders().facing) {
        walk_.turn_to(*script_->orders().facing, seconds);
    }
}

} // namespace odl::simulation
