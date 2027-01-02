#include "engine/model/wind.h"

#include <cmath>
#include <numbers>

namespace odl::model {

namespace {

constexpr double turn = 1024.0;
constexpr double sway_pace = 256.0;

} // namespace

Wind wind_at(const WindPace& pace, double seconds) {
    const double full_turn = 2.0 * std::numbers::pi;
    const double angle = pace.gust * seconds * full_turn / turn;
    const double within = angle - std::floor(angle / full_turn) * full_turn;
    Wind wind;
    wind.gust = static_cast<float>(std::sin(within));
    if (pace.gust == 0.0) {
        wind.phase = static_cast<float>(std::fmod(sway_pace * seconds / pace.calm, turn));
        return wind;
    }
    // The sway's rate is 256 / (calm - quickening sin(angle)). Its integral over the angle is an
    // arc tangent of the half angle's tangent, which changes branch at half a turn.
    const double root = std::sqrt(pace.calm * pace.calm - pace.quickening * pace.quickening);
    const auto summed = [&](double to) {
        const double branch = to > std::numbers::pi ? std::numbers::pi : 0.0;
        return 2.0 / root * (std::atan((pace.calm * std::tan(to / 2.0) - pace.quickening) / root) + branch);
    };
    const double radians_per_second = pace.gust * full_turn / turn;
    const double gust_rate = full_turn / root;
    const double gusts = std::floor(angle / full_turn);
    const double phase =
        sway_pace / radians_per_second *
        (std::fmod(gusts * gust_rate, turn * radians_per_second / sway_pace) + summed(within) - summed(0.0));
    wind.phase = static_cast<float>(phase - std::floor(phase / turn) * turn);
    return wind;
}

LeafSway leaf_sway_at(double seconds) {
    constexpr float max_roll = 32.0F;
    const auto wind = wind_at(leaf_wind, seconds);
    return {max_roll * wind.gust, wind.phase};
}

} // namespace odl::model
