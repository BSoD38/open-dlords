#include "engine/simulation/hit_effects.h"
#include "engine/simulation/simulation.h"

#include "engine/rules/dice.h"
#include "engine/rules/spells.h"

#include <algorithm>
#include <array>
#include <utility>

// What attacks, spells and time do to the leader and to the creatures (docs/systems/statuses.md).
namespace odl::simulation {

using data::Condition;
using data::Status;
using formats::Vec3;

std::optional<Simulation::Somebody> Simulation::somebody(std::optional<std::uint32_t> number) {
    if (!number) {
        return std::nullopt;
    }
    if (*number == level::first_party_member) {
        return leader_ && leader_->character != nullptr ? std::optional(Somebody{}) : std::nullopt;
    }
    auto* actor = actor_with(*number);
    return actor != nullptr ? std::optional(Somebody{actor}) : std::nullopt;
}

data::Afflictions& Simulation::afflictions_of(Somebody who) {
    return who.actor != nullptr ? who.actor->life.afflictions : leader_->character->afflictions;
}

bool Simulation::lives(Somebody who) const {
    return who.actor != nullptr ? who.actor->is_seen() && !who.actor->life.dead() : !leader_->dead();
}

std::int32_t Simulation::most_hit_points_of(Somebody who) const {
    return who.actor != nullptr ? who.actor->most_hit_points() : combat_rules_->most_hit_points(*leader_->character);
}

Side Simulation::side(Somebody who) const {
    return who.actor != nullptr ? simulation::side_of(*who.actor) : simulation::side_of(*leader_);
}

rules::Being Simulation::being_of(Somebody who) const {
    // Monsters of these types are not made of flesh.
    constexpr std::array bloodless{2, 3, 4, 15};
    if (who.actor == nullptr) {
        const auto& character = *leader_->character;
        const auto& body = leader_->movement.body();
        return {.member = true,
                .level = character.level,
                .hit_points = character.hit_points,
                .resistances = combat_rules_->resistances(character, *items_, characters_->races.at(character.race)),
                .spellfire = spell_book_->power(character, {}).spellfire,
                .body_type = leader_->body_type(),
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
                       .height = actor.life.tall()};
    std::ranges::copy(kind.resistances, being.resistances.begin());
    return being;
}

rules::Fighter Simulation::fighter_of(Somebody who, const Vec3& struck_from, float half_the_arc) const {
    auto fighter = who.actor != nullptr ? who.actor->fighter() : combat_rules_->member(*leader_->character, *items_);
    fighter.guards = (who.actor != nullptr ? who.actor->life.guards() : leader_->guards()) &&
                     is_at_the_guard_of(side(who), struck_from, half_the_arc);
    return fighter;
}

Simulation::Attack Simulation::adjusted_by_statuses(Attack attack) {
    if (!affliction_rules_) {
        return attack;
    }
    const auto& of_attacker = afflictions_of(attack.by);
    const auto& of_target = afflictions_of(attack.on);
    affliction_rules_->weigh(attack.attacker, of_attacker, attack.target, of_target, attack.missile, random_);
    attack.avenged = of_target.has(Status::Vengeance);
    if (const auto touch = attack.missile ? std::nullopt : affliction_rules_->touch_weapon(of_attacker)) {
        auto effect = spell_rules_->effect(touch->spell);
        effect.grows = true;
        attack.weapon.damage = spell_rules_->grown(touch->damage, effect, spell_caster(attack.by, effect));
    }
    return attack;
}

rules::Touch Simulation::touch_of(Somebody who) {
    const auto grown = [&](float base, float step, int level) {
        rules::SpellEffect effect;
        effect.level = level;
        effect.grows = true;
        effect.skill = combat_rules_->is_steam_version() ? 18 : 30;
        return spell_rules_->grown(rules::Growing{base, step}, effect, spell_caster(who, effect));
    };
    return {.chill = grown(5, 2, 1), .burn = grown(10, 10, 2), .strength = grown(2, 10, 2)};
}

void Simulation::apply_side_effects(const Attack& attack, const rules::AttackResult& result) {
    const auto by = side(attack.by);
    const auto on = side(attack.on);
    if (result.throws_sparks()) {
        effect_launches_.push_back(sparks_between(by, on, result.meets_shield()));
    }
    if (!affliction_rules_) {
        if (const auto kind = rules::hit_effect_of(attack.item, attack.attacker); kind && result.shows_hit_effect()) {
            effect_launches_.push_back(hit_effect_between(by, on, *kind));
        }
        return;
    }
    auto& of_attacker = afflictions_of(attack.by);
    auto& of_target = afflictions_of(attack.on);
    auto effect = rules::strike_effect_of(
        attack.item, attack.attacker,
        attack.missile ? rules::StrikeEffect{} : affliction_rules_->weapon_spell(of_attacker.enchantment.spell).effect);
    if (result.damage > 0) {
        const bool heals = combat_rules_->is_steam_version() && attack.attacker.member && !attack.missile &&
                           of_attacker.has(Status::Bloodlust);
        const auto taken = affliction_rules_->hit(
            of_target, being_of(attack.on), of_attacker, being_of(attack.by),
            {attack.item, effect, result.force, attack.missile, attack.missile ? rules::Touch{} : touch_of(attack.by)},
            random_);
        effect = taken.shown;
        if (heals) {
            heal(attack.by, affliction_rules_->healing_of_bloodlust(result.damage, random_));
        }
        if (taken.kills) {
            hurt(attack.on, most_hit_points_of(attack.on), attack.by);
        }
    }
    if (const auto kind = rules::effect_kind_of(effect); kind && result.shows_hit_effect()) {
        effect_launches_.push_back(hit_effect_between(by, on, *kind));
    }
    if (attack.on.actor != nullptr && attack.on.actor->life.script() == nullptr) {
        of_target.flees = 0;
    }
    if (result.meets_shield() && !attack.missile && of_target.has(Status::SpittingShield)) {
        spit_at(attack);
    }
    if (attack.avenged && result.damage > 0) {
        hurt(attack.by, affliction_rules_->vengeance_damage(result.damage, random_), std::nullopt);
    }
}

void Simulation::spit_at(const Attack& attack) {
    constexpr std::uint16_t of_the_shield = 118;
    constexpr std::uint8_t shown = 95;
    auto effect = spell_rules_->effect(of_the_shield);
    effect.level = 5;
    effect.grows = combat_rules_->is_steam_version();
    const int damage = rules::roll(
        spell_rules_->grown(affliction_rules_->spitting_shield_damage(), effect, spell_caster(attack.on, effect)),
        random_);
    const auto from = side(attack.on);
    const auto to = side(attack.by);
    hurt(attack.by, damage, attack.on);
    effect_launches_.push_back(hit_effect_between(from, to, shown));
    push(attack.by,
         way_towards(from.feet, to.feet) *
             rules::push_of({rules::AttackResult::Outcome::Hit, damage, damage}, attack.target, attack.attacker));
}

int Simulation::hurt(Somebody on, std::int32_t damage, std::optional<Somebody> by, bool felt, bool bleeds) {
    const bool avenged = by && affliction_rules_ && afflictions_of(on).has(Status::Vengeance);
    int lost = 0;
    if (on.actor != nullptr) {
        lost = on.actor->be_hurt(damage, by && by->actor == nullptr, felt, bleeds);
    } else if (damage > 0) {
        lost = leader_->lose(damage, *combat_rules_, felt);
        if (lost > 0 && bleeds) {
            effect_launches_.push_back(blood_of(side(on), kinds_of_blood.front()));
        }
    }
    if (avenged && lost > 0) {
        hurt(*by, affliction_rules_->vengeance_damage(lost, random_), std::nullopt);
    }
    return lost;
}

void Simulation::heal(Somebody who, std::int32_t hit_points) {
    if (events_ != nullptr && events_->stops_healing()) {
        return;
    }
    if (who.actor != nullptr) {
        who.actor->heal(hit_points);
    } else if (!leader_->dead()) {
        auto& left = leader_->character->hit_points;
        left = std::max(left, std::min(left + hit_points, most_hit_points_of(who)));
    }
}

void Simulation::push(Somebody who, const Vec3& velocity) {
    if (who.actor != nullptr) {
        who.actor->life.push(velocity);
    } else {
        leader_->movement.push(velocity);
    }
}

// 1.5C `0041cdc0`, Steam `00427730`.
void Simulation::provoke(Somebody who, std::optional<Somebody> by) {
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

void Simulation::stop_hiding(Somebody who) {
    if (affliction_rules_ && combat_rules_->is_steam_version()) {
        std::erase_if(afflictions_of(who).statuses, [](const data::Afflictions::Given& given) {
            return given.status == Status::Sneaking || given.status == Status::Unseen;
        });
    }
}

void Simulation::suffer(Somebody who, float seconds) {
    auto& on = afflictions_of(who);
    const bool was_owned = on.owner.has_value();
    const auto passed = affliction_rules_->pass(on, being_of(who), seconds, random_);
    if (passed.damage > 0) {
        hurt(who, passed.damage, std::nullopt, true);
    }
    if (who.actor == nullptr) {
        if (passed.poisoned) {
            leader_->suffer_poison();
        }
        return;
    }
    auto& actor = *who.actor;
    if (passed.poisoned) {
        actor.suffer_poison();
    }
    if (was_owned && !on.owner) {
        actor.life.side_with_party(false);
    }
    actor.life.set_disposition({!rules::fights(on), on.has(Condition::Insane), on.has(Status::Hated)});
}

void Simulation::pass_the_time_of_afflictions(float seconds) {
    if (!affliction_rules_) {
        return;
    }
    if (leader_ && leader_->character != nullptr && !leader_->dead()) {
        suffer({}, seconds);
    }
    const bool pools_fill = (until_pools_fill_ -= seconds) <= 0.0F;
    until_pools_fill_ += pools_fill ? rules::seconds_to_give_back : 0.0F;
    for (auto& actor : actors_) {
        if (actor.life.dead() || actor.life.gone()) {
            continue;
        }
        actor.until_unrationed -= seconds;
        if (pools_fill) {
            rules::give_back(actor.pool, actor.kind());
        }
        suffer({&actor}, seconds);
    }
}

} // namespace odl::simulation
