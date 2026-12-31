#include "launch.h"

#include "aim.h"
#include "report.h"

#include "engine/level/gear.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <system_error>

using namespace odl;

namespace {

// How far ahead of the camera a stationary effect is placed, in world units.
constexpr float staying_ahead = 2048.0F;
// Beams and streams start below the camera: a beam seen end-on is invisible, and a stream that starts at the camera
// blocks most of the view.
constexpr formats::Vec3 under_the_camera{0.0F, -256.0F, 0.0F};
constexpr float beam_ahead = 16384.0F;
constexpr float stream_ahead = 4096.0F;

formats::Vec3 staying(const formats::Vec3& camera, const formats::Vec3& ahead, const effects::Obstacle& obstacle) {
    const formats::Vec3 to = camera + ahead * staying_ahead;
    return obstacle(camera, to).value_or(to);
}

constexpr std::uint8_t bubbles = 43;
// `Bip01 Spine2`, where the game puts the effect of most statuses.
constexpr std::uint8_t chest_socket = 24;

// The socket where the game attaches a status effect of this kind (1.5C `00451d60`).
std::optional<std::uint8_t> socket_of(effects::EffectKind kind, const LaunchedOn& on) {
    switch (kind.number) {
    case 13:
    case 14:
    case 15:
    case 17:
        return effects::helm_socket;
    case 77:
        return level::RightHand;
    case 37:
    case 38:
    case 39:
    case 40:
        return on.shield;
    case 1:
    case 6:
    case 44:
    case 46:
    case 47:
    case 48:
    case 49:
    case 50:
        return chest_socket;
    default:
        return std::nullopt;
    }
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
    return a_number && effects::behaviour_of(kind, 1) ? std::optional(kind) : std::nullopt;
}

std::optional<LaunchedOn> creature_ahead(std::span<simulation::Actor> actors, const formats::Vec3& eye,
                                         const formats::Vec3& ahead, const data::AttachmentTable& attachments) {
    const auto aimed = aimed_at(actors, eye, ahead, std::numeric_limits<float>::infinity());
    const auto* found = aimed ? aimed->actor : nearest_to(actors, eye);
    if (found == nullptr) {
        return std::nullopt;
    }
    const auto body_type = static_cast<std::int32_t>(found->creature.body_type);
    return LaunchedOn{found->creature.number, found->middle(), attachments.rules(body_type).shield};
}

void launch(scene::Effects& effects, effects::EffectKind kind, const formats::Vec3& camera, const formats::Vec3& ahead,
            const effects::Obstacle& obstacle, const std::optional<LaunchedOn>& on) {
    const auto behaviour = effects::behaviour_of(kind, effects.burst_frames()).value_or(effects::EffectBehaviour{});
    if (on && (behaviour.follows != effects::Follows::Nothing || behaviour.homing || kind.number == bubbles)) {
        effects.launch(kind, camera, on->middle, {on->creature, on->creature, socket_of(kind, *on)});
    } else if (behaviour.beam || behaviour.stream) {
        effects.launch(kind, camera + under_the_camera, camera + ahead * (behaviour.beam ? beam_ahead : stream_ahead));
    } else {
        effects.launch(kind, camera, behaviour.speed > 0.0F ? camera + ahead : staying(camera, ahead, obstacle));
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
