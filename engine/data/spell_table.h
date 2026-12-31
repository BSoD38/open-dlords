#pragma once

#include "engine/data/source_id.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

enum class SpellSchool : std::uint8_t { Arcane, Celestial, Nether, Rune, Creatures, count };

struct Spell {
    // Why a creature casts the spell.
    enum Purpose : std::uint8_t { Attacks = 0, Heals = 2, Helps = 7, Arms = 8, Summons = 10 };

    std::uint16_t number = 0;
    SpellSchool school = SpellSchool::Arcane;
    // The spell's level, compared with the caster's skill. 0 for a spell that the Steam release does not use.
    std::uint8_t level = 0;
    // Position among the spells of its school and level.
    std::uint8_t place = 0;
    Purpose purpose = Attacks;
    bool aims_at_an_enemy = false;
    // A creature casts it only with a clear line to the target.
    bool needs_a_clear_way = false;
    // Cast time when a creature casts it. For a member, the item gives the cast time.
    std::uint16_t cast_time_ms = 0;
    // Steam release: the member level needed to learn it; 0 for a spell that cannot be learned.
    std::uint8_t learned_at_level = 0;
    // Number of an action, or -1.
    std::int16_t caster_action = -1;

    bool operator==(const Spell&) const = default;
};

// What making a spell costs: Nether reagents, or the stones of a rune spell.
struct SpellRecipe {
    struct Part {
        std::uint8_t kind = 0;
        // For a reagent: the chance in percent that it is consumed. For a stone: the charges that it gives.
        std::uint16_t amount = 0;

        bool operator==(const Part&) const = default;
    };
    static constexpr std::size_t most_parts = 8;

    std::uint16_t spell = 0;
    std::uint16_t item = 0;
    std::vector<Part> parts;

    bool operator==(const SpellRecipe&) const = default;
};

// The spells of the game, which the importer takes from its executable.
struct SpellTable {
    static constexpr std::string_view file_name = "spells.odl";
    static constexpr std::size_t max_spells = 256;

    SourceId source;
    std::vector<Spell> spells;
    // Collector's Edition: the reagents that craft the spell's item, which are always consumed. Steam release: the
    // one reagent that casting the spell requires.
    std::vector<SpellRecipe> reagents;
    // Empty in the Steam release.
    std::vector<SpellRecipe> stones;

    const Spell* find(std::uint16_t number) const;

    static SpellTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
    // Throws a FormatError for an invalid table.
    void require_sense() const;

    bool operator==(const SpellTable&) const = default;
};

} // namespace odl::data
