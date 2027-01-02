#pragma once

#include <array>
#include <cstdint>

namespace odl::data {

// What the scripts of NPCs keep for the world and not for one NPC: docs/systems/npc-scripts.md.
struct SharedScriptState {
    // `mbits` by the number of the script: every NPC that runs it shares them.
    std::array<std::uint32_t, 160> npc_bits{};
    std::array<std::int32_t, 256> global_flags{};
    // `wtimer`: the seconds that each timer has left, 0 for one that does not run.
    std::array<float, 32> timers{};

    bool operator==(const SharedScriptState&) const = default;
};

} // namespace odl::data
