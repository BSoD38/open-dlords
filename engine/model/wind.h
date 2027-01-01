#pragma once

namespace odl::model {

// The state of one of the game's winds at one moment.
struct Wind {
    // The sine of the gust, which rises and falls: -1 to 1.
    float gust = 0;
    // The sway phase of the things that the wind moves, in 1/1024 of a turn.
    float phase = 0;

    bool operator==(const Wind&) const = default;
};

// The rates at which a wind advances: docs/formats/tables/model-table.md#leaves.
struct WindPace {
    // The gust's angular rate, in 1/1024 of a turn per second.
    double gust = 0;
    // The sway's phase advances by 256 / (`calm` - `quickening` x gust) a second. The divisor has to stay
    // above 0.
    double calm = 1;
    double quickening = 0;
};

// The wind `seconds` after it began. The result does not depend on the time steps.
Wind wind_at(const WindPace& pace, double seconds);

inline constexpr WindPace leaf_wind{159.5 / 6.0, 1.8, 1.0};

// What the wind does to the leaves of a model, in 1/1024 of a turn.
struct LeafSway {
    // The amplitude of a leaf's roll: 32 when the gust is at its peak.
    float roll = 0;
    // The phase of the wind's sway.
    float phase = 0;

    bool operator==(const LeafSway&) const = default;
};

LeafSway leaf_sway_at(double seconds);

} // namespace odl::model
