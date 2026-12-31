#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace odl::rules {

struct KillQuests {
    std::span<const std::uint8_t> quests{};
    // Of segment 0. The event that makes the monster sets it, and makes no other one while it is set.
    std::optional<std::int32_t> flag;
};
// What the death of a monster settles: for every player, each of the quests that is under way is done, and the flag is
// cleared (1.5C `0041ab40`, Steam `00420390`).
KillQuests kill_quests_of(std::uint16_t monster, bool steam_version);

} // namespace odl::rules
