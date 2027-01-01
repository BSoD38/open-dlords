#include "engine/level/gear.h"
#include "engine/rules/attack_sounds.h"
#include "engine/rules/inventory.h"
#include "engine/simulation/hit_effects.h"
#include "engine/simulation/simulation.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace odl::simulation {

using formats::Vec3;

// 1.5C `004250a0`.
std::uint16_t Simulation::sound_class_of_the_weapon_of(Combatant who) const {
    constexpr std::uint16_t without_one = 1;
    if (who.actor != nullptr) {
        const auto* weapon = who.actor->weapon_item();
        return weapon != nullptr ? weapon->sound_class : without_one;
    }
    if (items_ == nullptr || player_->character == nullptr || items_->count() < rules::empty_hand) {
        return without_one;
    }
    const auto* in_hand = rules::carried_in_hand(*player_->character, *items_);
    return items_->item(in_hand != nullptr ? static_cast<std::size_t>(in_hand->item) : rules::empty_hand).sound_class;
}

const data::ItemRecord* Simulation::shield_item_of(Combatant who) const {
    if (who.actor != nullptr) {
        const auto shield = level::shield_of(who.actor->creature.worn, *items_);
        return shield != 0 ? &items_->item(shield) : nullptr;
    }
    for (const auto& carried : player_->character->carried) {
        const auto* item = carried.worn ? &items_->item(static_cast<std::size_t>(carried.item)) : nullptr;
        if (item != nullptr && item->category == data::ItemRecord::Shield) {
            return item;
        }
    }
    return nullptr;
}

void Simulation::play_attack_sounds(Combatant by) {
    constexpr std::uint8_t dust = 113;
    constexpr Vec3 up{0.0F, 512.0F, 0.0F};
    auto& sounds = by.actor != nullptr ? by.actor->life.attack_sounds : player_->attack_sounds;
    if (!voices_) {
        sounds.clear();
    }
    if (!sounds.is_due()) {
        return;
    }
    const auto weapon = sound_class_of_the_weapon_of(by);
    const auto body = side(by);
    while (const auto number = sounds.take_due(weapon, random_)) {
        start_sound(*number, body.feet, body.number);
        if (*number == rules::giant_on_the_ground) {
            effect_launches_.push_back({dust, body.feet, body.feet + up});
        }
    }
}

void Simulation::play_impact(const Attack& attack, const rules::AttackResult& result, bool by_magic) {
    if (!voices_) {
        return;
    }
    const auto body = side(attack.on);
    const auto sparks = rules::sparks_of(body.body_type);
    const auto* shield = shield_item_of(attack.on);
    const rules::Impact impact{
        .sound_class = attack.item.sound_class,
        .kicks = rules::is_a_kick(attack.style),
        .missile = attack.missile,
        .by_magic = by_magic,
        .by_a_player = attack.by.actor == nullptr,
        .type_of_the_target = attack.on.actor != nullptr ? attack.on.actor->kind().type : std::uint16_t{0},
        .shield = shield != nullptr ? std::optional(shield->sound_class) : std::nullopt,
        .behind_magic = rules::has_magic_shield(statuses_of(attack.on)) ||
                        (attack.on.actor != nullptr && sparks.kind_at_its_guard != sparks.kind)};
    for (const auto number : rules::sounds_of(result, impact, combat_rules_->is_steam_version(), random_)) {
        start_sound(number, body.feet, body.number);
    }
}

void Simulation::play_wound(Combatant on, int damage) {
    if (voices_) {
        const auto body = side(on);
        start_sound(rules::wound(damage, random_), body.feet, body.number);
    }
}

} // namespace odl::simulation
