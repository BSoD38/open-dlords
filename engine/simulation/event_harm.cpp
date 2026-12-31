#include "engine/simulation/blow_effects.h"
#include "engine/simulation/simulation.h"

#include "engine/data/scene_rules.h"
#include "engine/rules/dice.h"

#include <algorithm>
#include <cstddef>

// What the events of a segment do to the bodies that are there (docs/systems/event-instructions.md).
namespace odl::simulation {

using data::HarmType;
using formats::Vec3;

void Simulation::see_to_the_member(float seconds) {
    if (events_->take_healing()) {
        make_the_leader_whole();
    }
    const auto exposures = events_->take_exposures();
    const auto start_anew_outside = [&](bool to_fire, float& left, float first) {
        if (std::ranges::find(exposures, to_fire, &SceneEvents::Exposure::to_fire) == exposures.end()) {
            left = first;
        }
    };
    start_anew_outside(false, until_pool_acts_, seconds_until_a_pool_acts);
    start_anew_outside(true, until_fire_acts_, 0.0F);
    for (const auto& exposure : exposures) {
        expose_the_leader(exposure, seconds);
    }
}

// 1.5C `00457816`, Steam `0046f660`.
void Simulation::make_the_leader_whole() {
    using rules::Cure;
    if (!leader_ || leader_->character == nullptr || leader_->dead() || !fights_) {
        return;
    }
    auto& member = *leader_->character;
    member.hit_points = std::max(member.hit_points, fights_->most_hit_points(member));
    member.mana = std::max(member.mana, fights_->most_mana(member));
    if (!affliction_rules_ || events_->stops_healing()) {
        return;
    }
    for (const auto what : {Cure::Fear, Cure::Blindness, Cure::Poison, Cure::Silence, Cure::Disease, Cure::Illness,
                            Cure::Possession, Cure::Curse, Cure::Insanity}) {
        affliction_rules_->cure(member.afflictions, being_of({}), what);
    }
}

// 1.5C `00456200` and `004564c0`, Steam `0046a830` and `0046ef20`.
void Simulation::expose_the_leader(const SceneEvents::Exposure& exposure, float seconds) {
    if (scene_rules_ == nullptr || !affliction_rules_ || !leader_ || leader_->character == nullptr ||
        leader_->dead()) {
        return;
    }
    const auto& rows = exposure.to_fire ? scene_rules_->fires : scene_rules_->pools;
    if (exposure.row < 0 || static_cast<std::size_t>(exposure.row) >= rows.size()) {
        return;
    }
    const auto& hazard = rows[static_cast<std::size_t>(exposure.row)];
    auto& on = leader_->character->afflictions;
    // shortcut: a pool that heals does not bring back the dead; have it do so once anything can.
    const bool restores = !exposure.to_fire && hazard.kind == data::PoolHeals;
    if (on.stone && !restores) {
        return;
    }
    auto& until_it_acts = exposure.to_fire ? until_fire_acts_ : until_pool_acts_;
    if (until_it_acts > seconds) {
        until_it_acts -= seconds;
        return;
    }
    until_it_acts = static_cast<float>(hazard.interval) / 1000.0F;
    const float strength =
        exposure.radius > 0.0F
            ? std::min(2.0F - length(leader_->movement.feet() - exposure.centre) / exposure.radius, 1.0F)
            : 1.0F;
    if (strength <= 0.0F) {
        return;
    }
    const int rolled = rules::roll(hazard.harm, random_);
    const auto scaled = [&](int amount) { return static_cast<int>(static_cast<float>(amount) * strength); };
    const auto poison = [&] {
        affliction_rules_->poison(on, being_of({}), scaled(hazard.level), nullptr, false, random_);
    };
    if (!exposure.to_fire) {
        switch (hazard.kind) {
        case data::PoolHeals:
            leader_->character->hit_points = most_hit_points_of({});
            on.stone = false;
            break;
        case data::PoolHurts: hurt({}, scaled(rolled), std::nullopt, false, false); break;
        case data::PoolPoisons:
            poison();
            harm_the_leader(scaled(rolled), HarmType::Poison);
            break;
        default: break;
        }
        return;
    }
    switch (hazard.kind) {
    case data::FireBurns: burn_the_leader(scaled(rolled)); break;
    case data::FireBurnsAtAnyDistance: burn_the_leader(rolled); break;
    case data::FireHeals: heal({}, rolled); break;
    case data::FirePoisons:
        poison();
        harm_the_leader(scaled(rolled), HarmType::Gas);
        break;
    case data::FireKills: consume_the_leader(); break;
    default: break;
    }
}

int Simulation::harm_the_leader(int amount, HarmType type) {
    if (leader_->dead()) {
        return 0;
    }
    const int left =
        affliction_rules_->resisted(amount, type, leader_->character->afflictions, being_of({}), nullptr, false, random_);
    if (left > 0) {
        wear_out_the_leader({rules::Blow::End::Hit, left, left});
        hurt({}, left, std::nullopt, false, type == HarmType::Fire);
    }
    return left;
}

void Simulation::burn_the_leader(int amount) {
    auto& on = leader_->character->afflictions;
    if (on.has(data::Status::FireProof)) {
        return;
    }
    const int taken = harm_the_leader(amount, HarmType::Fire);
    if (taken > 0 && !leader_->dead()) {
        const int strength = std::max(taken / 2, 1);
        affliction_rules_->burn(on, being_of({}),
                                {.left = std::min(0.25F * static_cast<float>(strength + 10), 5.0F),
                                 .strength = strength,
                                 .sprite = 110,
                                 .place = {},
                                 .size = 2048.0F,
                                 .growth = 256.0F},
                                HarmType::Fire, random_);
    }
}

void Simulation::consume_the_leader() {
    constexpr int harm = 32;
    hurt({}, harm, std::nullopt, false, false);
    if (!leader_->dead()) {
        affliction_rules_->burn(leader_->character->afflictions, being_of({}),
                                {.left = 8.0F,
                                 .strength = harm,
                                 .sprite = 126,
                                 .place = {},
                                 .size = 2048.0F,
                                 .growth = 512.0F},
                                std::nullopt, random_);
        return;
    }
    // The place is in the game's code.
    // shortcut: one who dies of the burning in between stays where it fell; carry it there too once the dead can be
    // brought back.
    constexpr std::int32_t shadow_ruins = 45;
    if (events_->segment() == shadow_ruins) {
        events_->move_party({std::nullopt, 1, {27392.0F, 256.0F, -19712.0F}, true});
    }
}

// 1.5C `0045a719`, Steam `00472805`.
void Simulation::push_away(const SceneEvents::Blast& blast) {
    if (!fights_) {
        return;
    }
    const rules::Blow blow{rules::Blow::End::Hit, blast.strength, blast.strength};
    const auto reach = [&](Somebody who) {
        const auto feet = side(who).feet;
        if (lives(who) && !afflictions_of(who).stone && length(feet - blast.centre) < blast.radius) {
            push(who, way_towards(blast.centre, feet) *
                          rules::push_of(blow, rules::no_striker, fighter_of(who, blast.centre)));
        }
    };
    if (leader_ && leader_->character != nullptr) {
        reach({});
    }
    for (auto& actor : actors_) {
        if (actor.creature.object == 0 || id_of(actor.creature.object) != blast.spared) {
            reach({&actor});
        }
    }
}

} // namespace odl::simulation
