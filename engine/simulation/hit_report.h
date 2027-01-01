#pragma once

#include <cstdint>

namespace odl::simulation {

// What a hit or a healing did, when the game shows it.
struct HitReport {
    // The Collector's Edition shows only `Damage`, and only the player's.
    enum class Kind : std::uint8_t { Damage, Missed, Dodged, Parried, Blocked, Healed };

    Kind kind;
    // The numbers of the two in the scene, `level::player_number` for the player.
    std::uint32_t by = 0;
    std::uint32_t on = 0;
    // The hit points, which can be more than the target had left or could gain.
    std::int32_t amount = 0;
    // The hit points that the target has left after all that the hit did.
    std::int32_t left = 0;
    std::int32_t max_hit_points = 0;
    // A killing blow, and in the Steam version also a critical hit.
    bool critical = false;

    bool operator==(const HitReport&) const = default;
};

} // namespace odl::simulation
