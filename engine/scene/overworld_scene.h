#pragma once

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/camera/follow.h"
#include "engine/data/segment_table.h"
#include "engine/effects/active_effects.h"
#include "engine/formats/terrain.h"
#include "engine/formats/terrain_files.h"
#include "engine/level/fog.h"
#include "engine/level/gear.h"
#include "engine/model/playback.h"
#include "engine/render/device.h"
#include "engine/render/scenery_renderer.h"
#include "engine/render/terrain_renderer.h"
#include "engine/scene/effects.h"
#include "engine/scene/item_models.h"
#include "engine/scene/portrait.h"
#include "engine/scene/segment_logic.h"
#include "engine/scene/shown_props.h"
#include "engine/scene/sky.h"
#include "engine/scene/view.h"
#include "engine/simulation/actor.h"
#include "engine/simulation/simulation.h"
#include "engine/sky/sky_models.h"
#include "engine/terrain/block_loader.h"
#include "engine/terrain/land.h"
#include "engine/terrain/player_light.h"
#include "engine/terrain/rules.h"
#include "engine/terrain/scenery.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <future>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace odl::scene {

// The overworld with everything on it, as it is simulated and drawn: the ground blocks around the camera with their
// water and scenery, the monsters wherever they are, the effects and the sky. Positions are in world units.
class OverworldScene {
public:
    // The overworld's segment number in the game.
    static constexpr std::size_t segment = 0;

    // Without models, or when `with_scenery` is false, there is nothing on the ground. With `flags` its logic uses
    // what has happened in the world so far. All arguments have to outlive the scene, except `state`, which it
    // resumes from. `difficulty` is the monster difficulty of `rules::CombatRules`.
    OverworldScene(const render::Device& device, VkRenderPass render_pass, const assets::Install& install,
                   const assets::Tables& tables, const assets::ModelLibrary* models, bool with_scenery = true,
                   simulation::WorldFlags* flags = nullptr, const data::SegmentState* state = nullptr,
                   int difficulty = 1);
    // Its simulation and its loader hold references to it.
    OverworldScene(const OverworldScene&) = delete;
    OverworldScene& operator=(const OverworldScene&) = delete;

    // Starts the overworld again from `state`, or as the game begins. The blocks and the models stay loaded. Requires a
    // simulation.
    void restart(const data::SegmentState* state);
    // The monster difficulty from the next `restart` on.
    void set_difficulty(int difficulty) { difficulty_ = difficulty; }

    // Requests the unloaded blocks within the view distance, the nearest first, unloads those out of range, and takes
    // at most `max_count` of those that are ready.
    void stream(const glm::dvec3& camera, std::size_t max_count);
    // Like `stream`, but takes every block in view and waits for them.
    void load_whole_view(const glm::dvec3& camera);
    // Adds the player character. `style` is its weapon stance and `dress` is what it is dressed by: see
    // `simulation::Simulation::set_player`. To be called once, and only when there is a simulation.
    void set_player(std::size_t body_type, const formats::Vec3& feet, float heading, std::uint8_t style,
                    const level::PlayerOutfit& dress = {});
    // Dresses the player again. Does nothing when `style` and `dress` are what it has. A player that is drawn already
    // keeps both what it wears and its stance until another thread has loaded the models of `dress`: to be called once
    // per frame.
    void dress_player(std::uint8_t style, const level::PlayerOutfit& dress);
    // What the player is drawn dressed by. Null without a player.
    const level::PlayerOutfit* player_outfit() const { return drawn_player_ ? &drawn_player_->dress : nullptr; }
    // Advances the overworld by `seconds`, with or without a player character in it.
    void advance(float seconds, const glm::dvec3& camera, const std::optional<simulation::Target>& player);
    // To be called inside the render pass, once per frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera,
              const std::optional<LightBearer>& bearer);
    // Whether the creature with this number, or the player, is among what is drawn. One that has just come is not yet
    // while its models are being loaded.
    bool draws(std::uint32_t creature) const;
    // Draws the player alone, or the creature with the number `of`, for an image of it as `take` has it turned, seen
    // and lit. To be called inside a render pass of its own, while no frame of `draw` is in flight. Draws nothing when
    // `draws` says so.
    void draw_portrait(VkCommandBuffer commands, VkExtent2D extent, const TakePortrait& take,
                       std::uint32_t of = level::player_number);

    const terrain::Land& land() const { return land_; }
    const render::TerrainRenderer& ground() const { return renderer_; }
    const render::SceneryRenderer& scenery() const { return scenery_; }
    // Null when there are no acting monsters.
    simulation::Simulation* simulation() { return simulation_ ? &*simulation_ : nullptr; }
    simulation::SceneEvents* events() { return logic_ ? logic_->events() : nullptr; }
    const simulation::SceneEvents* events() const { return logic_ ? logic_->events() : nullptr; }
    const simulation::Simulation* simulation() const { return simulation_ ? &*simulation_ : nullptr; }
    Effects& effects() { return effects_; }
    const Effects& effects() const { return effects_; }
    void use(std::uint32_t object);
    // Of the props of the loaded blocks, where the props are now.
    std::vector<level::PropSound> prop_sounds() const;
    // For the effects: the ground only.
    effects::Obstacle obstacle() const;
    // The camera barriers, the props of the loaded blocks included. Valid until something moves.
    camera::Barriers barriers() const;
    // The fog for the hour and the weather, for a camera at `camera`.
    level::Fog fog(const glm::dvec3& camera) const;
    bool has_water() const { return has_water_; }
    bool has_scenery() const { return has_scenery_; }
    // The distance to which the game draws the ground.
    double game_view_distance() const;

    // Counts of what could not be created or shown in the blocks taken so far.
    struct LeftOut {
        std::size_t props = 0;
        std::size_t monsters = 0;
        // Items that monsters wear and hold.
        std::size_t pieces = 0;
        std::size_t items = 0;
        std::size_t sprites = 0;
    };
    const LeftOut& left_out() const { return left_out_; }

    // `props_shown` covers the props of the scenery, `placed_shown` those placed by hand.
    bool props_shown = true;
    bool placed_shown = true;
    bool cover_shown = true;
    bool monsters_shown = true;
    bool gear_shown = true;
    bool items_shown = true;
    bool water_shown = true;
    bool fog_shown = true;
    bool sky_shown = true;
    bool roads = true;
    // See `render::TerrainRenderer`.
    bool textured = true;
    bool lit = true;
    // From 0 to 24.
    float hour = 12.0F;
    // Steam release only, from 0 to 3.
    std::size_t weather = sky::fair_weather;
    // Whether the camera is under water, which the game decides by the player it follows. The fog and the sky are
    // different then.
    bool under_water = false;
    // The ground is drawn up to this distance. The fog and the draw distance of the scenery are scaled by its ratio
    // to the game's distance.
    double view_distance = 0;

private:
    // An acting monster: it is simulated from the start, wherever the camera is.
    struct Inhabitant {
        // Its index among the actors of the simulation.
        std::size_t actor = 0;
        // The block it is placed on, and its index among that block's monsters while the block is loaded.
        std::uint32_t block = 0;
        std::optional<std::size_t> monster = std::nullopt;
        // The animations of its body type, set when the body type is first loaded.
        const model::AnimationSet* animations = nullptr;
        // The centre of its bounding sphere, in model space.
        glm::vec4 centre{0.0F, 0.0F, 0.0F, 1.0F};
        model::Pose pose{};
        // The pieces it wears that have their own skeleton.
        struct Piece {
            // Among those of the monsters of its block.
            std::size_t index = 0;
            const model::AnimationSet* animations = nullptr;
            model::Pose pose{};
        };
        std::vector<Piece> pieces{};
    };

    // The player character, as it is drawn.
    struct DrawnPlayer {
        level::PlayerOutfit dress;
        terrain::SceneryProp shown;
        glm::vec4 centre{0.0F, 0.0F, 0.0F, 1.0F};
        const model::AnimationSet* animations = nullptr;
        model::Pose pose{};
        // The items that it holds or wears, with its hair.
        std::vector<terrain::WornPiece> pieces{};
        // Those of them that have their own skeleton.
        std::vector<Inhabitant::Piece> posed{};
        // The texture swaps of its body, if there are any.
        std::vector<terrain::DressedMonster> dressed{};
    };

    std::optional<terrain::ScenerySource> scenery_source(const assets::ModelLibrary* models,
                                                         const data::SegmentState* state);
    // Creates the acting monsters, and returns the `Cast` that has the animations they play.
    Cast populate(const assets::ModelLibrary& models, const data::SegmentState* state);
    void drop(std::uint32_t block);
    void take(terrain::LoadedBlock block, bool in_range);
    // Shows the placed props, the monsters and the items of a loaded block as the simulation has them.
    void settle(const terrain::LoadedBlock& block);
    void add_emitters(const terrain::LoadedBlock& block);
    void add_solids(const terrain::LoadedBlock& block);
    std::optional<simulation::SolidProp> solid_of(const terrain::SceneryProp& prop) const;
    // A placed prop as the simulation takes it.
    simulation::ModelledProp modelled(const terrain::SceneryProp& prop) const;
    // Draws the props placed by hand on a block, and makes them obstacles, at where the events have moved them and
    // as the simulation has turned them.
    void show_placed(std::uint32_t block);
    // Does so for the blocks with a prop that walked in the last update, or that the simulation has turned since
    // the last call.
    void show_changed_props();
    // Draws the items placed by hand on a block that still lie there, and those that have been dropped, but for one
    // whose model is still being read.
    void show_items_of(std::uint32_t block);
    void show_dropped_items();
    // Finds the acting monsters among those of a block that has been loaded.
    void settle_monsters(std::uint32_t block, terrain::Monsters monsters);
    // Adds a creature that the simulation has spawned in mid-play. It is drawn once its models are loaded.
    void add_spawned(const level::Spawn& spawn);
    // The models and animations of a creature that the scenery has not.
    SpawnedCreatureModels lacking(const level::Creature& creature);
    void take(SpawnedCreatureModels brought);
    // Draws the spawned creatures whose models have come.
    void show_arrived();
    void show_spawned(const level::Creature& creature, std::size_t actor);
    void show_inhabitants(const glm::dvec3& camera);
    // The same as `lacking` and `take`, for the player in an outfit and a weapon stance.
    SpawnedCreatureModels lacking_for_player(std::uint8_t style, const level::PlayerOutfit& dress) const;
    void take_for_player(std::uint8_t style, SpawnedCreatureModels brought);
    void show_player();
    // Puts one where it is now, with the ground's shade there. `centre` is that of its bounding
    // sphere, in model space.
    void place(terrain::SceneryProp& monster, const level::Creature& creature, const glm::vec4& centre) const;
    // Gives it the shade and the ground under its centre.
    void shade(terrain::SceneryProp& thing) const;
    // Null for a creature that is not drawn.
    const Inhabitant* drawn_inhabitant(std::uint32_t creature) const;
    const simulation::Actor& actor_of(const Inhabitant& inhabitant) const {
        return simulation_->actors()[inhabitant.actor];
    }
    // What the effects query about the overworld, in world units: see `LevelScene::surroundings`.
    effects::Surroundings surroundings() const;
    std::optional<Effects::ModelLighting> lighting_of_an_effect(const formats::Vec3& centre, float radius) const;

    data::SegmentSettings settings_at(const glm::dvec3& camera) const;
    data::FogColour::Rgb fog_colour(const glm::dvec3& camera) const;

    const assets::Install& install_;
    const assets::Tables& tables_;
    const assets::ModelLibrary* models_;
    const bool steam_version_;
    int difficulty_;
    const terrain::Rules rules_;
    const terrain::PlayerLight player_light_;
    const data::SegmentSettings settings_;
    formats::TerrainFiles files_;
    const terrain::Land land_{[this](std::size_t block) {
        return terrain::Land::Block{files_.grid(block), files_.quadtree(block)};
    }};
    render::TerrainRenderer renderer_;
    render::SceneryRenderer scenery_;
    Sky sky_;
    bool has_water_ = false;
    const bool has_scenery_;
    simulation::WorldFlags* const flags_;
    double seconds_ = 0.0;
    LeftOut left_out_;

    std::vector<Inhabitant> inhabitants_;
    // Has the animations that the creatures added so far play. The block loader has a copy of its own.
    std::optional<Cast> cast_;
    // Of the body types of creatures spawned in mid-play: see `terrain::MonsterTables::bounds_vertices`.
    std::map<std::size_t, std::vector<formats::Vec3>> bounds_of_bodies_;
    std::optional<SegmentLogic> logic_;
    // Monsters collide only with the props of the loaded blocks.
    std::optional<simulation::Simulation> simulation_;
    // Of dropped items, and of what the player holds. The scenery's own number of each starts at `first_item_model`.
    ItemModels item_models_;
    std::optional<DrawnPlayer> drawn_player_;
    // By weapon stance.
    std::map<std::uint8_t, model::AnimationSet> player_animations_;
    // Of what it wears with a skeleton of its own, by weapon stance and item model.
    std::map<std::pair<std::uint8_t, std::size_t>, model::AnimationSet> player_worn_animations_;
    Fitting fitting_;
    // The monsters of the loaded blocks that inhabitants are placed on.
    std::map<std::uint32_t, terrain::Monsters> inhabited_;
    std::map<std::size_t, model::AnimationSet> body_animations_;
    // By the numbers of an item model and of the body type that wears it.
    std::map<std::pair<std::size_t, std::size_t>, model::AnimationSet> worn_animations_;
    terrain::BlockLoader loader_;
    // The spawned creatures that are not drawn yet, oldest first, and what another thread loads for the oldest.
    struct Arriving {
        level::Creature creature;
        std::size_t actor;
    };
    std::deque<Arriving> arriving_;
    std::future<SpawnedCreatureModels> brought_;
    Effects effects_;
    struct BlockEmitter {
        effects::Emitters::Id id;
        level::CarriedEmitter made;
    };
    std::map<std::uint32_t, std::vector<BlockEmitter>> block_emitters_;
    // The loaded blocks as their files have them, without what the renderers keep: the meshes, the textures, the
    // models and the ground cover.
    std::map<std::uint32_t, terrain::LoadedBlock> blocks_;
    // The animations of the models of props, by the numbers of the models.
    std::map<std::size_t, model::AnimationSet> prop_animations_;
    // The placed props that the simulation turns and breaks: maps the object number of each to its index in
    // `Simulation::props()`. They stay there when their blocks are unloaded.
    std::map<std::uint32_t, std::size_t> turning_;
    ShownProps shown_props_;
    // What `GroundItems::changes` was when the items were last shown.
    std::uint32_t item_changes_ = 0;
    bool missiles_shown_ = false;
    EmittersOfItems emitters_of_items_;
    EmittersOfCreatures emitters_of_creatures_;
    EffectsOfStatuses effects_of_statuses_;
};

} // namespace odl::scene
