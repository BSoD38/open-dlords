#include "engine/simulation/actor.h"

#include "engine/level/gear.h"
#include "engine/rules/item_quality.h"
#include "engine/rules/treasure.h"
#include "engine/simulation/creature_animation.h"

#include <algorithm>
#include <utility>

namespace odl::simulation {

namespace {

const model::AnimationSet no_animations;

// Steam `00427eb0`.
constexpr float search_delay = 2.0F;

constexpr std::uint16_t shoots_magic = 3;

std::int32_t roll(const formats::Dice& dice, std::minstd_rand& random) {
    auto sum = static_cast<std::int32_t>(dice.base);
    for (std::uint32_t i = 0; i < dice.count; ++i) {
        sum += static_cast<std::int32_t>(random_below(random, dice.sides)) + 1;
    }
    return sum;
}

// A hit point roll this high or higher marks a practically unkillable creature (1.5C `00492b60`).
std::int32_t hit_points_of(const formats::MonsterRecord& kind, std::minstd_rand& random) {
    constexpr std::int32_t beyond_counting = 32500;
    constexpr std::int32_t instead = 32000;
    const auto rolled = std::max(roll(kind.hit_points, random), 1);
    return rolled < beyond_counting ? rolled : instead + static_cast<std::int32_t>(random_below(random, 500));
}

std::set<std::uint8_t> animations_of(const level::Creature& creature, bool walks_and_flies,
                                     const std::optional<NpcScript>& script, const data::ActionTable& table) {
    namespace action = level::creature_action;
    std::set<std::size_t> actions{action::stand,       action::walk,      action::run,
                                  action::combat_walk, action::step_back, action::stagger_medium,
                                  action::fall_down,   action::die,       creature.action};
    if (script) {
        actions.merge(script->actions());
    }
    if (walks_and_flies) {
        actions.insert(action::fly);
    }
    auto numbers = simulation::animations_of(actions, creature.body_type, table);
    numbers.insert(creature_stance::fighting);
    if (walks_and_flies) {
        numbers.insert(creature_stance::hovering);
    }
    return numbers;
}

} // namespace

bool acts(const level::Creature& creature) { return !creature.dead; }

Actor::Actor(const level::Creature& which, const formats::MonsterRecord& kind, std::optional<NpcScript> script,
             const data::ActionTable& actions)
    : creature(which), life(creature, kind, 0.0F, script), actions_(&actions), animations_(&no_animations), kind_(kind),
      own_weapon_(which.weapon),
      numbers_(animations_of(creature, (kind.flags & formats::MonsterRecord::LandsAndFlies) != 0, script, actions)),
      action_(which.action), random_(which.number) {
    creature.position = life.position();
    treasure_ = kind.treasures[0];
    bystander_ = (kind.flags & formats::MonsterRecord::Bystander) != 0;
    hit_points_ = max_hit_points_ = hit_points_of(kind, random_);
    if (kind.blood < kinds_of_blood.size()) {
        blood_ = kinds_of_blood[kind.blood];
    }
}

void Actor::arm(const rules::CombatRules& combat_rules, const formats::MonsterRecord& kind,
                const data::ItemRecord* weapon, const data::ItemTable& items, int stronger,
                const data::SpellTable* spells) {
    constexpr std::uint16_t melee = 0;
    const float strength = combat_rules.roll_creature_strength(random_, stronger);
    fighter_ = combat_rules.creature(kind, strength, random_);
    fighter_.kind = creature.kind;
    fighter_.body_type = creature.body_type;
    worth_ = combat_rules.experience(kind, strength);
    rules_ = combat_rules;
    steam_loot_ = combat_rules.is_steam_version();
    life.set_hit_depth(combat_rules.hit_depth());
    life.set_speed(combat_rules.speed(kind, strength));
    hit_points_ = max_hit_points_ = combat_rules.hit_points(kind, hit_points_, strength);
    fighter_.shield = creature.shield;
    if (const auto shield = level::shield_of(creature.worn, items);
        shield != 0 && rules::has_shield_wear(creature.body_type)) {
        shield_ = &items.item(shield);
        shield_item_ = shield;
    }
    if (creature.shield > 0) {
        life.set_shield_chance(kind.chances.raise_shield);
        numbers_.merge(simulation::animations_of({level::creature_action::guard}, creature.body_type, *actions_));
    }
    if (spells != nullptr) {
        learn_to_cast(combat_rules, *spells, strength);
    }
    // What its script can put on it. Its animations for them are among those that it starts with.
    std::vector<std::uint16_t> script_weapons;
    std::set<std::size_t> script_actions;
    const auto* script = life.script();
    for (const auto number : script != nullptr ? script->equipped_items() : std::vector<std::uint16_t>{}) {
        if (number > items.count()) {
            continue;
        }
        const auto& item = items.item(number);
        if (item.category == data::ItemRecord::Shield) {
            script_actions.insert(level::creature_action::guard);
        } else if (item.category != data::ItemRecord::Weapon) {
            continue;
        } else if (item.kind == melee) {
            script_weapons.push_back(number);
        } else if (const auto cast = rules::weapon_cast(item.charge_type, {.body_type = creature.body_type});
                   item.kind == shoots_magic && cast && cast->action) {
            script_actions.insert(*cast->action);
        }
    }
    numbers_.merge(simulation::animations_of(script_actions, creature.body_type, *actions_));
    if (kind.chances.strike <= 0) {
        return;
    }
    take_ranged_weapon(combat_rules, kind, items, strength);
    if (weapon != nullptr && weapon->kind == shoots_magic && creature.ranged_weapon == 0) {
        take_magic_weapon(*weapon);
    }
    if (weapon == nullptr || weapon->kind != melee) {
        return;
    }
    weapon_item_ = weapon;
    weapon_ = combat_rules.weapon(*weapon);
    std::optional<MeleeAttack::Second> second;
    if (const auto number = creature.second_weapon; number != 0 && number <= items.count()) {
        const auto& item = items.item(number);
        second_weapon_item_ = &item;
        second_weapon_ = combat_rules.weapon(item);
        second = {number, item.stance, item.has(data::ItemRecord::Claw), item.has(data::ItemRecord::Bite),
                  static_cast<float>(item.reach)};
    }
    const rules::Attacker who{.body_type = creature.body_type,
                              .kind = creature.kind,
                              .instance = creature.instance,
                              .weapon = creature.weapon,
                              .stance = weapon->stance,
                              .claws = weapon->has(data::ItemRecord::Claw),
                              .bites = weapon->has(data::ItemRecord::Bite),
                              .has_second_weapon = second.has_value()};
    life.set_melee_attack({who, combat_rules.attack_delay(kind, strength), second});
    life.set_step_chances(kind.chances.step_aside, kind.chances.step_back);
    std::vector<rules::Attacker> variants{who};
    if (second) {
        auto with_second = who;
        with_second.weapon = second->weapon;
        with_second.stance = second->stance;
        with_second.claws = second->claws;
        with_second.bites = second->bites;
        variants.push_back(with_second);
    }
    for (const auto number : script_weapons) {
        const auto& item = items.item(number);
        auto with_other = who;
        with_other.weapon = number;
        with_other.stance = item.stance;
        with_other.claws = item.has(data::ItemRecord::Claw);
        with_other.bites = item.has(data::ItemRecord::Bite);
        variants.push_back(with_other);
    }
    std::set<std::size_t> shown{level::creature_action::step_right, level::creature_action::step_left};
    if (kind.chances.steal > 0) {
        life.set_steal_chance(kind.chances.steal, combat_rules.is_steam_version());
        shown.insert(level::creature_action::steal);
    }
    if (kind.chances.leap > 0) {
        life.set_leap(kind.chances.leap, rules::leap_of(creature.body_type, combat_rules.is_steam_version()));
        for (auto airborne_variant : std::vector(variants)) {
            airborne_variant.leaps = true;
            variants.push_back(airborne_variant);
        }
        shown.insert({level::creature_action::jump, level::creature_action::land});
    }
    if ((kind.flags & formats::MonsterRecord::LandsAndFlies) != 0) {
        for (auto flying_variant : std::vector(variants)) {
            flying_variant.flies = true;
            variants.push_back(flying_variant);
        }
    }
    for (const auto& variant : variants) {
        shown.merge(rules::attack_actions(variant));
    }
    numbers_.merge(simulation::animations_of(shown, creature.body_type, *actions_));
}

void Actor::learn_to_cast(const rules::CombatRules& combat_rules, const data::SpellTable& spells, float strength) {
    constexpr float attack_base_delay = 0.5F;
    casts_ = true;
    status_rules_ = rules::StatusRules(combat_rules.is_steam_version());
    life.set_status_rules(status_rules_);
    pool = kind_.magic;
    cast_delay_ = combat_rules.attack_delay(kind_, strength) - attack_base_delay;
    auto shown = rules::cast_actions_of(
        kind_, spells, {.steam_version = combat_rules.is_steam_version(), .body_type = creature.body_type});
    shown.insert({rules::action::frozen, rules::action::paralysed, rules::action::stunned, rules::action::asleep});
    numbers_.merge(simulation::animations_of(shown, creature.body_type, *actions_));
}

// 1.5C `0042bd10`, Steam `00437a40`.
// shortcut: its charges never run out; count them once a creature is seen to use up all that its weapon holds.
void Actor::take_magic_weapon(const data::ItemRecord& weapon) {
    constexpr float default_use_seconds = 0.2F;
    const auto cast = rules::weapon_cast(weapon.charge_type, {.body_type = creature.body_type});
    if (!casts_ || !cast) {
        return;
    }
    magic_weapon_ = weapon.charge_type;
    // It never attacks by itself: only `fightfoe` of its script has it shoot.
    if (kind_.chances.strike <= 0) {
        return;
    }
    const float takes =
        weapon.ammunition_kind != 0 ? static_cast<float>(weapon.use_time_ms) / 1000.0F : default_use_seconds;
    const float min_range =
        weapon.has(data::ItemRecord::MagicWeaponUsableInMelee) ? 0.0F : static_cast<float>(weapon.reach);
    const rules::Shot shot{.action = cast->action.value_or(level::creature_action::stand),
                           .ready = true,
                           .reappear_delay = 0.0F};
    life.set_ranged_attack({shot, min_range, static_cast<float>(weapon.range), takes + cast_delay_});
    numbers_.merge(simulation::animations_of({shot.action}, creature.body_type, *actions_));
}

// shortcut: a creature's arrows never run out, as in the game, which counts them and uses none up.
void Actor::take_ranged_weapon(const rules::CombatRules& combat_rules, const formats::MonsterRecord& kind,
                               const data::ItemTable& items, float strength) {
    constexpr std::uint16_t thrown = 1;
    constexpr std::uint16_t bow = 2;
    const auto number = creature.ranged_weapon;
    if (number == 0 || number > items.count()) {
        return;
    }
    const auto& weapon = items.item(number);
    if (weapon.kind == shoots_magic) {
        take_magic_weapon(weapon);
        return;
    }
    const auto missile = weapon.kind == thrown ? number : weapon.kind == bow ? weapon.projectile_item : std::uint16_t{0};
    if (missile == 0 || missile > items.count()) {
        return;
    }
    missile_ = missile;
    missile_weapon_ = combat_rules.weapon(items.item(missile));
    const auto shot = rules::shot_of(creature.body_type, weapon.kind == thrown);
    life.set_ranged_attack({shot, static_cast<float>(weapon.reach), static_cast<float>(weapon.range),
                            combat_rules.shot_delay(kind, strength)});
    numbers_.merge(simulation::animations_of({shot.action}, creature.body_type, *actions_));
}

void Actor::show(std::uint16_t item, bool shown) {
    auto& from = shown ? creature.put_away : creature.gear;
    const auto which = std::ranges::find(from, item, &level::Attachment::item);
    if (item == 0 || which == from.end()) {
        return;
    }
    (shown ? creature.gear : creature.put_away).push_back(*which);
    from.erase(which);
    moved = true;
}

// 1.5C `0047ee90`, `0047ef60`, `0047e580`; Steam `00499d00`, `00499e80`.
// shortcut: an item that the script takes off is gone, where the game keeps it carried and drops it at death; an item
// of the record's own gear is never taken off; a shield that a script puts on never wears; and the weapon in hand is
// the one put on last, where the game takes that of the highest slot. No script of the game shows the difference: keep
// the ten slots of the game once one does.
void Actor::wear(std::span<const std::uint16_t> equipped, const data::ItemTable& items) {
    if (life.dead() || (equipped.empty() && put_on_.empty())) {
        return;
    }
    const auto has = [](std::span<const std::uint16_t> list, std::uint16_t item) {
        return std::ranges::find(list, item) != list.end();
    };
    const auto own_count = creature.worn.size() - put_on_.size();
    std::vector<std::uint16_t> wanted;
    for (const auto item : equipped) {
        const bool is_of_record = !has(put_on_, item) && has(creature.worn, item);
        if (item <= items.count() && !is_of_record && own_count + wanted.size() < level::max_worn) {
            wanted.push_back(item);
        }
    }
    if (wanted == put_on_) {
        return;
    }
    for (const auto item : put_on_) {
        if (!has(wanted, item)) {
            std::erase(creature.worn, item);
            show(item, false);
        }
    }
    for (const auto item : wanted) {
        if (!has(put_on_, item)) {
            creature.worn.push_back(item);
            show(item, true);
        }
    }
    put_on_ = std::move(wanted);
    creature.shield = fighter_.shield = level::shield_rating(creature.worn, items);
    life.set_shield_chance(creature.shield > 0 ? kind_.chances.raise_shield : 0);
    const auto held = std::find_if(put_on_.rbegin(), put_on_.rend(), [&](std::uint16_t item) {
        return items.item(item).category == data::ItemRecord::Weapon;
    });
    take_in_hand(held != put_on_.rend() ? *held : own_weapon_, items);
    moved = true;
}

// shortcut: a weapon that shoots magic stays what it shoots with once it has been in its hand, and one whose record
// gives it no melee weapon does not strike with one of its script; no script of the game does either.
void Actor::take_in_hand(std::uint16_t number, const data::ItemTable& items) {
    constexpr std::uint16_t melee = 0;
    if (number == creature.weapon) {
        return;
    }
    creature.weapon = number;
    if (number == 0 || number > items.count()) {
        return;
    }
    const auto& weapon = items.item(number);
    if (weapon.kind == shoots_magic) {
        take_magic_weapon(weapon);
    } else if (const auto& attack = life.melee_attack(); weapon.kind == melee && attack) {
        weapon_item_ = &weapon;
        weapon_ = rules_.weapon(weapon);
        weapon_condition_.reset();
        creature.reach = static_cast<float>(weapon.reach);
        life.set_melee_reach(creature.reach);
        auto with = *attack;
        with.who.weapon = number;
        with.who.stance = weapon.stance;
        with.who.claws = weapon.has(data::ItemRecord::Claw);
        with.who.bites = weapon.has(data::ItemRecord::Bite);
        life.set_melee_attack(with);
    }
}

void Actor::hold() {
    const auto ranged = creature.ranged_weapon;
    const auto is_in_weapon_hand = [&](const level::Attachment& one) {
        return one.item == ranged && one.socket == level::RightHand;
    };
    const bool has_weapon_in_hand = std::ranges::any_of(creature.gear, is_in_weapon_hand) ||
                                    std::ranges::any_of(creature.put_away, is_in_weapon_hand);
    const bool in_hand = life.holds_ranged();
    if (missile_ == ranged) {
        show(ranged, life.holds_missile() && (in_hand || !has_weapon_in_hand));
    } else {
        show(ranged, in_hand);
        show(missile_, life.holds_missile());
    }
    show(creature.weapon, !in_hand || !has_weapon_in_hand);
}


data::CreatureState Actor::state() const {
    auto state = life.state();
    state.object = creature.object;
    state.hit_points = hit_points_;
    state.holds = holds;
    state.shield_condition = shield_condition_;
    state.weapon_condition = weapon_condition_;
    state.second_weapon_condition = second_weapon_condition_;
    return state;
}

void Actor::wear_shield(std::int32_t condition) {
    if (condition == rules::condition_of(*shield_, shield_condition_)) {
        return;
    }
    shield_condition_ = condition;
    fighter_.shield_left = rules::percent_left(*shield_, condition);
    if (condition > 0 || rules_.is_steam_version()) {
        return;
    }
    std::erase(creature.worn, shield_item_);
    std::erase_if(creature.gear, [&](const level::Attachment& gear) { return gear.item == shield_item_; });
    creature.shield = fighter_.shield = 0;
    life.set_shield_chance(0);
    shield_ = nullptr;
    moved = true;
}

void Actor::resume(const data::CreatureState& was) {
    hit_points_ = std::clamp(was.hit_points, 1, max_hit_points_);
    if (shield_ != nullptr && was.shield_condition) {
        wear_shield(rules::condition_of(*shield_, was.shield_condition));
    }
    if (weapon_item_ != nullptr && was.weapon_condition) {
        set_weapon_condition(rules::condition_of(*weapon_item_, was.weapon_condition), false);
    }
    if (second_weapon_item_ != nullptr && was.second_weapon_condition) {
        set_weapon_condition(rules::condition_of(*second_weapon_item_, was.second_weapon_condition), true);
    }
    life.resume(was);
    if (life.dead()) {
        holds = was.holds;
        action_ = level::creature_action::die;
    } else if (was.action != action_) {
        action_ = level::creature_action::stand;
    }
    creature.position = life.position();
    creature.heading = life.heading();
    moved = true;
}

std::optional<rules::AttackResult> Actor::be_struck(const rules::CombatRules& combat_rules,
                                                    const rules::Fighter& attacker, const rules::Weapon& weapon,
                                                    const rules::Fighter& defender, const std::optional<float>& beyond,
                                                    std::uint32_t by, bool hurts_protected) {
    const bool spared = life.script() != nullptr && !life.script()->can_be_struck();
    if (!life.be_struck(by, hurts_protected)) {
        return spared ? std::nullopt : std::optional(rules::AttackResult{rules::AttackResult::Outcome::Absorbed});
    }
    const auto result = beyond ? combat_rules.resolve_missile(attacker, weapon, defender, *beyond, random_)
                               : combat_rules.resolve_attack(attacker, weapon, defender, random_);
    // A missile wears a shield in the Steam release alone (`0042d9b0`; 1.5C `00428ba0` wears none).
    if (!beyond || combat_rules.is_steam_version()) {
        wear_shield(result);
    }
    const bool is_from_big_body =
        !attacker.is_player && !beyond && rules::is_felt_when_stopped(attacker.body_type);
    if (result.damage > 0) {
        was_hurt_by_player_ = was_hurt_by_player_ || attacker.is_player;
        lose(result.damage, is_from_big_body);
    } else if (is_from_big_body && result.has_sparks()) {
        is_in_pain_ = true;
        if (const auto stagger =
                combat_rules.stagger({0, hit_points_, max_hit_points_}, false, creature.body_type, random_)) {
            life.stagger(stagger->seconds, stagger->severity);
        }
    }
    if (combat_rules.roll_instant_counter(result, random_)) {
        life.counter();
    }
    return result;
}

int Actor::crush(bool heavy) {
    return life.can_be_hurt() ? lose(crushing_.damage(heavy, random_)) : 0;
}

void Actor::die() {
    life.die();
    life.attack_sounds.start(rules::fall_sounds(creature.body_type));
    status_rules_.die(life.status_effects);
    life.set_corpse_time(rules::corpse_duration(steam_loot_));
    search_timer_ = search_delay;
    died_ = true;
    moved = true;
}

int Actor::lose(std::int32_t hit_points, bool is_from_big_body) {
    hit_points = status_rules_.absorb_with_aura(life.status_effects, hit_points);
    if (hit_points <= 0) {
        return 0;
    }
    hit_points_ -= hit_points;
    hurt_ = true;
    is_in_pain_ = true;
    if (hit_points_ <= 0) {
        die();
        return hit_points;
    }
    status_rules_.wake(life.status_effects);
    if (life.casting().bears(hit_points, max_hit_points_)) {
        steady_timer_ = rules_.seconds_recently_hurt();
        return hit_points;
    }
    const bool recently_hurt =
        std::exchange(steady_timer_, rules_.seconds_recently_hurt()) > 0.0F && !is_from_big_body;
    const auto reaction =
        rules_.hit_reaction({hit_points, hit_points_, max_hit_points_}, recently_hurt, creature.body_type, random_);
    if (reaction.stagger) {
        if (!rules_.is_steam_version()) {
            life.casting().stop();
        }
        life.stagger(reaction.stagger->seconds, reaction.stagger->severity);
    } else if (reaction.slight && random_below(random_, 3) == 0) {
        life.step_back();
    }
    return hit_points;
}

int Actor::be_hurt(std::int32_t damage, bool is_by_player, bool felt, bool bleeds) {
    if (damage <= 0 || !life.can_be_hurt()) {
        return 0;
    }
    was_hurt_by_player_ = was_hurt_by_player_ || is_by_player;
    const bool bled = hurt_;
    const int lost = lose(damage, felt);
    hurt_ = bled || (bleeds && lost > 0);
    return lost;
}

void Actor::wear_shield(const rules::AttackResult& result) {
    if (shield_ != nullptr && result.has_hit_shield() && !rules::has_magic_shield(life.status_effects)) {
        wear_shield(
            rules_.condition_after(result, {*shield_, rules::condition_of(*shield_, shield_condition_)}, random_));
    }
}

void Actor::set_weapon_condition(std::int32_t condition, bool second) {
    (second ? second_weapon_condition_ : weapon_condition_) = condition;
    (second ? second_weapon_ : weapon_).left = rules::percent_left(*weapon_item(second), condition);
}

void Actor::wear_weapon(const rules::AttackResult& result, const rules::Fighter& target, int armour, bool second) {
    const auto& item = *weapon_item(second);
    const auto was = rules::condition_of(item, second ? second_weapon_condition_ : weapon_condition_);
    if (const auto left = rules_.weapon_after(result, item, was, target, armour, random_); left != was) {
        set_weapon_condition(left, second);
    }
}

void Actor::take_poison_damage() {
    if (life.can_be_hurt() && --hit_points_ <= 0) {
        die();
    }
}

void Actor::heal(std::int32_t hit_points) {
    if (!life.dead()) {
        hit_points_ = std::min(hit_points_ + hit_points, max_hit_points_);
    }
}

void Actor::kill() {
    if (life.dead()) {
        return;
    }
    life.status_effects = {};
    hit_points_ = 1;
    lose(1000);
}

bool Actor::is_started() const {
    return animations_ != &no_animations;
}

void Actor::start(const model::AnimationSet& animations, float radius, double now) {
    animations_ = &animations;
    life.set_radius(radius);
    initial_playback_.play(animations, creature_stance::at_ease, 0.0);
    if (action_ == level::creature_action::stand) {
        playback_ = initial_playback_;
        return;
    }
    // Start the animation in the past, so that it is already in the pose: the blend-in is over, and so is the fall of
    // a corpse.
    const double already = life.dead() ? 10.0 : 1.0;
    act(playback_, animations, *actions_, action_, {creature.body_type, creature.mirrored}, now - already);
}

Fellow Actor::to_fellow() const {
    const auto& behaviour = life.behaviour();
    return {creature.number,           creature.kind,      life.position(), life.body_height(), hit_points_,
            is_seen() && !life.dead(), behaviour.provoked, behaviour.ally,  life.body().radius, life.gone()};
}

Target Actor::to_target() const {
    return {.feet = life.position(),
            .body = {life.body().radius, life.body_height()},
            .strikes = life.strikes(),
            .foe = life.target(),
            .number = creature.number,
            .record_radius = life.record_radius()};
}

void Actor::update(float seconds, double now, const Paths& paths, std::int32_t level, WorldFlags& flags,
                   const std::optional<Target>& target, std::span<const Fellow> others,
                   const std::optional<Target>& untargeted_player, bool held) {
    const bool was_seen = is_seen();
    const auto body = life.body();
    crushing_.update(seconds);
    steady_timer_ -= seconds;
    search_timer_ -= seconds;
    if (life.dead() && !holds.empty()) {
        life.set_corpse_time(rules::corpse_duration(steam_loot_));
    }
    life.attack_sounds.pass_time(seconds);
    life.update(seconds, {paths, level, flags, random_, target, others, untargeted_player, held});
    if ((missile_ != 0 || magic_weapon_ != 0) && !life.dead()) {
        hold();
    }
    if (!life.dead() &&
        (life.status_effects.has(data::Condition::Frozen) || life.status_effects.has(data::Condition::InVines))) {
        playback_.wait(seconds);
    }
    const Performer performer{creature.body_type, creature.mirrored,
                              life.hovers()   ? creature_stance::hovering
                              : life.fights() ? creature_stance::fighting
                                              : creature_stance::at_ease};
    if (const auto next = life.take_action()) {
        action_ = *next;
        if (action_ == level::creature_action::die) {
            playback_.let_go(now, release_ease);
        }
        const auto does = [&](std::size_t number) {
            const float chance = static_cast<float>(random_below(random_, 100)) / 100.0F;
            return act(playback_, *animations_, *actions_, number, performer, now, chance, life.action_rate());
        };
        // Some body types have no combat walk.
        const bool played =
            does(action_) || (action_ == level::creature_action::combat_walk && does(level::creature_action::walk));
        const auto* base = playback_.find(model::Playback::Role::Base);
        done_at_ = played && base != nullptr ? base->ends : now;
    }
    if (done_at_ && *done_at_ <= now) {
        done_at_.reset();
        life.finish(action_);
    }
    simulation::update(playback_, *animations_, *actions_, performer, now);
    if (life.position() != creature.position || life.heading() != creature.heading || is_seen() != was_seen ||
        life.body() != body) {
        creature.position = life.position();
        creature.heading = life.heading();
        moved = true;
    }
}

formats::Vec3 Actor::middle() const {
    return creature.position + formats::Vec3{0.0F, life.body().height / 2.0F, 0.0F};
}

void Actor::add_to_obstacles(Obstacles& obstacles) const {
    if (is_seen() && !life.dead()) {
        obstacles.set_creature(creature.number, life.body(), creature.position);
    } else {
        obstacles.drop_creature(creature.number);
    }
}

} // namespace odl::simulation
