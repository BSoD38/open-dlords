#pragma once

#include "engine/rules/dice.h"

#include <random>

namespace odl::simulation {

// What a door does to somebody whom it crushes, twice a second at most (1.5C `00497f80`).
class Crushing {
public:
    void update(float seconds) { repeat_timer_ -= seconds; }
    // The hit points that it takes: 0 while the last time was too short ago.
    int damage(bool heavy, std::minstd_rand& random) {
        if (repeat_timer_ > 0.0F) {
            return 0;
        }
        repeat_timer_ = 0.5F;
        return rules::roll(heavy ? formats::Dice{3, 6, 12} : formats::Dice{1, 5, 1}, random);
    }

private:
    float repeat_timer_ = 0;
};

} // namespace odl::simulation
