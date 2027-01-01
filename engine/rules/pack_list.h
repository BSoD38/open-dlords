#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace odl::rules {

// The tabs of the pack of the Collector's Edition, by their numbers there:
// docs/systems/ui/pages-collectors.md#the-pack.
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

// The places of the page of the worn gear, by their numbers there (docs/systems/ui/pages-collectors.md#the-worn-gear).
struct GearPlace {
    enum : std::size_t {
        // The first of two, and of four.
        Trinkets = 0,
        Belt = 2,
        Helmet = 3,
        Rings = 4,
        Shoulders = 8,
        Armour,
        Trousers,
        Boots,
        Gloves,
        Shield,
        MainWeapon,
        SecondWeapon,
        Count,
    };
};
// Whether that place has the `worn_icon` of its item, for one that is not 0, in place of the `icon`.
constexpr bool shows_the_worn_icon(std::size_t gear_place) {
    return gear_place <= GearPlace::Belt || (gear_place >= GearPlace::Rings && gear_place < GearPlace::Shoulders);
}
// What is at each place, as places in `Character::carried` (1.5C `004e1600`, `004e1760`). The ranged weapon is at that
// of the second one.
std::array<std::optional<std::size_t>, GearPlace::Count> worn_on_the_page(const data::Character& character,
                                                                          const data::ItemTable& items);

} // namespace odl::rules
