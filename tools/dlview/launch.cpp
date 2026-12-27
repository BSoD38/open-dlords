#include "launch.h"

#include "report.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <string>
#include <system_error>

using namespace odl;

namespace {

// How far ahead of the camera a kind that stays is put, in world units.
constexpr float staying_ahead = 2048.0F;
// A beam and a stream start under the camera, which sees nothing of a beam that it looks straight
// along and little past a stream that starts where it is.
constexpr formats::Vec3 under_the_camera{0.0F, -256.0F, 0.0F};
constexpr float beam_ahead = 16384.0F;
constexpr float stream_ahead = 4096.0F;

formats::Vec3 staying(const formats::Vec3& camera, const formats::Vec3& ahead, const effects::Obstacle& obstacle) {
    const formats::Vec3 to = camera + ahead * staying_ahead;
    return obstacle(camera, to).value_or(to);
}

} // namespace

std::optional<effects::EffectKind> launch_named(std::string_view name) {
    const auto found = std::find_if(launches.begin(), launches.end(),
                                    [&](const Launch& launch) { return launch.name == name; });
    if (found != launches.end()) {
        return found->kind;
    }
    std::uint8_t number = 0;
    const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), number);
    const effects::EffectKind kind{number};
    const bool a_number = error == std::errc{} && end == name.data() + name.size();
    return a_number && effects::life_of(kind, 1) ? std::optional(kind) : std::nullopt;
}

void launch(scene::Effects& effects, effects::EffectKind kind, const formats::Vec3& camera, const formats::Vec3& ahead,
            const effects::Obstacle& obstacle) {
    const auto life = effects::life_of(kind, effects.burst_frames()).value_or(effects::Life{});
    if (life.beam || life.stream) {
        effects.launch(kind, camera + under_the_camera, camera + ahead * (life.beam ? beam_ahead : stream_ahead));
    } else {
        effects.launch(kind, camera, life.speed > 0.0F ? camera + ahead : staying(camera, ahead, obstacle));
    }
}

void emit(scene::Effects& effects, std::size_t kind, const formats::Vec3& camera, const formats::Vec3& ahead,
          const effects::Obstacle& obstacle) {
    effects::EmitterSetup setup;
    setup.direction = formats::Vec3{ahead.z, 0.0F, -ahead.x};
    if (!effects.add_emitter(kind, staying(camera, ahead, obstacle), setup)) {
        report("there is no kind of emitter " + std::to_string(kind));
    }
}
