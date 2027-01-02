#pragma once

#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/camera/follow.h"
#include "engine/data/model_table.h"
#include "engine/effects/active_effects.h"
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
#include "engine/scene/item_models.h"
#include "engine/scene/portrait.h"
#include "engine/scene/segment_logic.h"
#include "engine/scene/shown_props.h"
#include "engine/scene/sky.h"
#include "engine/scene/view.h"
#include "engine/simulation/simulation.h"
#include "engine/sky/sky_models.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <unordered_map>
#include <vector>

namespace odl::scene {

// A level with everything in it, as it is simulated and drawn: walls, doors and water; props, monsters with what they
// wear and hold, and items, all lit by the level's lights; effects; and, over a level under it, the sky. Positions
// are in level units from the level's origin. A level has to be loaded before anything else is asked of the scene.
class LevelScene {
public:
    // Without tables and models a level is empty and without fog or sky. All arguments have to outlive the scene.
    // `difficulty` is the monster difficulty of `rules::CombatRules`.
    LevelScene(const render::Device& device, VkRenderPass render_pass, const assets::Install& install,
               const assets::Tables* tables, const assets::ModelLibrary* models, int difficulty = 1);
    ~LevelScene();

    // Replaces the current level. `doors` is how far open the doors are, from 0 for shut to 1. `logic` is the logic
    // of the level's segment, where other levels of the segment share it, and has to outlive the level. Without it
    // the scene creates its own. With `state` the level resumes from it, and `doors` is 0.
    void load(assets::Level level, float doors = 0.0F, SegmentLogic* logic = nullptr,
              const data::LevelState* state = nullptr);
    // Starts the current level again from `state`, with every door shut that it does not mention. The walls and the
    // models stay loaded. `logic` is as for `load`. The previous logic is not used any more.
    void restart(SegmentLogic* logic, const data::LevelState* state);
    // The monster difficulty from the next `load` or `restart` on.
    void set_difficulty(int difficulty) { difficulty_ = difficulty; }
    // Adds the player character. `feet` is in world units, `style` is its weapon stance and `dress` is what it is
    // dressed by: see `simulation::Simulation::set_player`. To be called once per level, and only with tables and
    // models.
    void set_player(std::size_t body_type, const formats::Vec3& feet, float heading, std::uint8_t style,
                    const level::PlayerOutfit& dress = {});
    // Dresses the player again. Does nothing when `style` and `dress` are what it has. A player that is drawn already
    // keeps both what it wears and its stance until another thread has loaded the models of `dress`: to be called once
    // per frame.
    void dress_player(std::uint8_t style, const level::PlayerOutfit& dress);
    // What the player is drawn dressed by. Null without a player.
    const level::PlayerOutfit* player_outfit() const { return player_outfit_ ? &*player_outfit_ : nullptr; }
    // Advances the level by `seconds`, with or without a player character in it.
    void advance(float seconds, const glm::dvec3& camera, const std::optional<simulation::Target>& player);
    // To be called inside the render pass, once per frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera,
              const std::optional<LightBearer>& bearer);
    // Whether the creature with this number, or the player, is among what is drawn. One that has just come is not yet
    // while its models are being loaded.
    bool draws(std::uint32_t creature) const { return acting(creature) != nullptr; }
    // Draws the player alone, or the creature with the number `of`, for an image of it as `take` has it turned, seen
    // and lit. To be called inside a render pass of its own, while no frame of `draw` is in flight. Draws nothing when
    // `draws` says so.
    void draw_portrait(VkCommandBuffer commands, VkExtent2D extent, const TakePortrait& take,
                       std::uint32_t of = level::player_number);

    const assets::Level& level() const { return level_; }
    simulation::Simulation& simulation() { return *simulation_; }
    const simulation::Simulation& simulation() const { return *simulation_; }
    // The total time the scene has run, over all its levels.
    double seconds() const { return seconds_; }
    // Null without tables and models.
    Effects* effects() { return effects_ ? &*effects_ : nullptr; }
    const Effects* effects() const { return effects_ ? &*effects_ : nullptr; }
    // The walls and the doors, in world units.
    effects::Obstacle obstacle() const;
    // What the effects query about the level, in world units. A creature is identified by its creature number, as its
    // actor has it, and the player by `level::player_number`. Valid until another level is loaded.
    effects::Surroundings surroundings() const;
    // The camera barriers, props included, in world units. Valid until something moves.
    camera::Barriers barriers() const;
    // The fog for the hour and the weather. Empty for a level that belongs to no segment.
    std::optional<level::Fog> fog() const;
    bool is_under_sky() const { return is_under_sky_; }
    bool has_water() const { return has_water_; }

    // Every prop of the level, including those that are not drawn, such as the locks of doors.
    struct PlacedProp {
        // Its object number in the level.
        std::uint32_t object = 0;
        // The bounding sphere it is created with. Empty for a prop without a model.
        std::optional<level::BoundingSphere> sphere;
    };
    std::span<const PlacedProp> placed_props() const { return placed_props_; }
    // The props that a player character can use, with their current bounding spheres, in world units.
    std::vector<PlacedProp> usable_props() const;
    // Of the props, where these are now.
    std::vector<level::PropSound> prop_sounds() const;
    // Makes the player character use a prop. False when nothing comes of it.
    bool use(std::uint32_t object);
    // The number of props that are drawn now.
    std::size_t prop_count() const;
    std::size_t monster_count() const { return end_of_monsters_ - first_monster_; }
    std::size_t item_count() const { return objects_.size() - first_item_; }
    bool has_gear() const { return !pieces_.empty() || !bare_bodies_.empty(); }
    // In the last frame.
    std::size_t visible_props() const { return visible_props_; }

    bool props_shown = true;
    bool monsters_shown = true;
    // What the monsters wear and hold, and the texture swaps that this applies to their bodies.
    bool gear_shown = true;
    bool items_shown = true;
    bool water_shown = true;
    bool fog_shown = true;
    bool sky_shown = true;
    // See `render::LevelRenderer`. When `lit` is false, objects get the view's own light.
    bool textured = true;
    bool lit = true;
    float lightmap_offset = 0.0F;
    // From 0 to 24.
    float hour = 12.0F;
    // Steam release only, from 0 to 3.
    std::size_t weather = sky::fair_weather;
    // Whether the camera is under water, which the game decides by the player it follows. The fog and the sky are
    // different then.
    bool under_water = false;

private:
    class Loading;

    // What lights an object, as indices into `lights_`.
    struct Lit {
        std::optional<level::BoundingSphere> sphere;
        data::LightFactors factors;
        // Permanent lights only: `lit_by` is what lights the object now, and `in_reach` is what that fades towards.
        std::vector<level::InReach> lit_by = {};
        std::vector<level::InReach> in_reach = {};
    };
    // A monster that does more than stand, or the player.
    struct ActingMonster {
        // Its index among the actors of the simulation. Empty for the player.
        std::optional<std::size_t> actor;
        // Its index in `objects_`.
        std::size_t object = 0;
        // The centre of its bounding sphere, in model space.
        glm::vec4 centre{0.0F, 0.0F, 0.0F, 1.0F};
        // The indices of those `pieces_` it wears that have their own skeleton.
        std::vector<std::size_t> pieces{};
    };
    // What an event shows and hides of a prop: the emitter of a prop that carries one, else the model.
    struct Showable {
        // Its number among the objects of the level.
        std::uint32_t object = 0;
        // Its index in `objects_`. Empty for a prop without a model.
        std::optional<std::size_t> render_index = std::nullopt;
        bool shown = true;
        std::optional<level::CarriedEmitter> emitter = std::nullopt;
        // Set while the emitter emits.
        std::optional<effects::Emitters::Id> emitting = std::nullopt;
    };
    // An item that a monster wears or holds.
    struct Piece {
        // The index in `objects_` of the monster.
        std::size_t monster = 0;
        // The renderer's index of its model.
        std::size_t model = 0;
        // The bone of the body's first model it is attached to. Without one it has its own skeleton and uses the
        // body's world transform.
        std::optional<std::size_t> bone;
        float scale_relative_to_body = 1.0F;
        // Its model's index in the table of item models, and whether the monster no longer has it.
        std::size_t item_model = 0;
        bool lost = false;
        // The pose of its own skeleton while the monster has its own pose.
        const model::Pose* pose = nullptr;
    };

    // Makes the simulation and the objects of the level.
    void start(float doors, SegmentLogic* logic, const data::LevelState* state);
    void add_objects();
    // Rebuilds the item objects, at the end of `objects_`, from where the items lie now. An item whose model is still
    // being read is left out.
    void show_items();
    // Removes the player and the items, which follow the monsters in `objects_`, and puts them there again.
    void remove_player_and_items();
    void add_player_and_items();
    // The models of the player in a weapon stance.
    Loading& models_of_player(std::uint8_t style);
    // Adds a creature that the simulation has spawned in mid-play. It is drawn once its models are loaded.
    void add_spawned(const level::Spawn& spawn);
    // Draws the spawned creatures whose models have come.
    void show_arrived();
    const model::AnimationSet& animations_of(std::size_t model) const;
    void place_level_models();
    void place(const ActingMonster& monster);
    bool is_seen(const ActingMonster& monster) const;
    // Null for a creature that does not act here.
    const ActingMonster* acting(std::uint32_t creature) const;
    // Gives the props that turn their models and their poses.
    void show_active_props();
    void apply_event_visibility();
    // An event has hidden it or faded it out.
    bool is_hidden(const Showable& prop) const;
    // Moves what is drawn of the props and the items that events move.
    void show_moved();
    level::CarriedEmitter emitter_of(const Showable& prop) const;
    // Gives the acting monsters their poses.
    void give_own_poses();
    void align_to_ledge(render::ModelRenderer::Instance& body) const;
    // Null for a prop that never moves.
    const simulation::ActiveProp* active_prop(std::uint32_t object) const;
    void find_lights_of(Lit& object) const;
    void find_all_lights();
    void fade_lights(float seconds);

    // The per-frame lights added to those of the level: the player's and those of the effects.
    void gather_lights(const Camera& camera, const std::optional<LightBearer>& bearer);
    void light_circling_objects();
    // The lights that events have given props with emitters, each at its emitter.
    std::vector<Effects::Lit> added_lights() const;
    void light_objects(const std::vector<bool>& visible);
    void draw_objects(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera, const glm::mat4& to_clip,
                      const std::optional<level::Fog>& fog);
    void draw_effects(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera,
                      const std::optional<level::Fog>& fog);
    effects::ParticleLighting lighting_of_particles(const formats::Vec3& emitter) const;
    render::ModelRenderer::Instance worn_by(const render::ModelRenderer::Instance& body, const Piece& piece) const;

    // Only for a level that belongs to a segment.
    data::FogColour::Rgb fog_colour() const;
    // One for each of the level's models, or none in a level without doors.
    const std::vector<level::ModelPlacement>& placements() const { return simulation_->doors().placements(); }
    std::span<const level::PointLight> lasting_lights() const { return std::span(lights_).first(lasting_lights_); }
    std::span<const level::PointLight> frame_lights() const {
        return std::span(lights_).subspan(lasting_lights_);
    }

    const assets::Install& install_;
    const assets::Tables* tables_;
    const assets::ModelLibrary* models_;
    const bool steam_version_;
    int difficulty_;
    const level::PlayerLight player_light_;
    render::LevelRenderer renderer_;
    render::ModelRenderer object_renderer_;
    Sky sky_;
    std::optional<Effects> effects_;

    assets::Level level_;
    bool has_water_ = false;
    bool is_under_sky_ = false;
    std::optional<SegmentLogic> own_logic_;
    // Reads the level, the logic and the models.
    std::optional<simulation::Simulation> simulation_;
    double seconds_ = 0.0;
    std::minstd_rand flickering_;
    unsigned flicker_ = 0;

    // The props, then the monsters from `first_monster_`, the player from `end_of_monsters_`, and the items from
    // `first_item_`.
    std::vector<render::ModelRenderer::Instance> objects_;
    std::size_t first_monster_ = 0;
    std::size_t end_of_monsters_ = 0;
    std::size_t first_item_ = 0;
    // The ids of the shown items, and the value of `GroundItems::changes` when they were shown.
    std::vector<std::uint32_t> shown_items_;
    std::uint32_t item_changes_ = 0;
    bool missiles_shown_ = false;
    ItemModels item_models_{install_, [this](std::size_t number) { return models_->load_item_model(number); },
                            [this](std::size_t, model::Drawable drawable) {
                                return object_renderer_.add(std::move(drawable));
                            }};
    EmittersOfItems emitters_of_items_;
    EmittersOfCreatures emitters_of_creatures_;
    EffectsOfStatuses effects_of_statuses_;
    // One for each of `objects_`.
    std::vector<Lit> lit_objects_;
    // The renderer's indices of the prop models and monster models that animate on their own.
    std::vector<std::size_t> moving_props_;
    std::vector<std::size_t> moving_monsters_;
    // Keyed by renderer model index, for the models that have animations.
    std::unordered_map<std::size_t, model::AnimationSet> animations_;
    std::vector<PlacedProp> placed_props_;
    // One for each prop of the level.
    std::vector<Showable> showable_props_;
    // For each of the simulation's props, its index in `objects_`.
    std::vector<std::size_t> active_props_;
    ShownProps shown_props_;
    std::vector<ActingMonster> acting_monsters_;
    std::vector<Piece> pieces_;
    // The monsters whose bodies get texture swaps from what they wear: maps the index of each in `objects_` to the
    // renderer's index of its body without the swaps.
    std::unordered_map<std::size_t, std::size_t> bare_bodies_;
    // Of the acting monsters.
    OwnPoses own_poses_;
    std::optional<level::PlayerOutfit> player_outfit_;
    // The models of everything else. Empty for a level that has not been started.
    std::unique_ptr<Loading> models_of_objects_;
    // The spawned creatures that are not drawn yet, oldest first, and what another thread loads for the oldest.
    struct Arriving {
        level::Creature creature;
        std::size_t actor;
    };
    std::deque<Arriving> arriving_;
    std::future<SpawnedCreatureModels> brought_;
    // The props have painted their lights onto the walls.
    bool walls_painted_ = false;
    // The models that the player has been drawn with, by the weapon stance that their animations are for.
    std::map<std::uint8_t, std::unique_ptr<Loading>> player_models_;
    Fitting fitting_;

    // Every light of the level and of its props, followed by the per-frame lights.
    std::vector<level::PointLight> lights_;
    std::size_t lasting_lights_ = 0;
    std::vector<render::Light> object_lights_;
    std::vector<render::ModelRenderer::Instance> held_;
    std::vector<render::ModelRenderer::Instance> drawn_;
    std::size_t visible_props_ = 0;
    // One for each of the level's models, or none in a level without doors.
    std::vector<glm::mat4> model_transforms_;
};

} // namespace odl::scene
