#include "engine/simulation/hit_effects.h"
#include "engine/simulation/simulation.h"

#include "engine/rules/attack_exceptions.h"
#include "engine/rules/dice.h"
#include "engine/rules/spells.h"

#include <algorithm>
#include <array>
#include <utility>

// What attacks, spells and time do to the player and to the creatures (docs/systems/statuses.md).
namespace odl::simulation {

using data::Condition;
using data::Status;
using formats::Vec3;

std::optional<Simulation::Combatant> Simulation::find_combatant(std::optional<std::uint32_t> number) {
    if (!number) {
        return std::nullopt;
    }
    if (*number == level::player_number) {
        return player_ && player_->character != nullptr ? std::optional(Combatant{}) : std::nullopt;
    }
    auto* actor = actor_with(*number);
    return actor != nullptr ? std::optional(Combatant{actor}) : std::nullopt;
}

data::StatusEffects& Simulation::statuses_of(Combatant who) {
    return who.actor != nullptr ? who.actor->life.status_effects : player_->character->status_effects;
}

bool Simulation::lives(Combatant who) const {
    return who.actor != nullptr ? who.actor->is_seen() && !who.actor->life.dead() : !player_->dead();
}

std::int32_t Simulation::max_hit_points_of(Combatant who) const {
    return who.actor != nullptr ? who.actor->max_hit_points() : combat_rules_->max_hit_points(*player_->character);
}

Side Simulation::side(Combatant who) const {
    return who.actor != nullptr ? simulation::side_of(*who.actor) : simulation::side_of(*player_);
}

rules::Being Simulation::being_of(Combatant who) const {
    // Monsters of these types are not made of flesh.
    constexpr std::array bloodless{2, 3, 4, 15};
    if (who.actor == nullptr) {
        const auto& character = *player_->character;
        const auto& body = player_->movement.body();
        return {.is_player = true,
                .level = character.level,
                .hit_points = character.hit_points,
                .resistances = combat_rules_->resistances(character, *items_, characters_->races.at(character.race)),
                .spellfire = spell_book_->power(character, {}).spellfire,
                .body_type = player_->body_type(),
                .radius = body.radius,
                .height = body.height};
    }
    const auto& actor = *who.actor;
    const auto& kind = actor.kind();
    rules::Being being{.level = actor.level(),
                       .hit_points = actor.life.dead() ? 0 : actor.hit_points(),
                       .untouchable = !actor.life.can_be_hurt(),
                       .bleeds = std::ranges::find(bloodless, kind.type) == bloodless.end(),
                       .kind = actor.creature.kind,
                       .body_type = actor.creature.body_type,
                       .radius = actor.life.record_radius(),
                       .height = actor.life.body_height()};
    std::ranges::copy(kind.resistances, being.resistances.begin());
    return being;
}

rules::Fighter Simulation::fighter_of(Combatant who, const Vec3& hit_origin, float half_arc) const {
    auto fighter =
        who.actor != nullptr ? who.actor->fighter() : combat_rules_->player_fighter(*player_->character, *items_);
    fighter.guards = (who.actor != nullptr ? who.actor->life.guards() : player_->guards()) &&
                     is_within_guard(side(who), hit_origin, half_arc);
    return fighter;
}

Simulation::Attack Simulation::adjusted_by_statuses(Attack attack) {
    if (!status_rules_) {
        return attack;
    }
    const auto& attacker_statuses = statuses_of(attack.by);
    const auto& target_statuses = statuses_of(attack.on);
    status_rules_->weigh(attack.attacker, attacker_statuses, attack.target, target_statuses, attack.missile, random_);
    attack.avenged = target_statuses.has(Status::Vengeance);
    if (const auto touch = attack.missile ? std::nullopt : status_rules_->touch_weapon(attacker_statuses)) {
        auto effect = spell_rules_->effect(touch->spell);
        effect.scales = true;
        const int damage =
            spell_rules_->grown(rules::roll(touch->damage, random_), effect, spell_caster(attack.by, effect));
        attack.weapon.damage = {.base = static_cast<std::uint32_t>(damage)};
    }
    return attack;
}

std::optional<rules::AttackResult> Simulation::resolve(const Attack& attack, const std::optional<float>& beyond) {
    using Outcome = rules::AttackException::Outcome;
    auto& target = *attack.on.actor;
    const auto* script = target.life.script();
    const auto by = side(attack.by).number;
    // The game tests first whether the creature can be hit at all.
    const auto exception = script == nullptr || script->can_be_struck()
                               ? rules::attack_exception({.script = script != nullptr ? script->number() : 0,
                                                          .monster = target.creature.kind,
                                                          .item = items_->number_of(attack.item),
                                                          .is_by_player = attack.by.actor == nullptr,
                                                          .is_missile = attack.missile})
                               : rules::AttackException{};
    if (exception.outcome != Outcome::Usual) {
        if (exception.outcome == Outcome::Noticed) {
            target.life.be_struck(by);
        }
        return std::nullopt;
    }
    if (exception.flag) {
        flags_->set(events_ != nullptr ? events_->segment() : 0, *exception.flag, 1);
    }
    auto attacker = attack.attacker;
    auto weapon = attack.weapon;
    // 1.5C `00426d60`, Steam `0042b0d0`. A missile gains nothing by the type of its target.
    const bool is_made_against_type =
        !attack.missile && (attack.item.effective_against >> (target.kind().type & 0x1FU) & 1U) != 0;
    if (exception.is_empowered || is_made_against_type) {
        combat_rules_->empower(attacker, weapon);
    }
    const int before = target.hit_points();
    auto result = target.be_struck(*combat_rules_, attacker, weapon, attack.target, beyond, by,
                                   exception.hurts_protected);
    if (result) {
        result->lost = before - target.hit_points();
        if (result->lost > 0) {
            clear_target_after_kill(attack.by, target);
        }
    }
    return result;
}

rules::Touch Simulation::touch_of(Combatant who) {
    const auto scaled = [&](const rules::TouchGrowth& growth) {
        rules::SpellEffect effect;
        effect.level = growth.level;
        effect.scales = true;
        effect.skill = combat_rules_->is_steam_version() ? 18 : 30;
        return spell_rules_->scaled(growth.value, effect, spell_caster(who, effect));
    };
    return {.chill = scaled(rules::touch_chill),
            .burn = scaled(rules::touch_burn),
            .strength = scaled(rules::touch_strength)};
}

void Simulation::apply_side_effects(const Attack& attack, const rules::AttackResult& result) {
    const auto by = side(attack.by);
    const auto on = side(attack.on);
    if (result.has_sparks()) {
        effect_launches_.push_back(sparks_between(by, on, result.has_hit_shield()));
    }
    if (!status_rules_) {
        if (const auto kind = rules::hit_effect_of(attack.item, attack.attacker); kind && result.has_hit_effect()) {
            effect_launches_.push_back(hit_effect_between(by, on, *kind));
        }
        play_impact(attack, result, rules::hit_effect_of(attack.item, attack.attacker).has_value());
        report(attack, result, false);
        return;
    }
    bool killed = false;
    auto& attacker_statuses = statuses_of(attack.by);
    auto& target_statuses = statuses_of(attack.on);
    auto effect = rules::strike_effect_of(
        attack.item, attack.attacker,
        attack.missile ? rules::StrikeEffect{}
                       : status_rules_->weapon_spell(attacker_statuses.enchantment.spell).effect);
    play_impact(attack, result, effect != rules::StrikeEffect{});
    if (result.damage > 0) {
        const bool heals = combat_rules_->is_steam_version() && attack.attacker.is_player && !attack.missile &&
                           attacker_statuses.has(Status::Bloodlust);
        const auto taken = status_rules_->hit(
            target_statuses, being_of(attack.on), attacker_statuses, being_of(attack.by),
            {attack.item, effect, result.force, attack.missile, attack.missile ? rules::Touch{} : touch_of(attack.by)},
            random_);
        effect = taken.shown;
        if (heals) {
            heal(attack.by, status_rules_->healing_of_bloodlust(result.damage, random_), true);
        }
        if (taken.kills) {
            hurt(attack.on, max_hit_points_of(attack.on), attack.by);
            killed = !lives(attack.on);
        }
    }
    if (const auto kind = rules::effect_kind_of(effect); kind && result.has_hit_effect()) {
        effect_launches_.push_back(hit_effect_between(by, on, *kind));
    }
    if (attack.on.actor != nullptr && attack.on.actor->life.script() == nullptr) {
        target_statuses.flees = 0;
    }
    if (result.has_hit_shield() && !attack.missile && target_statuses.has(Status::SpittingShield)) {
        spit_acid_at(attack);
    }
    if (attack.avenged && result.damage > 0) {
        hurt(attack.by, status_rules_->vengeance_damage(result.damage, random_), std::nullopt);
    }
    report(attack, result, killed);
}

// 1.5C `004ac060`, Steam `004c6270`.
void Simulation::report(Combatant by, Combatant on, HitReport::Kind kind, std::int32_t amount, bool critical) {
    const bool is_damage = kind == HitReport::Kind::Damage;
    const bool is_by_player = by.actor == nullptr;
    const bool is_shown = combat_rules_->is_steam_version() ? is_by_player || (is_damage && on.actor == nullptr)
                                                            : is_by_player && is_damage;
    if (!is_shown) {
        return;
    }
    const int left = on.actor != nullptr ? on.actor->hit_points() : player_->character->hit_points;
    hit_reports_.push_back(
        {kind, side(by).number, side(on).number, amount, std::max(left, 0), max_hit_points_of(on), critical});
}

void Simulation::report(const Attack& attack, const rules::AttackResult& result, bool killed) {
    using Outcome = rules::AttackResult::Outcome;
    using Kind = HitReport::Kind;
    if (result.lost > 0) {
        report(attack.by, attack.on, Kind::Damage, result.lost, result.critical || killed);
    } else if (result.says_block) {
        report(attack.by, attack.on, Kind::Blocked);
    } else if (result.outcome == Outcome::Missed) {
        report(attack.by, attack.on, Kind::Missed);
    } else if (result.outcome == Outcome::Dodged) {
        report(attack.by, attack.on, Kind::Dodged);
    } else if (result.outcome == Outcome::Parried) {
        report(attack.by, attack.on, Kind::Parried);
    }
}

void Simulation::spit_acid_at(const Attack& attack) {
    constexpr std::uint16_t shield_spell = 118;
    constexpr std::uint8_t shown = 95;
    auto effect = spell_rules_->effect(shield_spell);
    effect.level = 5;
    effect.scales = combat_rules_->is_steam_version();
    const int damage = spell_rules_->grown(rules::roll(status_rules_->spitting_shield_damage(), random_), effect,
                                           spell_caster(attack.on, effect));
    const auto from = side(attack.on);
    const auto to = side(attack.by);
    if (const int lost = hurt(attack.by, damage, attack.on); lost > 0) {
        report(attack.on, attack.by, HitReport::Kind::Damage, lost);
    }
    effect_launches_.push_back(hit_effect_between(from, to, shown));
    push(attack.by,
         direction_towards(from.feet, to.feet) *
             rules::push_of({rules::AttackResult::Outcome::Hit, damage, damage}, attack.target, attack.attacker));
}

int Simulation::hurt(Combatant on, std::int32_t damage, std::optional<Combatant> by, bool felt, bool bleeds) {
    const bool avenged = by && status_rules_ && statuses_of(on).has(Status::Vengeance);
    int lost = 0;
    if (on.actor != nullptr) {
        lost = on.actor->be_hurt(damage, by && by->actor == nullptr, felt, bleeds);
        if (by && lost > 0) {
            clear_target_after_kill(*by, *on.actor);
        }
    } else if (damage > 0) {
        lost = player_->lose(damage, *combat_rules_, felt);
        if (lost > 0 && bleeds) {
            effect_launches_.push_back(blood_of(side(on), kinds_of_blood.front()));
        }
    }
    if (avenged && lost > 0) {
        hurt(*by, status_rules_->vengeance_damage(lost, random_), std::nullopt);
    }
    return lost;
}

void Simulation::heal(Combatant who, std::int32_t hit_points, bool reported) {
    if (events_ != nullptr && events_->stops_healing()) {
        return;
    }
    if (who.actor != nullptr) {
        who.actor->heal(hit_points);
    } else if (!player_->dead()) {
        auto& left = player_->character->hit_points;
        left = std::max(left, std::min(left + hit_points, max_hit_points_of(who)));
        if (reported) {
            report(who, who, HitReport::Kind::Healed, hit_points);
        }
    }
}

void Simulation::push(Combatant who, const Vec3& velocity) {
    if (who.actor != nullptr) {
        who.actor->life.push(velocity);
    } else {
        player_->movement.push(velocity);
    }
}

// 1.5C `0041cdc0`, Steam `00427730`.
void Simulation::provoke(Combatant who, std::optional<Combatant> by) {
    if (who.actor == nullptr || !by || who == *by) {
        return;
    }
    if (by->actor != nullptr) {
        who.actor->life.be_struck(by->actor->creature.number);
        retaliate(*who.actor, *by->actor);
    } else {
        who.actor->life.be_struck();
    }
}

void Simulation::stop_hiding(Combatant who) {
    if (status_rules_ && combat_rules_->is_steam_version()) {
        std::erase_if(statuses_of(who).statuses, [](const data::StatusEffects::Given& given) {
            return given.status == Status::Sneaking || given.status == Status::Unseen;
        });
    }
}

void Simulation::update_statuses(Combatant who, float seconds) {
    auto& on = statuses_of(who);
    const bool was_owned = on.owner.has_value();
    const bool held = who.actor != nullptr && is_held(*who.actor);
    const bool is_wound = on.burn.sprite == 0;
    const auto result = status_rules_->update(on, being_of(who), seconds, random_, held);
    if (result.damage > 0) {
        if (!is_wound) {
            start_sound_of(who, spell_hit_sound());
        }
        hurt(who, result.damage, std::nullopt, true);
    }
    if (who.actor == nullptr) {
        if (result.poisoned) {
            player_->take_poison_damage();
        }
        return;
    }
    auto& actor = *who.actor;
    if (result.poisoned) {
        actor.take_poison_damage();
    }
    if (was_owned && !on.owner) {
        actor.life.side_with_player(false);
    }
    actor.life.set_disposition({!rules::fights(on), on.has(Condition::Insane), on.has(Status::Hated)});
}

// The events that stop healing do not stop this in either version.
void Simulation::regenerate_player(float seconds) {
    auto& character = *player_->character;
    const bool interrupted = player_->in_combat() || player_->casting().under_way() ||
                             (damage_stops_healing_ && player_->recently_damaged());
    character.hit_points +=
        combat_rules_->natural_healing(character, *items_, seconds, interrupted, player_->healing_clock);
}

void Simulation::update_all_statuses(float seconds) {
    if (!status_rules_) {
        return;
    }
    if (player_ && player_->character != nullptr && !player_->dead()) {
        update_statuses({}, seconds);
        if (!player_->dead()) {
            regenerate_player(seconds);
        }
    }
    const bool pools_fill = (regeneration_timer_ -= seconds) <= 0.0F;
    regeneration_timer_ += pools_fill ? rules::give_back_interval : 0.0F;
    for (auto& actor : actors_) {
        if (actor.life.dead() || actor.life.gone()) {
            continue;
        }
        actor.shared_cooldown_timer -= seconds;
        if (pools_fill) {
            rules::give_back(actor.pool, actor.kind());
        }
        update_statuses({&actor}, seconds);
    }
}

} // namespace odl::simulation
