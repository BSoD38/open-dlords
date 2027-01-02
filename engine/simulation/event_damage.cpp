#include "engine/simulation/hit_effects.h"
#include "engine/simulation/simulation.h"

#include "engine/data/scene_rules.h"
#include "engine/rules/dice.h"

#include <algorithm>
#include <cstddef>

// What the events of a segment do to the bodies that are there (docs/systems/event-instructions.md).
namespace odl::simulation {

using data::DamageType;
using formats::Vec3;

namespace {

constexpr std::int32_t heals = 10;

} // namespace

void Simulation::apply_events_to_player(float seconds) {
    if (events_->take_healing()) {
        fully_heal_player();
    }
    const auto exposures = events_->take_exposures();
    const auto restart_outside = [&](bool is_fire, float& left, float first) {
        if (std::ranges::find(exposures, is_fire, &SceneEvents::Exposure::is_fire) == exposures.end()) {
            left = first;
        }
    };
    restart_outside(false, pool_tick_timer_, first_pool_tick_delay);
    restart_outside(true, fire_tick_timer_, 0.0F);
    for (const auto& exposure : exposures) {
        apply_hazard_to_player(exposure, seconds);
    }
}

// 1.5C `00457816`, Steam `0046f660`.
void Simulation::fully_heal_player() {
    using rules::Cure;
    if (!player_ || player_->character == nullptr || player_->dead() || !combat_rules_) {
        return;
    }
    auto& character = *player_->character;
    character.hit_points = std::max(character.hit_points, combat_rules_->max_hit_points(character));
    character.mana = std::max(character.mana, combat_rules_->max_mana(character));
    if (!status_rules_ || events_->stops_healing()) {
        return;
    }
    for (const auto what : {Cure::Fear, Cure::Blindness, Cure::Poison, Cure::Silence, Cure::Disease, Cure::Illness,
                            Cure::Possession, Cure::Curse, Cure::Insanity}) {
        status_rules_->cure(character.status_effects, being_of({}), what);
    }
}

// 1.5C `00456200` and `004564c0`, Steam `0046a830` and `0046ef20`.
void Simulation::apply_hazard_to_player(const SceneEvents::Exposure& exposure, float seconds) {
    if (scene_rules_ == nullptr || !status_rules_ || !player_ || player_->character == nullptr) {
        return;
    }
    const auto& rows = exposure.is_fire ? scene_rules_->fires : scene_rules_->pools;
    if (exposure.row < 0 || static_cast<std::size_t>(exposure.row) >= rows.size()) {
        return;
    }
    const auto& hazard = rows[static_cast<std::size_t>(exposure.row)];
    // Only a fire that kills does anything to the dead: see `incinerate_player`.
    if (player_->dead() && !(exposure.is_fire && hazard.kind == data::FireKills)) {
        return;
    }
    auto& on = player_->character->status_effects;
    // shortcut: a pool that heals does not bring back the dead; have it do so once anything can.
    const bool restores = !exposure.is_fire && hazard.kind == data::PoolHeals;
    if (on.stone && !restores) {
        return;
    }
    auto& tick_timer = exposure.is_fire ? fire_tick_timer_ : pool_tick_timer_;
    if (tick_timer > seconds) {
        tick_timer -= seconds;
        return;
    }
    tick_timer = static_cast<float>(hazard.interval) / 1000.0F;
    const float strength =
        exposure.radius > 0.0F
            ? std::min(2.0F - length(player_->movement.feet() - exposure.centre) / exposure.radius, 1.0F)
            : 1.0F;
    if (strength <= 0.0F) {
        return;
    }
    const int rolled = rules::roll(hazard.damage, random_);
    const auto scaled = [&](int amount) { return static_cast<int>(static_cast<float>(amount) * strength); };
    const auto poison = [&] { status_rules_->poison(on, being_of({}), scaled(hazard.level), nullptr, false, random_); };
    if (!exposure.is_fire) {
        switch (hazard.kind) {
        case data::PoolHeals:
            player_->character->hit_points = max_hit_points_of({});
            on.stone = false;
            start_sound_of({}, heals);
            break;
        case data::PoolHurts:
            if (hurt({}, scaled(rolled), std::nullopt, false, false) > 0 && !player_->dead()) {
                constexpr std::int32_t scalds = 55;
                start_sound_of({}, scalds);
            }
            break;
        case data::PoolPoisons:
            poison();
            damage_player(scaled(rolled), DamageType::Poison);
            break;
        default: break;
        }
        return;
    }
    switch (hazard.kind) {
    case data::FireBurns: burn_player(scaled(rolled)); break;
    case data::UnlimitedFireRange: burn_player(rolled); break;
    case data::FireHeals:
        heal({}, rolled);
        start_sound_of({}, heals);
        break;
    case data::FirePoisons:
        poison();
        damage_player(scaled(rolled), DamageType::Gas);
        break;
    case data::FireKills: incinerate_player(); break;
    default: break;
    }
}

int Simulation::damage_player(int amount, DamageType type) {
    if (player_->dead()) {
        return 0;
    }
    const int left = status_rules_->resisted(amount, type, player_->character->status_effects, being_of({}), nullptr,
                                             false, random_);
    if (left > 0) {
        wear_player_equipment({rules::AttackResult::Outcome::Hit, left, left});
        hurt({}, left, std::nullopt, false, type == DamageType::Fire);
    }
    return left;
}

void Simulation::burn_player(int amount) {
    constexpr std::int32_t flares_up = 11;
    if (amount > 0) {
        start_sound(flares_up, player_->movement.feet());
    }
    auto& on = player_->character->status_effects;
    if (on.has(data::Status::FireProof)) {
        return;
    }
    const int taken = damage_player(amount, DamageType::Fire);
    if (taken > 0 && !player_->dead()) {
        const int strength = std::max(taken / 2, 1);
        status_rules_->burn(on, being_of({}),
                            {.left = std::min(0.25F * static_cast<float>(strength + 10), 5.0F),
                             .strength = strength,
                             .sprite = 110,
                             .place = {},
                             .size = 2048.0F,
                             .growth = 256.0F},
                            DamageType::Fire, random_);
    }
}

void Simulation::incinerate_player() {
    constexpr int damage = 32;
    if (!player_->dead()) {
        hurt({}, damage, std::nullopt, false, false);
    }
    if (!player_->dead()) {
        status_rules_->burn(
            player_->character->status_effects, being_of({}),
            {.left = 8.0F, .strength = damage, .sprite = 126, .place = {}, .size = 2048.0F, .growth = 512.0F},
            std::nullopt, random_);
        return;
    }
    // The place is in the game's code, for the dead of the shadow ruins, whatever they died of.
    constexpr std::int32_t shadow_ruins = 45;
    if (events_->segment() == shadow_ruins) {
        events_->move_player({std::nullopt, 1, {27392.0F, 256.0F, -19712.0F}, true});
    }
}

// 1.5C `0045a719`, Steam `00472805`.
void Simulation::push_away(const SceneEvents::Blast& blast) {
    if (!combat_rules_) {
        return;
    }
    const rules::AttackResult result{rules::AttackResult::Outcome::Hit, blast.strength, blast.strength};
    const auto reach = [&](Combatant who) {
        const auto feet = side(who).feet;
        if (lives(who) && !statuses_of(who).stone && length(feet - blast.centre) < blast.radius) {
            push(who, direction_towards(blast.centre, feet) *
                          rules::push_of(result, rules::no_attacker, fighter_of(who, blast.centre)));
        }
    };
    if (player_ && player_->character != nullptr) {
        reach({});
    }
    for (auto& actor : actors_) {
        if (actor.creature.object == 0 || id_of(actor.creature.object) != blast.spared) {
            reach({&actor});
        }
    }
}

} // namespace odl::simulation
