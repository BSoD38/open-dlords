#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace odl::rules {

// A strike or a missile that reaches a creature.
struct AttackOnCreature {
    // The number of the NPC script of the creature, 0 for none, and the number of its monster record.
    std::int32_t script = 0;
    std::size_t monster = 0;
    // The number of the item that strikes or flies, 0 for none.
    std::size_t item = 0;
    bool is_by_player = false;
    bool is_missile = false;
};

struct AttackException {
    // `Ignored`: nothing happens, and a missile flies on. `Noticed`: nothing but that the creature is told of the
    // attack, as of one that cannot hit it.
    enum class Outcome : std::uint8_t { Usual, Ignored, Noticed };

    Outcome outcome = Outcome::Usual;
    // The item is the one that the creature is weak to: `CombatRules::empower`.
    bool is_empowered = false;
    // The attack hurts a creature whose script lets nothing hurt it.
    bool hurts_protected = false;
    // The world flag of the loaded segment that the attack sets to 1, parried or not.
    std::optional<std::int32_t> flag{};

    bool operator==(const AttackException&) const = default;
};

// What the game's code rules for a few creatures (docs/systems/combat/immunities.md). A strike: 1.5C `00426d60`, Steam
// `0042b0d0`. A missile: 1.5C `00428ba0`, Steam `0042d9b0`.
AttackException attack_exception(const AttackOnCreature& attack);

} // namespace odl::rules
