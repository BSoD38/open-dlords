#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"
#include "engine/data/spell_table.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

// The text that describes an item under the pointer (docs/systems/ui/item-description.md).
namespace odl::rules {

struct DescriptionLine {
    // What the line says, for the choice of its font. The Collector's Edition has one font for all.
    enum class Kind : std::uint8_t {
        // The first line. Four of the qualities have a font of their own for it.
        Name,
        NameOfQuality1,
        NameOfQuality3,
        NameOfQuality4,
        NameOfQuality5,
        Plain,
        Detail,
        // What a click does.
        Hint,
        // What the character lacks, or that the item is worn.
        Warning,
        // What a spell does. It is broken into lines and shown as written.
        Sentence,
    };

    std::string text;
    Kind kind = Kind::Plain;

    bool operator==(const DescriptionLine&) const = default;
};

class ItemDescriptions {
public:
    // Texts of the install in UTF-8, by number.
    using Names = std::map<std::uint32_t, std::string>;

    // All of these have to outlive this object. `strings` is D6STRING.DAT, whose texts have to keep the places for
    // their numbers, as in "LEVEL: %d". `item_names` is iname.dat.
    ItemDescriptions(bool steam_version, const data::ItemTable& items, const data::SpellTable& spells,
                     const Names& strings, const Names& item_names)
        : steam_version_(steam_version), items_(&items), spells_(&spells), strings_(&strings),
          item_names_(&item_names) {}

    std::string name(const data::Character::Carried& carried) const;
    // The name as the first line of a description.
    DescriptionLine title(const data::Character::Carried& carried) const;
    // Steam: the reagent and the mana that a cast of what the item teaches takes from `character`.
    std::vector<DescriptionLine> cost(const data::Character& character, const data::Character::Carried& carried) const;
    // The name and then what `character` can learn of the item, from what its record, its make and its condition say
    // (1.5C `004e08a0`, Steam `00509d70`).
    // shortcut: without the prices of a shop and the marks of mending and identifying for money; add them with shops.
    std::vector<DescriptionLine> lines(const data::Character& character, const data::Character::Carried& carried) const;

private:
    bool steam_version_;
    const data::ItemTable* items_;
    const data::SpellTable* spells_;
    const Names* strings_;
    const Names* item_names_;
};

} // namespace odl::rules
