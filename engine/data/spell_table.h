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
    // What a creature casts it for.
    enum Purpose : std::uint8_t { Harms = 0, Heals = 2, Helps = 7, Arms = 8, Summons = 10 };

    std::uint16_t number = 0;
    SpellSchool school = SpellSchool::Arcane;
    // What the skill of the caster is measured against. 0 for a spell that the Steam release does
    // not use.
    std::uint8_t level = 0;
    // Among the spells of its school and level.
    std::uint8_t place = 0;
    Purpose purpose = Harms;
    bool aims_at_an_enemy = false;
    // A creature casts it only at a target that nothing stands before.
    bool needs_a_clear_way = false;
    // Of a creature. That of a member is the item's.
    std::uint16_t cast_time_ms = 0;
    // The level of a member who can learn it, in the Steam release; 0 for one that is not learned.
    std::uint8_t learned_at_level = 0;
    // Number of an action, or -1.
    std::int16_t caster_action = -1;

    bool operator==(const Spell&) const = default;
};

// What it takes to make a spell: reagents of the Nether, or the stones of a rune spell.
struct SpellRecipe {
    struct Part {
        std::uint8_t kind = 0;
        // Of a reagent, the chance in percent that it is used up. Of a stone, the charges it gives.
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
    // In the Collector's Edition the reagents that make the item of the spell, which are always
    // used up. In the Steam release the one that a cast asks for.
    std::vector<SpellRecipe> reagents;
    // Empty in the Steam release.
    std::vector<SpellRecipe> stones;

    const Spell* find(std::uint16_t number) const;

    static SpellTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
    // Throws a FormatError for a table that makes no sense.
    void require_sense() const;

    bool operator==(const SpellTable&) const = default;
};

} // namespace odl::data
