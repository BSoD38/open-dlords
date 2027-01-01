#pragma once

#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

namespace odl::rules {

// The sounds that a place makes now and then, by numbers of MONSOUND.DAT (1.5C `00441610` and `00441f40`, Steam
// `00449c60` and `0044a620`). docs/systems/audio.md has the lists.
class Ambience {
public:
    // Each has a sound of its own, one at a time.
    static constexpr std::size_t slots = 3;

    struct Surroundings {
        // The segment of the level that the view is in. Empty on the overworld, where the rest counts.
        std::optional<std::size_t> segment{};
        // The player is in the region of the red sky.
        bool red_sky = false;
        // From 0 to 24.
        float hour = 12;
    };
    struct Sound {
        std::size_t slot = 0;
        std::int32_t number = 0;
        // Where it comes from, relative to the view, in world units. It goes along with the view.
        formats::Vec3 offset;
    };

    // The sounds that start now. `playing` says of each slot whether its last sound can still be heard.
    std::vector<Sound> advance(float seconds, const Surroundings& here, const std::array<bool, slots>& playing,
                               std::minstd_rand& random);

private:
    std::array<float, slots> seconds_left_{};
};

} // namespace odl::rules
