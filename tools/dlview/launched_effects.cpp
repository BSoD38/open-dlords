#include "launched_effects.h"

#include <algorithm>
#include <cstdint>

using namespace odl;

namespace {

// The game draws a new flicker for the light of an effect with every frame it draws.
constexpr double flickers_per_second = 60.0;
// How far ahead of the camera a kind that stays is put, in world units.
constexpr float staying_ahead = 2048.0F;

} // namespace

std::optional<effects::LitKind> launch_named(std::string_view name) {
    const auto found = std::find_if(launches.begin(), launches.end(),
                                    [&](const Launch& launch) { return launch.name == name; });
    return found == launches.end() ? std::nullopt : std::optional(found->kind);
}

void LaunchedEffects::launch(effects::LitKind kind, const formats::Vec3& camera, const formats::Vec3& ahead,
                             const effects::Obstacle& obstacle) {
    const bool flies = effects::life_of(kind, burst_frames).speed > 0.0F;
    const float distance = flies ? 1.0F : staying_ahead;
    formats::Vec3 to{camera.x + ahead.x * distance, camera.y + ahead.y * distance, camera.z + ahead.z * distance};
    if (!flies && obstacle) {
        to = obstacle(camera, to).value_or(to);
    }
    effects_.launch(kind, camera, to);
    light_the_frame(false);
}

void LaunchedEffects::advance(float seconds, const effects::Obstacle& obstacle, const formats::Vec3& camera) {
    const auto flickers_before = static_cast<std::uint64_t>(seconds_ * flickers_per_second);
    seconds_ += std::max(seconds, 0.0F);
    effects_.advance(seconds, obstacle, camera);
    light_the_frame(static_cast<std::uint64_t>(seconds_ * flickers_per_second) != flickers_before);
}

void LaunchedEffects::clear() {
    effects_.clear();
    flickers_.clear();
    lights_.clear();
}

void LaunchedEffects::light_the_frame(bool flicker_anew) {
    const auto& alive = effects_.alive();
    if (flicker_anew) {
        flickers_.clear();
    }
    flickers_.resize(std::min(flickers_.size(), alive.size()));
    while (flickers_.size() < alive.size()) {
        flickers_.push_back(effects::Flicker::drawn(flickering_));
    }
    lights_.clear();
    for (std::size_t i = 0; i < alive.size(); ++i) {
        if (const auto light = effects::light_of(alive[i].kind, alive[i].brightness(burst_frames), flickers_[i])) {
            lights_.push_back({alive[i].position, *light});
        }
    }
}
