#pragma once

namespace odl::model {

// A wind of the game's at one moment.
struct Wind {
    // The sine of the gust, which swells and dies away in turn: -1 to 1.
    float gust = 0;
    // How far through its sway what the wind moves is, in 1/1024 of a turn.
    float phase = 0;

    bool operator==(const Wind&) const = default;
};

// How a wind goes on: docs/formats/model-table.md#leaves.
struct WindPace {
    // How far the gust turns in a second, in 1/1024 of a turn.
    double gust = 0;
    // The sway goes on by 256 a second over `calm - quickening x gust`, which has to stay above 0.
    double calm = 1;
    double quickening = 0;
};

// The wind `seconds` after it began. A moment has one wind, however the time was counted to it.
Wind wind_at(const WindPace& pace, double seconds);

inline constexpr WindPace leaf_wind{159.5 / 6.0, 1.8, 1.0};

// What the wind does to the leaves of a model, in 1/1024 of a turn.
struct LeafSway {
    // How far a leaf rolls to either side: 32 when the gust is at its height.
    float roll = 0;
    // How far through its sway the wind is.
    float phase = 0;

    bool operator==(const LeafSway&) const = default;
};

LeafSway leaf_sway_at(double seconds);

} // namespace odl::model
