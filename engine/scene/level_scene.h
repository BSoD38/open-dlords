#pragma once

#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/camera/follow.h"
#include "engine/data/model_table.h"
#include "engine/effects/effect_lives.h"
#include "engine/level/doors.h"
#include "engine/level/fog.h"
#include "engine/level/gear.h"
#include "engine/level/lighting.h"
#include "engine/level/moving_light.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"
#include "engine/render/device.h"
#include "engine/render/level_renderer.h"
#include "engine/render/model_renderer.h"
#include "engine/scene/effects.h"
#include "engine/scene/segment_logic.h"
#include "engine/scene/sky.h"
#include "engine/scene/view.h"
#include "engine/simulation/simulation.h"
#include "engine/sky/sky_models.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <unordered_map>
#include <vector>

namespace odl::scene {

// A level with all that is in it, as it goes on and as it is drawn: its walls, doors and water, and
// lit by its lights the props, the monsters with what they wear and hold, and the items, the effects
// and, over a level under it, the sky. Positions are in level units from the level's origin. A level
// has to be loaded before anything else is asked of the scene.
class LevelScene {
public:
    // Without tables and models a level is empty and without fog or sky. All have to outlive it.
    LevelScene(const render::Device& device, VkRenderPass render_pass, const assets::Install& install,
               const assets::Tables* tables, const assets::ModelLibrary* models);

    // Replaces the level it had. `doors` is how far open the doors are, from 0 for shut to 1.
    // `logic` is that of the level's segment where other levels of it go by it too, and has to
    // outlive the level; without it the scene has one of its own. With `state` the level goes on from
    // there, and `doors` is 0.
    void load(assets::Level level, float doors = 0.0F, SegmentLogic* logic = nullptr,
              const data::LevelState* state = nullptr);
    // Puts the member there whom the player leads, `feet` being in world units, `style` the way in which
    // it holds what is in its hands and `dress` what it is dressed by: see `simulation::Simulation::lead`.
    // Once for a level, and not without tables and models.
    void lead(std::size_t body, const formats::Vec3& feet, float heading, std::uint8_t style,
              const level::MembersDress& dress = {});
    // Has all go on for the last `seconds`, with a member of the party there or without.
    void advance(float seconds, const glm::dvec3& camera, const std::optional<simulation::Member>& member);
    // To be called inside the render pass, once per frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera,
              const std::optional<LightBearer>& bearer);

    const assets::Level& level() const { return level_; }
    simulation::Simulation& simulation() { return *simulation_; }
    const simulation::Simulation& simulation() const { return *simulation_; }
    // For how long the scene has gone on, over all its levels.
    double seconds() const { return seconds_; }
    // Null without tables and models.
    Effects* effects() { return effects_ ? &*effects_ : nullptr; }
    const Effects* effects() const { return effects_ ? &*effects_ : nullptr; }
    // The walls and the doors, in world units.
    effects::Obstacle obstacle() const;
    // What the effects ask of the level, in world units. A creature goes by its number among the
    // creatures, as its actor has it, and the member whom the player leads by any number of the
    // party's. Until another level is loaded.
    effects::Surroundings surroundings() const;
    // For a camera, in world units: the props among them. Until something moves.
    camera::Barriers barriers() const;
    // By the hour and the weather. A level that no segment has is without.
    std::optional<level::Fog> fog() const;
    bool under_the_sky() const { return under_the_sky_; }
    bool has_water() const { return has_water_; }

    // Every prop of the level, those that are not drawn, as the locks of doors are, among them.
    struct PlacedProp {
        // Its number among the objects of the level.
        std::uint32_t object = 0;
        // That it is made with. Nothing for one without a model.
        std::optional<level::BoundingSphere> sphere;
    };
    std::span<const PlacedProp> placed_props() const { return placed_props_; }
    // Those that a member of the party can use, with the spheres that they have now, in world units.
    std::vector<PlacedProp> usable_props() const;
    // Has the member use one. What it does not set off in the game turns on and off all the same.
    void use(std::uint32_t object);
    // Of those that are drawn now.
    std::size_t prop_count() const;
    std::size_t monster_count() const { return end_of_monsters_ - first_monster_; }
    std::size_t item_count() const { return objects_.size() - first_item_; }
    // Whether a monster wears or holds anything.
    bool has_gear() const { return !pieces_.empty() || !bare_bodies_.empty(); }
    // Of the last frame.
    std::size_t visible_props() const { return visible_props_; }

    bool props_shown = true;
    bool monsters_shown = true;
    // What the monsters wear and hold, and the texture swaps that it applies to their bodies.
    bool gear_shown = true;
    bool items_shown = true;
    bool water_shown = true;
    bool fog_shown = true;
    bool sky_shown = true;
    // As `render::LevelRenderer` has them. Unlit objects are in a light of the view's own.
    bool textured = true;
    bool lit = true;
    float lightmap_offset = 0.0F;
    // From 0 to 24.
    float hour = 12.0F;
    // Of the Steam release, from 0 to 3.
    std::size_t weather = sky::fair_weather;
    // Whether the camera is under water, which the game says by the member it follows: the fog and
    // the sky are other ones then.
    bool under_water = false;

private:
    class Loading;

    // What lights an object, by the indices of the lights in `lights_`.
    struct Lit {
        std::optional<level::BoundingSphere> sphere;
        data::LightFactors factors;
        // Of the lasting lights: what it is lit by, and what that is to become.
        std::vector<level::InReach> lit_by = {};
        std::vector<level::InReach> in_reach = {};
    };
    // A monster that does more than stand, or the member whom the player leads.
    struct ActingMonster {
        // Its index among the actors of the simulation. Nothing for the leader.
        std::optional<std::size_t> actor;
        // Its index in `objects_`.
        std::size_t object = 0;
        // The centre of its bounding sphere, in model space.
        glm::vec4 centre{0.0F, 0.0F, 0.0F, 1.0F};
        // Those of `pieces_` that it wears on skeletons of their own.
        std::vector<std::size_t> pieces{};
    };
    // How the prop of the same index among the simulation's is shown.
    struct ActiveModels {
        // Its index in `objects_`.
        std::size_t object = 0;
        // The renderer's indices of its model and of the one that takes its place while it is on.
        std::size_t model = 0;
        std::size_t second_model = 0;
    };
    // What an event shows and hides of a prop: the emitter of one that carries one, the model of
    // any other.
    struct Showable {
        // Its number among the objects of the level.
        std::uint32_t object = 0;
        // Its index in `objects_`. Nothing for one without a model.
        std::optional<std::size_t> drawn_as = std::nullopt;
        bool shown = true;
        std::optional<level::CarriedEmitter> emitter = std::nullopt;
        // While it emits.
        std::optional<effects::Emitters::Id> emitting = std::nullopt;
    };
    // An object that a monster wears or holds.
    struct Piece {
        // The index in `objects_` of the monster.
        std::size_t monster = 0;
        // The renderer's index of its model.
        std::size_t model = 0;
        // The bone of the body's first model it is attached to. Without one it has a skeleton of
        // its own and shares the body's world transform.
        std::optional<std::size_t> bone;
        float scale_relative_to_body = 1.0F;
        // The number of its model in the table of item models, that of the item, and whether the monster no
        // longer has it.
        std::size_t item_model = 0;
        std::uint16_t item = 0;
        bool lost = false;
        // That skeleton's while the monster is in a pose of its own.
        const model::Pose* pose = nullptr;
    };
    // The pose of the props or the monsters that show one model and play the same.
    struct OwnPose {
        std::size_t model = 0;
        model::Playback playback;
        model::Pose pose;
        std::optional<double> posed_at;
        bool used = false;
    };

    void load_objects();
    // The renderer's index of an item's model, which is read when it is first asked for. Nothing for one that
    // cannot be shown.
    std::optional<std::size_t> item_model(std::size_t number);
    // Makes the items the last of the objects, as they lie there now.
    void show_items();
    const model::AnimationSet& animations_of(std::size_t model) const;
    void place_level_models();
    void place(const ActingMonster& monster);
    bool is_seen(const ActingMonster& monster) const;
    // Null for a creature that does not act here.
    const ActingMonster* acting(std::uint32_t creature) const;
    void show_active_props();
    void show_what_events_say();
    void give_own_poses();
    // Null for a prop that never moves.
    const simulation::ActiveProp* active_prop(std::uint32_t object) const;
    const model::Pose* own_pose(std::size_t model, const model::Playback& playback);
    void find_lights_of(Lit& object) const;
    void find_lights_of_all();
    void fade_lights(float seconds);

    // The lights that join those of the level for a frame: the party's and those of the effects.
    void gather_lights(const Camera& camera, const std::optional<LightBearer>& bearer);
    void light_objects(const std::vector<bool>& visible);
    void draw_objects(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera, const glm::mat4& to_clip,
                      const std::optional<level::Fog>& fog);
    void draw_effects(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera,
                      const std::optional<level::Fog>& fog);
    effects::ParticleLighting lighting_of_particles(const formats::Vec3& emitter) const;
    render::ModelRenderer::Instance worn_by(const render::ModelRenderer::Instance& body, const Piece& piece) const;

    // Only for a level of a segment.
    data::FogColour::Rgb fog_colour() const;
    // One for each of the level's models, or none in a level without doors.
    const std::vector<level::ModelPlacement>& placements() const { return simulation_->doors().placements(); }
    std::span<const level::PointLight> lasting_lights() const { return std::span(lights_).first(lasting_lights_); }
    std::span<const level::PointLight> lights_of_the_frame() const {
        return std::span(lights_).subspan(lasting_lights_);
    }

    const assets::Install& install_;
    const assets::Tables* tables_;
    const assets::ModelLibrary* models_;
    const bool steam_release_;
    const level::PartyLight party_light_;
    render::LevelRenderer renderer_;
    render::ModelRenderer object_renderer_;
    Sky sky_;
    std::optional<Effects> effects_;

    assets::Level level_;
    bool has_water_ = false;
    bool under_the_sky_ = false;
    std::optional<SegmentLogic> own_logic_;
    // It reads the level, the logic and the models.
    std::optional<simulation::Simulation> simulation_;
    double seconds_ = 0.0;
    std::minstd_rand flickering_;
    unsigned flicker_ = 0;

    // The props, from `first_monster_` on the monsters, from `end_of_monsters_` on the member whom the
    // player leads, and from `first_item_` on the items.
    std::vector<render::ModelRenderer::Instance> objects_;
    std::size_t first_monster_ = 0;
    std::size_t end_of_monsters_ = 0;
    std::size_t first_item_ = 0;
    // Which items those are, and what `LyingItems::changes` was then.
    std::vector<std::uint32_t> shown_items_;
    std::uint32_t item_changes_ = 0;
    std::map<std::size_t, std::optional<std::size_t>> item_models_;
    EmittersOfItems emitters_of_items_;
    // One for each of `objects_`.
    std::vector<Lit> lit_objects_;
    // The renderer's indices of the models of props and of monsters that move without being told to.
    std::vector<std::size_t> moving_props_;
    std::vector<std::size_t> moving_monsters_;
    // By the renderer's index of each model that has any.
    std::unordered_map<std::size_t, model::AnimationSet> animations_;
    std::vector<PlacedProp> placed_props_;
    // One for each prop of the level.
    std::vector<Showable> showable_props_;
    std::vector<ActiveModels> active_props_;
    std::vector<ActingMonster> acting_monsters_;
    std::vector<Piece> pieces_;
    // The monsters whose bodies get texture swaps from what they wear: by the index of each in
    // `objects_`, the renderer's index of its body without the swaps.
    std::unordered_map<std::size_t, std::size_t> bare_bodies_;
    std::vector<std::unique_ptr<OwnPose>> own_poses_;

    // Every light of the level and of what its props carry, and after those the ones of the frame.
    std::vector<level::PointLight> lights_;
    std::size_t lasting_lights_ = 0;
    // Those of all the objects of the frame.
    std::vector<render::Light> object_lights_;
    std::vector<render::ModelRenderer::Instance> held_;
    // What the frame draws.
    std::vector<render::ModelRenderer::Instance> drawn_;
    std::size_t visible_props_ = 0;
    // One for each of the level's models, or none in a level without doors.
    std::vector<glm::mat4> model_transforms_;
};

} // namespace odl::scene
