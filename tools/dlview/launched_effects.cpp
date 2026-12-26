#include "launched_effects.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <system_error>
#include <exception>
#include <iostream>

using namespace odl;

namespace {

// The game draws a new flicker for the light of an effect with every frame it draws.
constexpr double flickers_per_second = 60.0;
// How far ahead of the camera a kind that stays is put, in world units.
constexpr float staying_ahead = 2048.0F;
// A beam and a stream start under the camera, which sees nothing of a beam that it looks straight
// along and little past a stream that starts where it is.
constexpr formats::Vec3 under_the_camera{0.0F, -256.0F, 0.0F};
constexpr float beam_ahead = 16384.0F;
constexpr float stream_ahead = 4096.0F;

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

LaunchedEffects::LaunchedEffects(const std::filesystem::path& game_dir, const std::filesystem::path& import_dir,
                                 render::BillboardRenderer& renderer)
    : library_(game_dir, import_dir), effects_(library_.table(), library_.frames_of_texture()), renderer_(renderer) {}

formats::Vec3 LaunchedEffects::staying(const formats::Vec3& camera, const formats::Vec3& ahead,
                                       const effects::Obstacle& obstacle) const {
    const formats::Vec3 to = camera + ahead * staying_ahead;
    return obstacle ? obstacle(camera, to).value_or(to) : to;
}

void LaunchedEffects::launch(effects::EffectKind kind, const formats::Vec3& camera, const formats::Vec3& ahead,
                             const effects::Obstacle& obstacle) {
    const auto life = effects::life_of(kind, effects_.burst_frames()).value_or(effects::Life{});
    if (life.beam || life.stream) {
        effects_.launch(kind, camera + under_the_camera, camera + ahead * (life.beam ? beam_ahead : stream_ahead));
    } else {
        effects_.launch(kind, camera, life.speed > 0.0F ? camera + ahead : staying(camera, ahead, obstacle));
    }
    light_the_frame(false);
}

void LaunchedEffects::advance(float seconds, const effects::Obstacle& obstacle, const formats::Vec3& camera,
                              const effects::LightingAt& lighting_at) {
    const auto flickers_before = static_cast<std::uint64_t>(seconds_ * flickers_per_second);
    seconds_ += std::max(seconds, 0.0F);
    effects_.advance(seconds, obstacle, camera);
    light_the_frame(static_cast<std::uint64_t>(seconds_ * flickers_per_second) != flickers_before);
    show_the_frame(camera, lighting_at);
}

void LaunchedEffects::emit(std::size_t kind, const formats::Vec3& camera, const formats::Vec3& ahead,
                           const effects::Obstacle& obstacle) {
    effects::EmitterSetup setup;
    setup.direction = formats::Vec3{ahead.z, 0.0F, -ahead.x};
    if (!effects_.emitters().make(kind, staying(camera, ahead, obstacle), setup)) {
        std::cerr << "dlview: there is no kind of emitter " << kind << '\n';
    }
}

std::optional<effects::Emitters::Id> LaunchedEffects::add_emitter(const level::CarriedEmitter& emitter) {
    // shortcut: every emitter takes every step, where the game runs one only while its prop is
    // drawn; skip those out of view if a level with hundreds of them costs too much.
    // The game gives the emitter of a prop this direction.
    return effects_.emitters().make(
        emitter.setup.kind, emitter.position,
        {formats::Vec3{0.0F, 1.0F, 0.0F}, emitter.setup.textures, emitter.setup.scale, true});
}

void LaunchedEffects::remove_emitter(effects::Emitters::Id id) {
    effects_.emitters().stop(id);
}

void LaunchedEffects::clear() {
    effects_.clear();
    flickers_.clear();
    lights_.clear();
    billboards_.clear();
    lightning_.clear();
}

void LaunchedEffects::load_texture(std::uint16_t number) {
    if (renderer_.has_texture(number) || unreadable_.contains(number)) {
        return;
    }
    try {
        renderer_.set_texture(number, library_.load(number));
    } catch (const std::exception& error) {
        unreadable_.insert(number);
        std::cerr << "dlview: effect texture " << number << ": " << error.what() << '\n';
    }
}

void LaunchedEffects::show_the_frame(const formats::Vec3& camera, const effects::LightingAt& lighting_at) {
    billboards_.clear();
    effects_.billboards(billboards_, camera, lighting_at);
    for (const auto& billboard : billboards_) {
        load_texture(billboard.texture);
    }
    lightning_.clear();
    effects_.lightning(lightning_);
    if (!lightning_.empty()) {
        load_texture(effects::lightning_texture);
    }
}

void LaunchedEffects::draw(VkCommandBuffer commands, VkExtent2D extent,
                           const render::BillboardRenderer::View& view) {
    renderer_.draw(commands, extent, view, billboards_, lightning_);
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
        const auto lit = effects::lit_kind(alive[i].kind.number);
        if (const auto light =
                lit ? effects::light_of(*lit, alive[i].brightness(effects_.burst_frames()), flickers_[i])
                    : std::nullopt) {
            lights_.push_back({alive[i].position, *light});
        }
    }
}
