#pragma once

#include <cstdint>
#include <vector>

namespace odl::data {

// How well one item is made, which the Steam release alone rolls (docs/formats/item-table.md#item-instances).
struct ItemMake {
    // Up to five.
    struct Bonus {
        // 1 to 6 for the attributes, 7 for armour, and so on.
        std::int16_t kind = 0;
        std::int16_t amount = 0;

        bool operator==(const Bonus&) const = default;
    };

    // 1 to 5, which colours the name.
    std::int16_t quality = 1;
    // Up to 10, by which the item counts in a fight and which the bonuses grow with. 0 counts as 1.
    std::int16_t grade = 0;
    std::vector<Bonus> bonuses;

    bool operator==(const ItemMake&) const = default;
};

} // namespace odl::data
