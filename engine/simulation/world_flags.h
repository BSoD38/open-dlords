#pragma once

#include "engine/formats/scene_tables.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace odl::simulation {

// What has happened in the world: the state flags of every segment. The scene logic of a segment
// sets its own, and the scripts of characters read and set any.
class WorldFlags {
public:
    static constexpr std::size_t segments = 64;

    // 0 for a flag that there is not.
    std::int32_t get(std::int32_t segment, std::int32_t flag) const {
        return exists(segment, flag) ? flags_[index_of(segment, flag)] : std::int32_t{0};
    }
    void set(std::int32_t segment, std::int32_t flag, std::int32_t value) {
        if (exists(segment, flag)) {
            flags_[index_of(segment, flag)] = static_cast<std::int8_t>(value);
        }
    }

private:
    static bool exists(std::int32_t segment, std::int32_t flag) {
        return segment >= 0 && static_cast<std::size_t>(segment) < segments && flag >= 0 &&
               static_cast<std::size_t>(flag) < formats::scene_state_count;
    }
    static std::size_t index_of(std::int32_t segment, std::int32_t flag) {
        return static_cast<std::size_t>(segment) * formats::scene_state_count + static_cast<std::size_t>(flag);
    }

    std::array<std::int8_t, segments * formats::scene_state_count> flags_{};
};

} // namespace odl::simulation
