#pragma once

#include "engine/formats/vec3.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

// The status effects of a creature or a player character (docs/systems/statuses.md).
namespace odl::data {

// The work of a spell. The numbers are the game's.
enum class Status : std::uint8_t {
    RuneStrike = 1,
    Sneaking = 2,
    Berserk = 3,
    Bloodlust = 4,
    Weakened = 5,
    DivineAura = 6,
    Quickened = 7,
    Slowed = 8,
    RuneArmour = 9,
    Softened = 10,
    OfCrystal = 11,
    RuneWarrior = 12,
    FireProof = 13,
    BreathOfAir = 14,
    Vengeance = 15,
    Sanctuary = 16,
    Faint = 17,
    Unseen = 18,
    Hated = 19,
    MysticVision = 20,
    FreezingTouch = 21,
    BurningHands = 22,
    Untouchable = 23,
    WardOfFire = 24,
    WardOfIce = 25,
    WardOfPetrification = 26,
    RuneShield = 27,
    SpittingShield = 28,
    AntiMagicShield = 29,
    Levitates = 30,
    Flash = 31,
};
inline constexpr std::size_t status_count = 32;

// A harmful status effect. The numbers are the game's.
enum class Condition : std::uint8_t {
    Asleep = 0,
    Afraid = 1,
    Silenced = 2,
    Paralysed = 3,
    Blind = 4,
    Insane = 5,
    Poisoned = 6,
    Ill = 7,
    Charmed = 8,
    Diseased = 9,
    Cursed = 10,
    Possessed = 11,
    Frozen = 12,
    InVines = 13,
};
inline constexpr std::size_t condition_count = 14;

// The types of damage, which index the resistances of a monster and of an item.
enum class DamageType : std::uint8_t { Magic = 0, Fire = 1, Petrification = 2, Poison = 3, Ice = 4, Gas = 5 };

// The saved state of one creature or player character. All times are in seconds.
struct StatusEffects {
    struct Given {
        Status status{};
        float left = 0;

        bool operator==(const Given&) const = default;
    };

    // The fire that it burns with, or its wound.
    struct Burn {
        float left = 0;
        float total_seconds = 0;
        // Until the next damage.
        float next = 0;
        // 0 for flames that do no damage.
        std::int32_t strength = 0;
        // The sprite kind of the flames, 0 for a wound.
        std::uint8_t sprite = 0;
        // From its feet. In world units, as the size, which grows by `growth` a second.
        formats::Vec3 place;
        float size = 0;
        float growth = 0;

        bool operator==(const Burn&) const = default;
    };

    // The spell on its melee weapon.
    struct Enchantment {
        // A spell number, 0 for none.
        std::uint8_t spell = 0;
        float left = 0;

        bool operator==(const Enchantment&) const = default;
    };

    // Steam version, player characters only: how often it was held or frozen lately, which shortens the next time.
    struct Repeated {
        std::int32_t count = 0;
        float forget_seconds = 0;

        bool operator==(const Repeated&) const = default;
    };

    // 16 at most.
    std::vector<Given> statuses;
    // The time left of each condition. The four holds end with `held` and not by their own time. The entries of
    // `Poisoned`, `Diseased`, `Cursed` and `Possessed` are not used.
    std::array<float, condition_count> conditions{};
    // Cannot act for that long: a hold, or an illness.
    float held = 0;
    // Cannot walk for that long.
    float rooted = 0;
    // The action that its body plays while it is held, 0 for none.
    std::uint16_t hold_action = 0;
    // The level, 0 for none and 16 at most.
    std::int32_t poison = 0;
    float next_poison = 0;
    // Until the poison may lose a level.
    float poison_wanes = 0;
    bool diseased = false;
    bool stone = false;
    // The index of the player character that it fights for, and for how long. 0 for good.
    std::optional<std::size_t> owner;
    float owned_seconds = 0;
    // Steam version only: runs away in fear for that long.
    float flees = 0;
    // The points left of the Divine Aura.
    std::int32_t aura = 0;
    Burn burn;
    Enchantment enchantment;
    Repeated holds;
    Repeated frosts;

    bool has(Status status) const {
        return std::ranges::find(statuses, status, &Given::status) != statuses.end();
    }
    // `Cursed` is never given.
    bool has(Condition condition) const {
        switch (condition) {
        case Condition::Poisoned: return poison > 0;
        case Condition::Diseased: return diseased;
        case Condition::Possessed: return owner.has_value();
        default: return conditions[static_cast<std::size_t>(condition)] > 0;
        }
    }

    bool operator==(const StatusEffects&) const = default;
};

} // namespace odl::data
