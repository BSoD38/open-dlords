#include "engine/rules/attack_exceptions.h"

namespace odl::rules {

AttackException attack_exception(const AttackOnCreature& attack) {
    using enum AttackException::Outcome;
    constexpr std::size_t agula = 659;
    constexpr std::size_t shadowslayer = 214;
    constexpr std::size_t rod_of_divinity = 215;
    // World flag of the segment of Nauselom: his script heals him while it is 0.
    constexpr std::int32_t rod_has_struck = 125;
    enum Script : std::int32_t { MisterGribbs = 15, LordKingston = 43, ShadowWraith = 44, Nauselom = 46, Volgar = 52 };

    if (attack.monster == agula && attack.is_by_player) {
        return {.outcome = Ignored};
    }
    switch (attack.script) {
    case MisterGribbs: return {.outcome = Ignored};
    case LordKingston:
        return {.outcome = attack.is_missile ? Ignored : attack.is_by_player ? Noticed : Usual};
    case ShadowWraith:
        if (attack.is_missile) {
            return {.outcome = Ignored};
        }
        return attack.item == shadowslayer ? AttackException{.is_empowered = true, .hurts_protected = true}
                                           : AttackException{.outcome = Noticed};
    case Nauselom:
        return !attack.is_missile && attack.item == rod_of_divinity
                   ? AttackException{.is_empowered = true, .flag = rod_has_struck}
                   : AttackException{};
    case Volgar: return {.outcome = attack.is_missile ? Ignored : Noticed};
    default: return {};
    }
}

} // namespace odl::rules
