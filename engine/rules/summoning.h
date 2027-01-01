#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>

// Which creatures a spell summons, for how long, and when they break free (docs/systems/spells.md).
namespace odl::rules {

struct Summoner {
    bool is_player = true;
    // How far a player's level with the spell is above the level of the spell: negative below it. A creature counts a
    // third of its own level.
    int above = 0;
    // What the heraldries of a player multiply the spell by.
    float factor = 1.0F;
    // The index in the body table.
    std::size_t body_type = 0;
    // The summoned creatures that are there: those of this summoner, and those of all players.
    int own = 0;
    int of_players = 0;
};

struct Summoning {
    // The record in D6MONS.DAT.
    std::uint16_t monster = 0;
    // The most that come. The size of a group of this monster limits them too.
    int count = 0;
    float seconds = 0;
    // The seconds before they can break free. Empty for those that never do.
    std::optional<float> loyal_for{};
    // What it adds to the strength of each, in tenths: see `CombatRules::strength_of_a_creature`.
    int stronger = 0;

    bool operator==(const Summoning&) const = default;
};

// No more are put anywhere once more summoned creatures than this are there, whoever they belong to (1.5C `00465740`,
// Steam `0047bb20`).
inline constexpr int max_summoned_before_the_last = 16;

// Nothing for a spell that summons nobody, and when nobody comes (1.5C `00421410`, Steam `00424670`).
std::optional<Summoning> summoning(bool steam_version, std::size_t spell, const Summoner& by,
                                   std::minstd_rand& random);

// Steam: how many a spell summons for a player with few summoned creatures, and how long they stay. Empty for a spell
// that summons nobody.
struct SummoningRange {
    int least = 0;
    int most = 0;
    float seconds = 0;
};
std::optional<SummoningRange> steam_summoning_range(std::size_t spell, const Summoner& by);

// Whether a creature that is no longer loyal and has no target breaks free. It is asked again after each
// `seconds_between_escapes` (1.5C `00497340`).
bool breaks_free(std::minstd_rand& random);
inline constexpr float seconds_between_escapes = 10.0F;

// Possession, spell 63 of the Steam version (`00437400`): the chance in percent, from which the resistance of the
// creature is then taken, and how long the creature fights for its caster.
constexpr int chance_to_possess(int level_of_the_caster, int level_of_the_creature) {
    return 5 * (17 + level_of_the_caster - level_of_the_creature);
}
inline constexpr float seconds_possessed = 30.0F;

} // namespace odl::rules
