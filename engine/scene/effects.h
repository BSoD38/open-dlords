#pragma once

#include "engine/assets/effect_textures.h"
#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/data/effect_table.h"
#include "engine/data/scene_rules.h"
#include "engine/data/segment_state.h"
#include "engine/effects/billboard.h"
#include "engine/effects/effect_model.h"
#include "engine/effects/effect_system.h"
#include "engine/effects/light.h"
#include "engine/effects/lightning.h"
#include "engine/effects/active_effects.h"
#include "engine/formats/vec3.h"
#include "engine/level/fog.h"
#include "engine/level/lighting.h"
#include "engine/model/playback.h"
#include "engine/model/pose.h"
#include "engine/render/billboard_renderer.h"
#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/simulation/carried_effects.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace odl::simulation {
class Simulation;
}

namespace odl::scene {

// The world transform of a socket of a body, as `effects::Surroundings::socket_of` returns it: the transform of the
// bone that `sockets` names for the socket, taken from `bones` (the pose of the body's first model), under the body's
// own world transform. For a helm on a body without that bone, the head bone is used (1.5C `0051f1b0`). Empty for a
// body without the bone.
std::optional<std::array<float, 16>> socket_transform(const model::Drawable& body, std::span<const model::Matrix> bones,
                                                      const glm::mat4& body_transform,
                                                      std::span<const std::string> sockets, std::uint8_t socket);

// The launched effects and what they leave behind, with the light and the drawing of each for a frame, and the
// emitters that props carry. Positions are in world units.
class Effects {
public:
    struct Lit {
        formats::Vec3 position;
        effects::Light light;
    };

    // The lights on one model, in the units of the view.
    struct ModelLighting {
        std::vector<render::Light> lights;
        glm::vec3 ambient{0.0F};
        glm::vec3 specular{0.0F};

        // The light indices in `lighting` refer to `lights`.
        static ModelLighting of(const level::ObjectLighting& lighting, std::span<const level::PointLight> lights);
    };
    // Returns the lighting for a bounding sphere in the units of the view. Empty to use the view's own light.
    using ModelLightingAt = std::function<std::optional<ModelLighting>(const formats::Vec3& centre, float radius)>;

    // A texture or a model is loaded when something is first drawn with it. Without `models` no model is drawn. All
    // arguments have to outlive this object.
    Effects(const render::Device& device, VkRenderPass render_pass, const assets::Install& install,
            const data::EffectTable& table, const assets::ModelLibrary* models);

    // See `effects::EffectSystem`.
    std::optional<std::uint32_t> launch(effects::EffectKind kind, const formats::Vec3& from, const formats::Vec3& to,
                                        const effects::Bound& bound = {});
    void end(std::uint32_t id) { effects_.end(id); }
    void advance(float seconds, const effects::Obstacle& obstacle, const formats::Vec3& camera,
                 const effects::Surroundings& around = {});
    // Empty for a kind that the game does not have.
    std::optional<effects::Emitters::Id> add_emitter(std::size_t kind, const formats::Vec3& position,
                                                     const effects::EmitterSetup& setup);
    // The emitter of a prop, which emits until it is removed. The game simulates a new one for the warm-up time, so
    // that the flame is already there when the prop is first seen (1.5C `0050bd00`).
    static constexpr float prop_warm_up_seconds = 3.0F;
    std::optional<effects::Emitters::Id> add_emitter(const level::CarriedEmitter& emitter);
    void move_emitter(effects::Emitters::Id id, const formats::Vec3& position) {
        effects_.emitters().move(id, position);
    }
    void warm_up(effects::Emitters::Id id, const effects::Obstacle& obstacle);
    // Its particles stay until they expire.
    void remove_emitter(effects::Emitters::Id id);
    void clear();

    const std::vector<Lit>& lights() const { return lights_; }
    unsigned burst_frames() const { return effects_.burst_frames(); }
    std::size_t alive() const { return effects_.alive().size(); }
    const std::vector<effects::Effect>& launched() const { return effects_.alive(); }
    std::size_t particles() const { return effects_.emitters().particle_count(); }
    // The emitters that have not been stopped and have time left.
    std::size_t emitting() const;
    // Beams that no effect of a creature or a spell makes, for the next `draw`.
    std::vector<effects::Beam> beams;
    // Puts the pointer that marks the target over a head whose top is at `head`, for the next `draw`, or takes it away.
    // The pointer is a sprite in the Steam version, and a model in the Collector's Edition.
    void point_at(const std::optional<formats::Vec3>& head);
    // To be called inside the render pass, after drawing what the effects go on top of.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const render::BillboardRenderer::View& view,
              const std::optional<level::Fog>& fog, const ModelLightingAt& lighting_at,
              const effects::LightingAt& lighting_of_particles);

private:
    // A model that is animated like a prop, which turns on or off.
    struct Acting {
        model::Playback playback;
        model::Pose pose;
        bool on = false;
    };

    void light_the_frame(bool flicker_anew);
    void act(const effects::EffectModel& shown, std::size_t index);
    void pose(const effects::EffectModel& shown);
    void show_the_frame(const formats::Vec3& camera);
    void gather_billboards(const render::BillboardRenderer::View& view, const effects::LightingAt& lighting_at);
    void load_texture(std::uint16_t number);
    // The renderer's index of a model of the effect table.
    std::optional<std::size_t> load_model(std::uint16_t number);
    void draw_models(VkCommandBuffer commands, VkExtent2D extent, const render::BillboardRenderer::View& view,
                     const std::optional<level::Fog>& fog, const ModelLightingAt& lighting_at);

    const assets::Install& install_;
    const data::EffectTable& table_;
    assets::EffectTextures textures_;
    effects::EffectSystem effects_;
    render::BillboardRenderer renderer_;
    render::ModelRenderer model_renderer_;
    const assets::ModelLibrary* models_;
    std::vector<effects::Billboard> billboards_;
    std::optional<effects::Billboard> pointer_;
    std::vector<effects::Lightning> lightning_;
    std::vector<effects::EffectModel> shown_models_;
    std::set<std::uint16_t> unreadable_;
    // Keyed by effect model number. Empty for a model that cannot be shown.
    std::map<std::uint16_t, std::optional<std::size_t>> loaded_models_;
    // Keyed by the renderer's model index.
    std::map<std::size_t, model::AnimationSet> animations_;
    // Keyed by effect id.
    std::map<std::uint32_t, Acting> acting_;
    std::minstd_rand flickering_;
    std::vector<effects::Flicker> flickers_;
    std::vector<Lit> lights_;
    double seconds_ = 0.0;
};

// Launches the effects for the hits of a simulation's last update.
void launch_effects(Effects& effects, const simulation::Simulation& simulation, const effects::Surroundings& around);

// Has `effects` draw the beams that events have put between props.
void show_beams(Effects& effects, const simulation::Simulation& simulation, std::span<const data::BeamKind> kinds);

// The light that an event has given a prop, at the prop's emitter.
effects::Light light_of(const data::SegmentState::AddedLight& added);

// The emitters of the items that lie in a simulation, and of its corpses that hold items.
class EmittersOfItems {
public:
    // Adds and removes emitters as items appear and disappear.
    void follow(Effects& effects, const simulation::Simulation& simulation);

private:
    // Keyed by item id, and by creature number.
    std::map<std::uint32_t, std::optional<effects::Emitters::Id>> of_items_;
    std::map<std::uint32_t, std::optional<effects::Emitters::Id>> of_bodies_;
};

// The emitters on the hands of creatures, as long as the simulation lists them.
class EmittersOfCreatures {
public:
    // To be called once the creatures have their poses for the frame.
    void follow(Effects& effects, std::span<const simulation::HandEmitter> wanted, const effects::Surroundings& around);

private:
    std::map<simulation::HandEmitter, std::optional<effects::Emitters::Id>> emitting_;
};

// The effects that statuses keep on creatures, as long as the simulation lists them. Each then fades out.
class EffectsOfStatuses {
public:
    void follow(Effects& effects, std::span<const simulation::StatusVisual> wanted,
                const effects::Surroundings& around);

private:
    std::map<simulation::StatusVisual, std::optional<std::uint32_t>> held_;
};

} // namespace odl::scene
