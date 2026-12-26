#pragma once

#include <cstdint>

namespace odl::effects {

// The random numbers of the effects: the same from one run to the next and from one platform to
// the next.
class Random {
public:
    explicit Random(std::uint32_t seed = 1) : state_(seed) {}

    // A whole number from 0 to below `count`; 0 for a count that is not positive. The game takes
    // a 16-bit fraction of the count in the same way.
    std::int32_t below(std::int32_t count) {
        state_ = state_ * 1664525U + 1013904223U;
        if (count <= 0) {
            return 0;
        }
        return static_cast<std::int32_t>((std::uint64_t{state_ >> 16} * static_cast<std::uint32_t>(count)) >> 16);
    }

private:
    std::uint32_t state_;
};

} // namespace odl::effects
