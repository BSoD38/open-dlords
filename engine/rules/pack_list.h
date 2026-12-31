#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace odl::rules {

// The tabs of the pack of the Collector's Edition, by their numbers there (docs/systems/ui-pages.md#the-pack).
enum class PackTab : std::uint8_t {
    Equip,
    Keys,
    Letters,
    Junk,
    All,
    Trade,
    Arcane,
    Celestial,
    Nether,
    Rune,
    Potion,
    Invoke,
};
inline constexpr std::size_t pack_tab_count = 12;

// What `tab` lists of what the player carries, as places in `Character::carried`, in the order of the page (1.5C
// `004dbe80`, `004dbcd0`).
std::vector<std::size_t> listed_in(PackTab tab, const data::Character& character, const data::ItemTable& items);
// The same for the pack that the player chooses a lockpick from.
std::vector<std::size_t> lockpicks_of(const data::Character& character, const data::ItemTable& items);

} // namespace odl::rules
