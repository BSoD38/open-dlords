#pragma once

#include "engine/assets/effect_textures.h"
#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/data/effect_table.h"
#include "engine/effects/billboard.h"
#include "engine/effects/effect_model.h"
#include "engine/effects/effect_system.h"
#include "engine/effects/light.h"
#include "engine/effects/lightning.h"
#include "engine/effects/effect_lives.h"
#include "engine/formats/vec3.h"
#include "engine/level/fog.h"
#include "engine/level/lighting.h"
#include "engine/model/playback.h"
#include "engine/model/pose.h"
#include "engine/render/billboard_renderer.h"
#include "engine/render/device.h"
#include "engine/render/model_renderer.h"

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

// The world transform of a socket of a body, as `effects::Surroundings::socket_of` gives it: that
// of the bone that `sockets` names for it, among `bones`, the pose of the body's first model,
// under the body's own world transform. For a helm, the head of a body that has no such bone
// (1.5C `0051f1b0`). Nothing for a body without the bone.
std::optional<std::array<float, 16>> socket_transform(const model::Drawable& body, std::span<const model::Matrix> bones,
                                                      const glm::mat4& body_transform,
                                                      std::span<const std::string> sockets, std::uint8_t socket);

// The effects launched and what they have left, with the light of each for a frame and what is
// drawn of them, and the emitters that props carry. Positions are in world units.
class Effects {
public:
    struct Lit {
        formats::Vec3 position;
        effects::Light light;
    };

    // What lights one model, in the units of the view.
    struct ModelLighting {
        std::vector<render::Light> lights;
        glm::vec3 ambient{0.0F};
        glm::vec3 specular{0.0F};

        // `lighting` has the indices of `lights`.
        static ModelLighting of(const level::ObjectLighting& lighting, std::span<const level::PointLight> lights);
    };
    // For a bounding sphere in the units of the view. Nothing for the light of the view itself.
    using ModelLightingAt = std::function<std::optional<ModelLighting>(const formats::Vec3& centre, float radius)>;

    // A texture and a model are read when something is first drawn with them. Without `models` no
    // model is drawn. All have to outlive it.
    Effects(const render::Device& device, VkRenderPass render_pass, const assets::Install& install,
            const data::EffectTable& table, const assets::ModelLibrary* models);

    // As `effects::EffectSystem` has it.
    void launch(effects::EffectKind kind, const formats::Vec3& from, const formats::Vec3& to,
                const effects::Bound& bound = {});
    void advance(float seconds, const effects::Obstacle& obstacle, const formats::Vec3& camera,
                 const effects::Surroundings& around = {});
    // Nothing for a kind that the game does not have.
    std::optional<effects::Emitters::Id> add_emitter(std::size_t kind, const formats::Vec3& position,
                                                     const effects::EmitterSetup& setup);
    // The emitter of a prop, which emits until it is removed. The game runs one it has just made for
    // the warm-up, so that the flame is there when the prop is first seen (1.5C `0050bd00`).
    static constexpr float prop_warm_up_seconds = 3.0F;
    std::optional<effects::Emitters::Id> add_emitter(const level::CarriedEmitter& emitter);
    void warm_up(effects::Emitters::Id id, const effects::Obstacle& obstacle);
    // Its particles stay until they end.
    void remove_emitter(effects::Emitters::Id id);
    void clear();

    const std::vector<Lit>& lights() const { return lights_; }
    unsigned burst_frames() const { return effects_.burst_frames(); }
    std::size_t alive() const { return effects_.alive().size(); }
    const std::vector<effects::Effect>& launched() const { return effects_.alive(); }
    std::size_t particles() const { return effects_.emitters().particle_count(); }
    // The emitters that have not been stopped and have time left.
    std::size_t emitting() const;
    // To be called inside the render pass, after what the effects are drawn over.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const render::BillboardRenderer::View& view,
              const std::optional<level::Fog>& fog, const ModelLightingAt& lighting_at,
              const effects::LightingAt& lighting_of_particles);

private:
    // A model that is animated as a prop is, turned on or off.
    struct Acting {
        model::Playback playback;
        model::Pose pose;
        bool on = false;
    };

    void light_the_frame(bool flicker_anew);
    void act(const effects::EffectModel& shown, std::size_t index);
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
    std::vector<effects::Lightning> lightning_;
    std::vector<effects::EffectModel> shown_models_;
    std::set<std::uint16_t> unreadable_;
    // Nothing for one that cannot be shown.
    std::map<std::uint16_t, std::optional<std::size_t>> loaded_models_;
    // By the renderer's index of the model.
    std::map<std::size_t, model::AnimationSet> animations_;
    // By the id of the effect.
    std::map<std::uint32_t, Acting> acting_;
    std::minstd_rand flickering_;
    std::vector<effects::Flicker> flickers_;
    std::vector<Lit> lights_;
    double seconds_ = 0.0;
};

// Launches the effects that the blows of the last update of a simulation show.
void launch_blow_effects(Effects& effects, const simulation::Simulation& simulation,
                         const effects::Surroundings& around);

// The emitters of the items that lie in a simulation, and of the bodies there that hold any.
class EmittersOfItems {
public:
    // Adds and removes emitters as the items come and go.
    void follow(Effects& effects, const simulation::Simulation& simulation);

private:
    // By the id of an item, or the number of a creature.
    std::map<std::uint32_t, std::optional<effects::Emitters::Id>> of_items_;
    std::map<std::uint32_t, std::optional<effects::Emitters::Id>> of_bodies_;
};

} // namespace odl::scene
