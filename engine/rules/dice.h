#pragma once

#include "engine/formats/data_tables.h"

#include <cstdint>
#include <random>

namespace odl::rules {

// From 0 to `count` - 1.
inline int below(std::minstd_rand& random, int count) {
    return count > 0 ? static_cast<int>((random() >> 8) % static_cast<std::uint32_t>(count)) : 0;
}

inline int roll(const formats::Dice& dice, std::minstd_rand& random) {
    auto sum = static_cast<int>(dice.base);
    for (std::uint32_t i = 0; i < dice.count; ++i) {
        sum += below(random, static_cast<int>(dice.sides)) + (dice.sides > 0 ? 1 : 0);
    }
    return sum;
}

} // namespace odl::rules
