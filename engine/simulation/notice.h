#pragma once

#include "engine/data/character.h"

#include <cstdint>

namespace odl::simulation {

// A line for the player about what has just happened to it.
struct Notice {
    // `PackFull`: the item lies beside the player. `Discarded`: it was one duplicate too many. `Level` has the level
    // in `amount`, and `MoonBridgeDestination` the row of the bridge in `SceneRules::moon_bridges`.
    enum class Kind : std::uint8_t {
        Item,
        Gold,
        PackFull,
        Discarded,
        Experience,
        Stolen,
        KeyMissing,
        KeyUsed,
        Level,
        BonusPoints,
        SkillPoints,
        NewSpell,
        MoonBridgeDestination,
        MoonBridgeUnknown,
        MoonBridgeBlocked,
    };

    Kind kind;
    data::Character::Carried item{};
    std::int32_t amount = 0;
    // The creature kind of who stole.
    std::uint16_t thief = 0;

    bool operator==(const Notice&) const = default;
};

} // namespace odl::simulation
