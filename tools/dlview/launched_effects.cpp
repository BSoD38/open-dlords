#include "launched_effects.h"

#include "engine/model/world_transform.h"
#include "engine/render/culling.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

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
                                 render::BillboardRenderer& renderer, render::ModelRenderer& model_renderer,
                                 const ModelLibrary* models)
    : library_(game_dir, import_dir), effects_(library_.table(), library_.frames_of_texture()), renderer_(renderer),
      model_renderer_(model_renderer), models_(models) {}

LaunchedEffects::ModelLighting LaunchedEffects::ModelLighting::of(const level::ObjectLighting& chosen,
                                                                  std::span<const level::PointLight> lights,
                                                                  std::span<const level::PointLight> more) {
    ModelLighting lighting{{}, glm::make_vec3(chosen.ambient.data()), glm::make_vec3(chosen.specular.data())};
    for (const auto& light : chosen.lights) {
        const auto& at =
            light.source < lights.size() ? lights[light.source].position : more[light.source - lights.size()].position;
        lighting.lights.push_back({{at.x, at.y, at.z}, light.range, glm::make_vec3(light.colour.data())});
    }
    return lighting;
}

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

void LaunchedEffects::advance(float seconds, const effects::Obstacle& obstacle, const formats::Vec3& camera) {
    const auto flickers_before = static_cast<std::uint64_t>(seconds_ * flickers_per_second);
    seconds_ += std::max(seconds, 0.0F);
    effects_.advance(seconds, obstacle, camera);
    model_renderer_.advance(seconds);
    light_the_frame(static_cast<std::uint64_t>(seconds_ * flickers_per_second) != flickers_before);
    show_the_frame(camera);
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
    shown_models_.clear();
}

std::optional<std::size_t> LaunchedEffects::load_model(std::uint16_t number) {
    const auto [known, is_new] = loaded_models_.try_emplace(number);
    if (is_new && models_ != nullptr && number < library_.table().models.size()) {
        try {
            if (auto drawable = models_->load_model(library_.table().models[number])) {
                known->second = model_renderer_.add(std::move(*drawable));
            } else {
                std::cerr << "dlview: effect model " << number << ": the game has no file for it\n";
            }
        } catch (const std::exception& error) {
            std::cerr << "dlview: effect model " << number << ": " << error.what() << '\n';
        }
    }
    return known->second;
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

void LaunchedEffects::gather_billboards(const render::BillboardRenderer::View& view,
                                        const effects::LightingAt& lighting_at) {
    const auto from_the_camera = [&](const formats::Vec3& at) {
        return glm::vec3(glm::dvec3(at.x, at.y, at.z) * double{view.world_unit} - view.camera_position);
    };
    const effects::InView in_view = [&](const formats::Vec3& low, const formats::Vec3& high) {
        return !render::outside_frustum(view.view_projection, {from_the_camera(low), from_the_camera(high)});
    };
    const glm::vec3 camera(view.camera_position / double{view.world_unit});
    billboards_.clear();
    effects_.billboards(billboards_, {camera.x, camera.y, camera.z}, lighting_at, in_view);
    for (const auto& billboard : billboards_) {
        load_texture(billboard.texture);
    }
}

void LaunchedEffects::show_the_frame(const formats::Vec3& camera) {
    // Those out of view too, so that turning to one waits for no file.
    for (const auto& emitter : effects_.emitters().alive()) {
        for (const auto texture : emitter.textures) {
            load_texture(texture);
        }
    }
    lightning_.clear();
    effects_.lightning(lightning_);
    if (!lightning_.empty()) {
        load_texture(effects::lightning_texture);
    }
    shown_models_.clear();
    effects_.models(shown_models_, camera);
    for (const auto& shown : shown_models_) {
        const auto index = load_model(shown.number);
        if (!index) {
            continue;
        }
        const auto& drawable = model_renderer_.drawable(*index);
        if (drawable.animation && !drawable.animation->still()) {
            model_renderer_.set_pose(drawable.pose(&*drawable.animation, static_cast<float>(seconds_)), *index);
        }
    }
}

void LaunchedEffects::draw(VkCommandBuffer commands, VkExtent2D extent,
                           const render::BillboardRenderer::View& view, const std::optional<level::Fog>& fog,
                           const ModelLightingAt& lighting_at,
                           const effects::LightingAt& lighting_of_particles) {
    gather_billboards(view, lighting_of_particles);
    draw_models(commands, extent, view, fog, lighting_at);
    renderer_.draw(commands, extent, view, billboards_, lightning_);
}

void LaunchedEffects::draw_models(VkCommandBuffer commands, VkExtent2D extent,
                                  const render::BillboardRenderer::View& view, const std::optional<level::Fog>& fog,
                                  const ModelLightingAt& lighting_at) {
    // Relative to the camera, as the projection is.
    render::View seen;
    seen.world =
        glm::scale(glm::mat4(1.0F), glm::vec3(view.world_unit)) * render::ModelRenderer::axis_conversion();
    seen.projection = view.view_projection;
    if (fog) {
        seen.fog = render::Fog{glm::make_vec3(fog->colour.data()), fog->start, fog->end};
    }
    const glm::vec3 camera(view.camera_position);
    std::vector<render::ModelRenderer::Instance> instances;
    std::vector<ModelLighting> lightings;
    lightings.reserve(shown_models_.size());
    for (const auto& shown : shown_models_) {
        const auto index = load_model(shown.number);
        if (!index) {
            continue;
        }
        const glm::vec3 from_the_camera =
            glm::vec3(shown.position.x, shown.position.y, shown.position.z) - camera / view.world_unit;
        const auto transform = model::world_transform({from_the_camera.x, from_the_camera.y, from_the_camera.z},
                                                      shown.angles, shown.scale);
        render::ModelRenderer::Instance instance{*index, glm::make_mat4(transform.data())};
        instance.opacity = shown.opacity;
        const auto sphere = model_renderer_.bounding_sphere(*index);
        const glm::vec3 centre =
            glm::vec3(seen.world * instance.transform * glm::vec4(sphere.centre, 1.0F)) + camera;
        if (auto lighting =
                lighting_at({centre.x, centre.y, centre.z}, sphere.radius * shown.scale * view.world_unit)) {
            for (auto& light : lighting->lights) {
                light.position -= camera;
            }
            const auto& kept = lightings.emplace_back(std::move(*lighting));
            instance.lighting = render::Lighting{kept.lights, kept.ambient, kept.specular};
        }
        instances.push_back(instance);
    }
    if (!instances.empty()) {
        model_renderer_.draw(commands, extent, seen, instances);
    }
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
