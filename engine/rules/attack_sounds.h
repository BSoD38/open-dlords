#pragma once

#include "engine/rules/combat.h"
#include "engine/rules/creature_moves.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

// The sounds of attacks, by numbers of MONSOUND.DAT, where 0 is none. The same in both versions, and explained in
// docs/systems/audio.md. The class of a sound is `data::ItemRecord::sound_class`.
namespace odl::rules {

// What an attacker makes heard before its attack lands, and a giant as it hits the ground.
struct AttackSound {
    enum class Of : std::uint8_t { Swing, BowDrawn, BowShot, Throw, Ground };

    Of of = Of::Swing;
    // Seconds from the start of the attack or of the fall.
    float after = 0;
    // The class of a swing that does not go by the weapon in the main hand.
    std::optional<std::uint16_t> sound_class{};

    bool operator==(const AttackSound&) const = default;
};

// `by_magic`: the weapon is enchanted, or the claws are lit.
std::vector<AttackSound> sounds_of(const Move& move, std::size_t body_type, bool by_magic);
std::vector<AttackSound> sounds_of(const Shot& shot);
// A dead giant that falls. Empty for any other body type.
std::vector<AttackSound> sounds_of_a_fall(std::size_t body_type);

inline constexpr std::int32_t giant_on_the_ground = 411;

// The sounds of one creature or player that are still to come.
class ComingSounds {
public:
    void start(const std::vector<AttackSound>& sounds, float attack_speed = 1.0F);
    void pass_time(float seconds);
    bool is_due() const;
    // The next sound that is due, once, where 0 is silence. `weapon` is the class of the weapon in the main hand.
    std::optional<std::int32_t> take_due(std::uint16_t weapon, std::minstd_rand& random);
    void clear() { coming_.clear(); }

private:
    std::vector<AttackSound> coming_;
    std::int32_t last_swing_ = 0;
};

// What decides how a hit of a weapon or a missile sounds.
struct Impact {
    std::uint16_t sound_class = 0;
    bool kicks = false;
    bool missile = false;
    // The hit does more than damage: an enchantment, a strike effect or lit claws.
    bool by_magic = false;
    bool by_a_player = false;
    // `formats::MonsterRecord::type` of the target. 0 for a player.
    std::uint16_t type_of_the_target = 0;
    // The class of the shield of the target, if it has one, and whether a shield of magic or of sparks guards it.
    std::optional<std::uint16_t> shield{};
    bool behind_magic = false;
};
// What is heard on the target, in this order: its shield, and what the shield let through.
std::vector<std::int32_t> sounds_of(const AttackResult& result, const Impact& impact, bool steam_version,
                                    std::minstd_rand& random);
// Damage that no weapon deals, such as that of a fall. 0 for none.
std::int32_t wound(int damage, std::minstd_rand& random);

} // namespace odl::rules
