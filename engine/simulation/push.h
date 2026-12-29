#pragma once

#include "engine/formats/vec3.h"

#include <algorithm>
#include <cmath>

namespace odl::simulation {

// What a blow throws a body back by, in world units (1.5C `00543b70` and `005419f0`).
// shortcut: along the ground alone; have it lift and drop who is in the air once something pushes hard enough
// up or down for that to show.
class Push {
public:
    // It goes on with what is under way.
    void add(const formats::Vec3& velocity) {
        constexpr float fastest = 8192.0F;
        const auto both = velocity_ + formats::Vec3{velocity.x, 0.0F, velocity.z};
        velocity_ = both * std::min(fastest / std::max(length(both), 1.0F), 1.0F);
    }

    bool over() const { return velocity_ == formats::Vec3{}; }

    // How far it carries the body in the next `seconds`.
    formats::Vec3 step(float seconds) {
        // It loses twice the way that it goes, until that is 16 units a frame, at 30 frames a second.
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
