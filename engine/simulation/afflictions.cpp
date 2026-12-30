#include "engine/simulation/blow_effects.h"
#include "engine/simulation/simulation.h"

#include "engine/rules/dice.h"
#include "engine/rules/spells.h"

#include <algorithm>
#include <array>
#include <utility>

// What blows, spells and time do to the leader and to the creatures (docs/systems/statuses.md).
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
    return who.actor != nullptr ? who.actor->most_hit_points() : fights_->most_hit_points(*leader_->character);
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
                .resistances = fights_->resistances(character, *items_, characters_->races.at(character.race)),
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
    auto fighter = who.actor != nullptr ? who.actor->fighter() : fights_->member(*leader_->character, *items_);
    fighter.guards = (who.actor != nullptr ? who.actor->life.guards() : leader_->guards()) &&
                     is_at_the_guard_of(side(who), struck_from, half_the_arc);
    return fighter;
}

Simulation::Attack Simulation::weighed(Attack attack) {
    if (!affliction_rules_) {
        return attack;
    }
    const auto& of_striker = afflictions_of(attack.by);
    const auto& of_target = afflictions_of(attack.on);
    affliction_rules_->weigh(attack.striker, of_striker, attack.target, of_target, attack.missile, random_);
    attack.avenged = of_target.has(Status::Vengeance);
    if (const auto touch = attack.missile ? std::nullopt : affliction_rules_->touch_weapon(of_striker)) {
        auto effect = spell_rules_->effect(touch->spell);
        effect.grows = true;
        attack.weapon.harm = spell_rules_->grown(touch->harm, effect, spell_caster(attack.by, effect));
    }
    return attack;
}

rules::Touch Simulation::touch_of(Somebody who) {
    const auto grown = [&](float base, float step, int level) {
        rules::SpellEffect effect;
        effect.level = level;
        effect.grows = true;
        effect.skill = fights_->is_steam_version() ? 18 : 30;
        return spell_rules_->grown(rules::Growing{base, step}, effect, spell_caster(who, effect));
    };
    return {.chill = grown(5, 2, 1), .burn = grown(10, 10, 2), .strength = grown(2, 10, 2)};
}

void Simulation::see_to(const Attack& attack, const rules::Blow& blow) {
    const auto by = side(attack.by);
    const auto on = side(attack.on);
    if (blow.throws_sparks()) {
        blow_effects_.push_back(sparks_between(by, on, blow.meets_shield()));
    }
    if (!affliction_rules_) {
        if (const auto kind = rules::hit_effect_of(attack.item, attack.striker); kind && blow.shows_hit_effect()) {
            blow_effects_.push_back(hit_effect_between(by, on, *kind));
        }
        return;
    }
    auto& of_striker = afflictions_of(attack.by);
    auto& of_target = afflictions_of(attack.on);
    auto effect = rules::strike_effect_of(
        attack.item, attack.striker,
        attack.missile ? rules::StrikeEffect{}
                       : affliction_rules_->weapon_spell(of_striker.enchantment.spell).effect);
    if (blow.harm > 0) {
        const bool heals = fights_->is_steam_version() && attack.striker.member && !attack.missile &&
                           of_striker.has(Status::Bloodlust);
        const auto taken = affliction_rules_->hit(
            of_target, being_of(attack.on), of_striker, being_of(attack.by),
            {attack.item, effect, blow.force, attack.missile, attack.missile ? rules::Touch{} : touch_of(attack.by)},
            random_);
        effect = taken.shown;
        if (heals) {
            heal(attack.by, affliction_rules_->healing_of_bloodlust(blow.harm, random_));
        }
        if (taken.kills) {
            hurt(attack.on, most_hit_points_of(attack.on), attack.by);
        }
    }
    if (const auto kind = rules::effect_kind_of(effect); kind && blow.shows_hit_effect()) {
        blow_effects_.push_back(hit_effect_between(by, on, *kind));
    }
    if (attack.on.actor != nullptr && attack.on.actor->life.script() == nullptr) {
        of_target.flees = 0;
    }
    if (blow.meets_shield() && !attack.missile && of_target.has(Status::SpittingShield)) {
        spit_at(attack);
    }
    if (attack.avenged && blow.harm > 0) {
        hurt(attack.by, affliction_rules_->harm_of_vengeance(blow.harm, random_), std::nullopt);
    }
}

void Simulation::spit_at(const Attack& attack) {
    constexpr std::uint16_t of_the_shield = 118;
    constexpr std::uint8_t shown = 95;
    auto effect = spell_rules_->effect(of_the_shield);
    effect.level = 5;
    effect.grows = fights_->is_steam_version();
    const int harm = rules::roll(
        spell_rules_->grown(affliction_rules_->harm_of_a_spitting_shield(), effect, spell_caster(attack.on, effect)),
        random_);
    const auto from = side(attack.on);
    const auto to = side(attack.by);
    hurt(attack.by, harm, attack.on);
    blow_effects_.push_back(hit_effect_between(from, to, shown));
    push(attack.by, way_towards(from.feet, to.feet) *
                        rules::push_of({rules::Blow::End::Hit, harm, harm}, attack.target, attack.striker));
}

int Simulation::hurt(Somebody on, std::int32_t harm, std::optional<Somebody> by, bool felt, bool bleeds) {
    const bool avenged = by && affliction_rules_ && afflictions_of(on).has(Status::Vengeance);
    int lost = 0;
    if (on.actor != nullptr) {
        lost = on.actor->be_hurt(harm, by && by->actor == nullptr, felt, bleeds);
    } else if (harm > 0) {
        lost = leader_->lose(harm, *fights_, felt);
        if (lost > 0 && bleeds) {
            blow_effects_.push_back(blood_of(side(on), kinds_of_blood.front()));
        }
    }
    if (avenged && lost > 0) {
        hurt(*by, affliction_rules_->harm_of_vengeance(lost, random_), std::nullopt);
    }
    return lost;
}

void Simulation::heal(Somebody who, std::int32_t hit_points) {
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
        turn_on(*who.actor, *by->actor);
    } else {
        who.actor->life.be_struck();
    }
}

void Simulation::stop_hiding(Somebody who) {
    if (affliction_rules_ && fights_->is_steam_version()) {
        std::erase_if(afflictions_of(who).statuses, [](const data::Afflictions::Given& given) {
            return given.status == Status::Sneaking || given.status == Status::Unseen;
        });
    }
}

void Simulation::suffer(Somebody who, float seconds) {
    auto& on = afflictions_of(who);
    const bool was_owned = on.owner.has_value();
    const auto passed = affliction_rules_->pass(on, being_of(who), seconds, random_);
    if (passed.harm > 0) {
        hurt(who, passed.harm, std::nullopt, true);
    }
    if (who.actor == nullptr) {
        if (passed.poisoned) {
            leader_->suffer_poison();
        }
        until_cough_ = on.has(Condition::Ill) ? until_cough_ - seconds : 0.0F;
        if (on.has(Condition::Ill) && until_cough_ <= 0.0F) {
            leader_->cough();
            until_cough_ = rules::seconds_to_a_cough(random_);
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
    actor.life.be_disposed(
        {!rules::fights(on), on.has(Condition::Insane), on.has(Status::Hated)});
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
