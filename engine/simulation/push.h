#pragma once

#include "engine/formats/vec3.h"

#include <algorithm>
#include <cmath>

namespace odl::simulation {

// The knockback of a body, in world units (1.5C `00543b70` and `005419f0`).
// shortcut: horizontal only; lift and drop a body in the air once something pushes hard enough up or down for that to
// show.
class Push {
public:
    // Adds to the knockback that is in progress.
    void add(const formats::Vec3& velocity) {
        constexpr float fastest = 8192.0F;
        const auto both = velocity_ + formats::Vec3{velocity.x, 0.0F, velocity.z};
        velocity_ = both * std::min(fastest / std::max(length(both), 1.0F), 1.0F);
    }

    bool over() const { return velocity_ == formats::Vec3{}; }

    // The distance that it carries the body in the next `seconds`.
    formats::Vec3 step(float seconds) {
        // The speed decays exponentially at a rate of 2 per second. The knockback stops below 16 units per frame at
        // 30 frames per second.
        constexpr float ease = 2.0F;
        constexpr float slowest = 480.0F;
        const auto left = velocity_ * std::exp(-ease * seconds);
        const auto way = (velocity_ - left) * (1.0F / ease);
        velocity_ = length(left) < slowest ? formats::Vec3{} : left;
        return way;
    }

private:
    formats::Vec3 velocity_;
};

} // namespace odl::simulation
