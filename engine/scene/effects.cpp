#include "engine/scene/effects.h"

#include "engine/model/world_transform.h"
#include "engine/render/culling.h"
#include "engine/simulation/prop_animation.h"
#include "engine/simulation/simulation.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iterator>
#include <string>
#include <vector>

namespace odl::scene {

namespace {

// Starts what is `wanted` and not in `kept`, and stops what is kept and no longer wanted.
template <typename Of, typename Id, typename Start, typename Stop>
void keep(std::map<Of, std::optional<Id>>& kept, std::span<const Of> wanted, Start start, Stop stop) {
    std::erase_if(kept, [&](const auto& each) {
        const bool gone = std::ranges::find(wanted, each.first) == wanted.end();
        if (gone && each.second) {
            stop(*each.second);
        }
        return gone;
    });
    for (const auto& each : wanted) {
        if (!kept.contains(each)) {
            kept.emplace(each, start(each));
        }
    }
}

// The game picks a new flicker for the light of an effect in every frame it draws.
constexpr double flickers_per_second = 60.0;

// The pointer over the target, in the effect table of the Steam version and in that of the Collector's Edition.
constexpr std::uint16_t pointer_texture = 141;
constexpr std::uint16_t pointer_model = 29;

} // namespace

std::optional<std::array<float, 16>> socket_transform(const model::Drawable& body, std::span<const model::Matrix> bones,
                                                      const glm::mat4& body_transform,
                                                      std::span<const std::string> sockets, std::uint8_t socket) {
    if (socket >= sockets.size()) {
        return std::nullopt;
    }
    auto bone = body.bone_of(sockets[socket]);
    if (!bone && socket == effects::helm_socket) {
        bone = body.bone_of("Bip01 Head");
    }
    if (!bone || *bone >= bones.size()) {
        return std::nullopt;
    }
    std::array<float, 16> transform{};
    std::ranges::copy_n(glm::value_ptr(body_transform * glm::make_mat4(bones[*bone].data())), 16, transform.begin());
    return transform;
}

Effects::Effects(const render::Device& device, VkRenderPass render_pass, const assets::Install& install,
                 const data::EffectTable& table, const assets::ModelLibrary* models)
    : install_(install), table_(table),
      textures_(models != nullptr ? models->effect_textures() : assets::EffectTextures(install, table)),
      effects_(table, textures_.frame_counts()),
      renderer_(device, render_pass), model_renderer_(device, render_pass), models_(models) {
    if (models_ == nullptr) {
        return;
    }
    if (install_.is_steam_version()) {
        load_texture(pointer_texture);
    } else {
        load_model(pointer_model);
    }
}

Effects::ModelLighting Effects::ModelLighting::of(const level::ObjectLighting& lighting,
                                                  std::span<const level::PointLight> lights) {
    ModelLighting model_lights{
        {}, glm::make_vec3(lighting.ambient.data()), glm::make_vec3(lighting.specular.data())};
    for (const auto& light : lighting.lights) {
        const auto& at = lights[light.source].position;
        model_lights.lights.push_back({{at.x, at.y, at.z}, light.range, glm::make_vec3(light.colour.data())});
    }
    return model_lights;
}

std::optional<std::uint32_t> Effects::launch(effects::EffectKind kind, const formats::Vec3& from,
                                             const formats::Vec3& to, const effects::Bound& bound) {
    const auto id = effects_.launch(kind, from, to, bound);
    light_frame(false);
    return id;
}

void Effects::advance(float seconds, const effects::Obstacle& obstacle, const formats::Vec3& camera,
                      const effects::Surroundings& around) {
    const auto flickers_before = static_cast<std::uint64_t>(seconds_ * flickers_per_second);
    seconds_ += std::max(seconds, 0.0F);
    effects_.advance(seconds, obstacle, camera, around);
    model_renderer_.advance(seconds);
    light_frame(static_cast<std::uint64_t>(seconds_ * flickers_per_second) != flickers_before);
    show_frame(camera);
}

std::optional<effects::Emitters::Id> Effects::add_emitter(std::size_t kind, const formats::Vec3& position,
                                                          const effects::EmitterSetup& setup) {
    return effects_.emitters().make(kind, position, setup);
}

std::optional<effects::Emitters::Id> Effects::add_emitter(const level::CarriedEmitter& emitter) {
    // shortcut: every emitter is simulated in every step, while the game runs one only while its prop is drawn; skip
    // those out of view if a level with hundreds of them costs too much.
    // The game gives the emitter of a prop this direction.
    return effects_.emitters().make(
        emitter.setup.kind, emitter.position,
        {formats::Vec3{0.0F, 1.0F, 0.0F}, emitter.setup.textures, emitter.setup.scale, true});
}

void Effects::warm_up(effects::Emitters::Id id, const effects::Obstacle& obstacle) {
    effects_.emitters().run(id, prop_warm_up_seconds, obstacle);
}

void Effects::remove_emitter(effects::Emitters::Id id) {
    effects_.emitters().stop(id);
}

std::size_t Effects::emitting() const {
    return static_cast<std::size_t>(std::ranges::count_if(
        effects_.emitters().alive(), [](const effects::Emitter& emitter) { return emitter.seconds_left > 0.0F; }));
}

void Effects::clear() {
    effects_.clear();
    flickers_.clear();
    lights_.clear();
    billboards_.clear();
    lightning_.clear();
    shown_models_.clear();
    pointer_.reset();
    acting_.clear();
    beams.clear();
}

std::optional<std::size_t> Effects::load_model(std::uint16_t number) {
    const auto [known, is_new] = loaded_models_.try_emplace(number);
    if (is_new && models_ != nullptr && number < table_.models.size()) {
        try {
            if (auto drawable = models_->load_model(table_.models[number])) {
                known->second = model_renderer_.add(std::move(*drawable));
            } else {
                install_.report("effect model " + std::to_string(number) + ": the game has no file for it");
            }
        } catch (const std::exception& error) {
            install_.report("effect model " + std::to_string(number) + ": " + error.what());
        }
    }
    return known->second;
}

void Effects::load_texture(std::uint16_t number) {
    if (renderer_.has_texture(number) || unreadable_.contains(number)) {
        return;
    }
    try {
        renderer_.set_texture(number, textures_.load(number));
    } catch (const std::exception& error) {
        unreadable_.insert(number);
        install_.report("effect texture " + std::to_string(number) + ": " + error.what());
    }
}

void Effects::gather_billboards(const render::BillboardRenderer::View& view, const effects::LightingAt& lighting_at) {
    const auto to_camera_space = [&](const formats::Vec3& at) {
        return glm::vec3(glm::dvec3(at.x, at.y, at.z) * double{view.world_unit} - view.camera_position);
    };
    const effects::InView in_view = [&](const formats::Vec3& low, const formats::Vec3& high) {
        return !render::outside_frustum(view.view_projection, {to_camera_space(low), to_camera_space(high)});
    };
    const glm::vec3 camera(view.camera_position / double{view.world_unit});
    billboards_.clear();
    if (pointer_) {
        billboards_.push_back(*pointer_);
    }
    effects_.billboards(billboards_, {camera.x, camera.y, camera.z}, lighting_at, in_view);
    for (const auto& beam : beams) {
        effects::add_beam(billboards_, beam, {camera.x, camera.y, camera.z});
    }
    for (const auto& billboard : billboards_) {
        load_texture(billboard.texture);
    }
}

void Effects::show_frame(const formats::Vec3& camera) {
    // Loads textures for out-of-view emitters too, so that turning to one does not wait for a file.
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
    std::erase_if(acting_, [&](const auto& acting) {
        return std::ranges::none_of(shown_models_, [&](const auto& shown) { return shown.effect == acting.first; });
    });
    for (const auto& shown : shown_models_) {
        pose(shown);
    }
}

void Effects::pose(const effects::EffectModel& shown) {
    const auto index = load_model(shown.number);
    if (!index) {
        return;
    }
    const auto& drawable = model_renderer_.drawable(*index);
    if (shown.turned) {
        act(shown, *index);
    } else if (drawable.animation && !drawable.animation->still()) {
        model_renderer_.set_pose(drawable.pose(&*drawable.animation, static_cast<float>(seconds_)), *index);
    }
}

// 1.5C `005253d0`, Steam `00547b10`.
void Effects::point_at(const std::optional<formats::Vec3>& head) {
    pointer_.reset();
    std::erase_if(shown_models_, [](const auto& shown) { return shown.number == pointer_model; });
    if (!head) {
        return;
    }
    if (install_.is_steam_version()) {
        constexpr float half_size = 128.0F;
        constexpr float max_rise = 256.0F;
        // It rises for half a second and sinks for half a second.
        const auto rise = max_rise * (1.0F - std::abs(static_cast<float>(std::fmod(seconds_, 1.0)) * 2.0F - 1.0F));
        pointer_ = effects::Billboard{.centre = *head + formats::Vec3{0.0F, half_size + rise, 0.0F},
                                      .half_width = half_size,
                                      .half_height = half_size,
                                      .texture = pointer_texture,
                                      .opacity = 224.0F / 255.0F,
                                      .blend = effects::Blend::Alpha};
        return;
    }
    shown_models_.push_back({.number = pointer_model,
                             .position = *head + formats::Vec3{0.0F, 256.0F, 0.0F},
                             .angles = {},
                             .scale = 3.0F,
                             .opacity = 191.0F / 255.0F});
    pose(shown_models_.back());
}

// Turns a model on and off as the game does for a prop (1.5C `0044a9a0`).
void Effects::act(const effects::EffectModel& shown, std::size_t index) {
    const auto& drawable = model_renderer_.drawable(index);
    const auto [animations, is_first_of_model] = animations_.try_emplace(index);
    if (is_first_of_model && !drawable.models.empty()) {
        try {
            animations->second = models_->animations(table_.models[shown.number], drawable.models.front());
        } catch (const std::exception& error) {
            install_.report("the animations of effect model " + std::to_string(shown.number) + ": " + error.what());
        }
    }
    const auto [acting, is_new] = acting_.try_emplace(shown.effect);
    if (is_new || acting->second.on != shown.turned->on) {
        acting->second.on = shown.turned->on;
        simulation::act(acting->second.playback, animations->second,
                        acting->second.on ? simulation::PropAction::TurnOn : simulation::PropAction::TurnOff, 0,
                        seconds_ - double{shown.turned->seconds});
    }
    acting->second.playback.update(seconds_);
    acting->second.pose = model::pose_at(drawable, animations->second, acting->second.playback, seconds_);
}

void Effects::draw(VkCommandBuffer commands, VkExtent2D extent, const render::BillboardRenderer::View& view,
                   const std::optional<level::Fog>& fog, const ModelLightingAt& lighting_at,
                   const effects::LightingAt& lighting_of_particles) {
    gather_billboards(view, lighting_of_particles);
    draw_models(commands, extent, view, fog, lighting_at);
    renderer_.draw(commands, extent, view, billboards_, lightning_);
}

void Effects::draw_models(VkCommandBuffer commands, VkExtent2D extent, const render::BillboardRenderer::View& view,
                          const std::optional<level::Fog>& fog, const ModelLightingAt& lighting_at) {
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
        const glm::vec3 to_camera_space =
            glm::vec3(shown.position.x, shown.position.y, shown.position.z) - camera / view.world_unit;
        auto transform = model::world_transform({to_camera_space.x, to_camera_space.y, to_camera_space.z},
                                                shown.angles, shown.scale);
        if (shown.transform) {
            const auto in_model_axes = model::world_transform(
                {camera.x / view.world_unit, camera.y / view.world_unit, camera.z / view.world_unit}, {}, 1.0F);
            transform = *shown.transform;
            for (const std::size_t axis : {12U, 13U, 14U}) {
                transform[axis] -= in_model_axes[axis];
            }
        }
        render::ModelRenderer::Instance instance{*index, glm::make_mat4(transform.data())};
        instance.opacity = shown.opacity;
        if (const auto acting = acting_.find(shown.effect); shown.turned && acting != acting_.end()) {
            instance.pose = &acting->second.pose;
        }
        const float scale = glm::length(glm::vec3(instance.transform[0]));
        const auto sphere = model_renderer_.bounding_sphere(*index);
        const glm::vec3 centre =
            glm::vec3(seen.world * instance.transform * glm::vec4(sphere.centre, 1.0F)) + camera;
        if (auto lighting = lighting_at({centre.x, centre.y, centre.z}, sphere.radius * scale * view.world_unit)) {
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

void Effects::light_frame(bool flicker_anew) {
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

void launch_effects(Effects& effects, const simulation::Simulation& simulation, const effects::Surroundings& around) {
    constexpr float shield_forward_offset = 128.0F;
    for (const auto& effect : simulation.effect_launches()) {
        auto from = effect.from;
        auto to = effect.to;
        const auto socket =
            effect.shield ? around.socket_of(effect.shield->creature, effect.shield->socket) : std::nullopt;
        if (socket) {
            const auto place = effects::position_of(*socket);
            const auto offset = effect.shield->hit_origin - place;
            const float apart = length(offset);
            from = to = place + (apart > 0.0F ? offset * (shield_forward_offset / apart) : formats::Vec3{});
        }
        effects.launch(effects::EffectKind{effect.kind}, from, to,
                       {.source = effect.source,
                        .target = effect.creature,
                        .source_socket = effect.source_socket,
                        .flight = effect.flight});
    }
    // 1.5C `00527fc0`.
    constexpr std::size_t dust_emitter = 65;
    constexpr std::uint16_t road_dust = 129;
    constexpr std::uint16_t smoke = 109;
    for (const auto& dust : simulation.dust()) {
        effects.add_emitter(dust_emitter, dust.feet,
                            {std::nullopt, {dust.large ? smoke : road_dust}, dust.large ? 2.0F : 1.0F});
    }
}

void show_beams(Effects& effects, const simulation::Simulation& simulation, std::span<const data::BeamKind> kinds) {
    effects.beams.clear();
    for (const auto& [kind, from, to] : simulation.beams()) {
        if (kind < kinds.size()) {
            const auto& [half_width, colour, opacity] = kinds[kind];
            const auto to_unit = [](std::uint8_t channel) { return static_cast<float>(channel) / 255.0F; };
            effects.beams.push_back({from, to, half_width, {to_unit(colour[0]), to_unit(colour[1]), to_unit(colour[2])},
                                     to_unit(opacity)});
        }
    }
}

effects::Light light_of(const data::SegmentState::AddedLight& added) {
    const auto& colour = added.colour;
    return {{static_cast<float>(colour[0]), static_cast<float>(colour[1]), static_cast<float>(colour[2])},
            added.radius};
}

void EmittersOfItems::follow(Effects& effects, const simulation::Simulation& simulation) {
    const auto keep = [&](auto& emitting, const std::map<std::uint32_t, level::CarriedEmitter>& wanted) {
        std::erase_if(emitting, [&](const auto& one) {
            const bool gone = !wanted.contains(one.first);
            if (gone && one.second) {
                effects.remove_emitter(*one.second);
            }
            return gone;
        });
        for (const auto& [number, emitter] : wanted) {
            if (const auto was = emitting.find(number); was == emitting.end()) {
                emitting.emplace(number, effects.add_emitter(emitter));
            } else if (was->second) {
                effects.move_emitter(*was->second, emitter.position);
            }
        }
    };
    std::map<std::uint32_t, level::CarriedEmitter> wanted;
    for (const auto& item : simulation.items().all()) {
        if (const auto emitter = level::carried_emitter(item.ground_item)) {
            wanted.emplace(item.id, *emitter);
        }
    }
    keep(item_effects_, wanted);
    wanted.clear();
    // Steam `0056e3e0`.
    for (const auto& actor : simulation.actors()) {
        if (!actor.holds.empty()) {
            const auto above_creature = actor.creature.position + formats::Vec3{0.0F, level::item_emitter_height, 0.0F};
            wanted.emplace(actor.creature.number, level::CarriedEmitter{above_creature, level::blue_stars});
        }
    }
    keep(body_effects_, wanted);
}

void EmittersOfCreatures::follow(Effects& effects, std::span<const simulation::HandEmitter> wanted,
                                 const effects::Surroundings& around) {
    std::vector<simulation::HandEmitter> there;
    std::ranges::copy_if(wanted, std::back_inserter(there), [&](const simulation::HandEmitter& emitter) {
        return around.body_of(emitter.creature).has_value();
    });
    const auto place_of = [&](const simulation::HandEmitter& emitter) {
        return effects::place_on(*around.body_of(emitter.creature), emitter.creature, emitter.socket, around);
    };
    keep(
        emitting_, std::span<const simulation::HandEmitter>(there),
        [&](const simulation::HandEmitter& emitter) {
            return effects.add_emitter(emitter.emitter, place_of(emitter),
                                       {.direction = {}, .textures = emitter.textures, .lasting = true});
        },
        [&](effects::Emitters::Id id) { effects.remove_emitter(id); });
    for (const auto& [emitter, id] : emitting_) {
        if (id) {
            effects.move_emitter(*id, place_of(emitter));
        }
    }
}

void EffectsOfStatuses::follow(Effects& effects, std::span<const simulation::StatusVisual> wanted,
                               const effects::Surroundings& around) {
    std::vector<simulation::StatusVisual> there;
    std::ranges::copy_if(wanted, std::back_inserter(there), [&](const simulation::StatusVisual& effect) {
        const auto body = around.body_of(effect.creature);
        return body && body->alive;
    });
    keep(
        held_, std::span<const simulation::StatusVisual>(there),
        [&](const simulation::StatusVisual& effect) {
            const auto feet = around.body_of(effect.creature)->position;
            return effects.launch(effects::EffectKind{effect.kind}, feet, feet,
                                  {.target = effect.creature, .socket = effect.socket});
        },
        [&](std::uint32_t id) { effects.end(id); });
}

} // namespace odl::scene
