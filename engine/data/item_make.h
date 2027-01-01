#pragma once

#include <cstdint>
#include <vector>

namespace odl::data {

// The rolled quality of an individual item, in the Steam release only
// (docs/formats/tables/item-table.md#item-instances).
struct ItemMake {
    struct Bonus {
        // What the bonus adds to: 1 to 6 are the attributes, 7 is armour, and so on.
        std::int16_t kind = 0;
        std::int16_t amount = 0;

        bool operator==(const Bonus&) const = default;
    };

    // 1 to 5. Sets the colour of the item's name.
    std::int16_t quality = 1;
    // Up to 10. Scales the item's effect in combat and the size of its bonuses. 0 counts as 1.
    std::int16_t grade = 0;
    std::vector<Bonus> bonuses; // at most five

    // The sum of the bonuses of one kind.
    int bonus(int kind) const {
        int sum = 0;
        for (const auto& each : bonuses) {
            sum += each.kind == kind ? each.amount : 0;
        }
        return sum;
    }

    bool operator==(const ItemMake&) const = default;
};

} // namespace odl::data
