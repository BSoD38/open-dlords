#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"
#include "engine/data/spell_table.h"
#include "engine/rules/item_description.h"
#include "engine/rules/spell_book.h"
#include "engine/rules/spells.h"
#include "engine/rules/status_effects.h"

#include <cstdint>
#include <string>
#include <vector>

// The text of Steam that describes a spell under the pointer (docs/systems/ui/loot-and-spells.md).
namespace odl::rules {

class SpellDescriptions {
public:
    using Names = ItemDescriptions::Names;

    // All of these have to outlive this object. `strings` is as for `ItemDescriptions`.
    SpellDescriptions(const data::ItemTable& items, const data::SpellTable& spells, const Names& strings,
                      const ItemDescriptions& item_descriptions)
        : items_(&items), spells_(&spells), strings_(&strings), item_descriptions_(&item_descriptions),
          rules_(CombatRules(true), spells), statuses_(true), book_(true, items, spells) {}

    enum class On : std::uint8_t { SpellBook, ActionBar };
    // Empty for an item that casts no spell. The last line is of the kind `Sentence` when the spell has a text
    // (`00508840`, `00508060`).
    std::vector<DescriptionLine> lines(const data::Character& character, const data::Character::Carried& carried,
                                       On on) const;

    // What a spell does, with its numbers for `character`. Empty for a spell without a text (`00422830`).
    std::string sentence(const data::Character& character, const data::Spell& spell) const;

private:
    const data::ItemTable* items_;
    const data::SpellTable* spells_;
    const Names* strings_;
    const ItemDescriptions* item_descriptions_;
    Spells rules_;
    StatusRules statuses_;
    SpellBook book_;
};

} // namespace odl::rules
