#pragma once

#include "engine/data/shared_script_state.h"
#include "engine/formats/scene_tables.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace odl::simulation {

// The state of the world: the state flags of every segment. The scene logic of a segment sets its own flags, and
// character scripts read and set any.
class WorldFlags {
public:
    static constexpr std::size_t segments = 64;

    data::SharedScriptState script_state;

    // 0 for a flag that does not exist.
    std::int32_t get(std::int32_t segment, std::int32_t flag) const {
        return exists(segment, flag) ? flags_[index_of(segment, flag)] : std::int32_t{0};
    }
    void set(std::int32_t segment, std::int32_t flag, std::int32_t value) {
        if (exists(segment, flag)) {
            flags_[index_of(segment, flag)] = static_cast<std::int8_t>(value);
        }
    }
    // `mbits` of the NPCs that run a script, by its number.
    std::uint32_t& npc_bits(std::int32_t script) {
        return script_state.npc_bits[static_cast<std::uint32_t>(script) % script_state.npc_bits.size()];
    }
    // Counts the world timers down. Once for each step of the world (1.5C `004d0d80`, Steam `004ed1c0`).
    void pass_time(float seconds) {
        for (auto& timer : script_state.timers) {
            timer = std::max(timer - seconds, 0.0F);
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
