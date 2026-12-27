#include "level_view.h"

#include "aim.h"
#include "fly.h"
#include "launched_effects.h"
#include "report.h"
#include "sky_view.h"
#include "timing.h"
#include "window.h"

#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/scene_logic.h"
#include "engine/assets/tables.h"
#include "engine/data/segment_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/io.h"
#include "engine/formats/image.h"
#include "engine/level/fog.h"
#include "engine/level/lighting.h"
#include "engine/level/moving_light.h"
#include "engine/level/props.h"
#include "engine/level/scene_events.h"
#include "engine/level/simulation.h"
#include "engine/level/water.h"
#include "engine/level/world_flags.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"
#include "engine/model/world_transform.h"
#include "engine/render/level_renderer.h"
#include "engine/render/model_renderer.h"
#include "engine/render/targets.h"
#include "engine/sky/sky.h"
#include "engine/sky/sky_models.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <utility>

using namespace odl;

namespace {

// Waypoints float 64 level units over the floor, about a third of a door's height.
constexpr float camera_height_over_waypoint = 80.0F;
// The camera carries the light of a member of the party whose feet are this far under it, which
// puts the light at the height of a waypoint when the camera is at one.
constexpr float camera_height_over_feet = 64.0F + camera_height_over_waypoint;
// The game picks a new intensity for the party's light with every frame it draws.
constexpr double flickers_per_second = 60.0;
// How far ahead of the camera a prop can be operated, in level units.
constexpr float reach = 640.0F;
// The game runs the emitter of a prop it has just made for this long (1.5C `0050bd00`).
constexpr float prop_emitter_warm_up_seconds = 3.0F;

// What is read of the game.
struct Game {
    explicit Game(const LevelOptions& options)
        : install(options.game_dir, report),
          tables(options.props ? std::optional(assets::Tables::read(install, options.import_dir)) : std::nullopt) {
        if (tables) {
            models.emplace(install, *tables);
        }
    }

    assets::Install install;
    // None of the tables and the models when the props are not wanted.
    std::optional<assets::Tables> tables;
    std::optional<assets::ModelLibrary> models;
    assets::LevelLibrary levels{install, tables ? &*tables : nullptr};
};

// The level on show and the camera in it.
class Stage {
public:
    Stage(render::LevelRenderer& renderer, render::ModelRenderer& prop_renderer, SkyView& sky,
          render::BillboardRenderer& billboards, render::ModelRenderer& effect_models, const Game& game,
          const LevelOptions& options)
        : monsters_shown(options.monsters), gear_shown(options.gear), items_shown(options.items),
          water_shown(options.water),
          party_light_shown(options.party_light), fog_shown(options.fog), sky_shown(options.sky),
          noticed(options.noticed),
          renderer_(renderer), prop_renderer_(prop_renderer), sky_(sky), install_(game.install), library_(game.levels),
          tables_(game.tables ? &*game.tables : nullptr), models_(game.models ? &*game.models : nullptr),
          options_(options), steam_release_(install_.is_steam_release()), lens_(steam_release_, options.field_of_view),
          party_light_(steam_release_ ? level::steam_party_light : level::collectors_party_light) {
        if (steam_release_) {
            weather = std::min(options.weather, sky::weather_count - 1);
        }
        if (models_ != nullptr) {
            effects_.emplace(install_, tables_->effects, billboards, effect_models, models_);
            sky_.load_models(*tables_, *models_);
        }
    }

    Fly camera;
    bool props_shown = true;
    bool monsters_shown = true;
    bool gear_shown = true;
    bool items_shown = true;
    bool water_shown = true;
    bool party_light_shown = true;
    bool fog_shown = true;
    bool sky_shown = true;
    // Whether the creatures take the camera for a member of the party.
    bool noticed = true;
    std::size_t weather = sky::fair_weather;

    void show(std::size_t index, bool where_the_options_say) {
        // The monsters look for ways in the level that they are in, on other threads.
        simulation_.reset();
        level_ = library_.load(index);
        index_ = index;
        load_events();
        simulation_.emplace(level_.bsp, level_.navigation,
                            level::MovingDoors(level_.bsp, level_.doors, options_.doors), level_number(), flags_,
                            events_ ? &*events_ : nullptr);
        if (effects_) {
            effects_->clear();
        }
        place_models();
        load_props();
        if (effects_) {
            effects_->advance(prop_emitter_warm_up_seconds, solids_in_the_way(), in_world_units(camera.position));
        }
        if (options_.props_on) {
            operate_every_prop();
        }
        renderer_.load(level_.mesh, level_.textures, level_.water ? &*level_.water : nullptr);
        level_.textures.clear();
        has_water_ = level_.water.has_value();
        level_.water.reset();
        fog_ = fog_of_the_level();
        under_the_sky_ =
            level_.place && sky::over_level(tables_->segments, level_.place->segment, level_.place->number);
        if (where_the_options_say && options_.waypoint && *options_.waypoint >= waypoints().size()) {
            throw std::runtime_error(level_.name + " has " + std::to_string(waypoints().size()) + " waypoints");
        }
        move_camera_to(where_the_options_say && options_.waypoint ? *options_.waypoint : first_linked_waypoint());
        if (where_the_options_say) {
            camera.position = options_.position.value_or(camera.position);
            camera.yaw = options_.yaw.value_or(camera.yaw);
            camera.pitch = options_.pitch.value_or(camera.pitch);
        }
        start_ = camera;
        if (where_the_options_say && options_.launch) {
            launch(*options_.launch);
        }
        if (where_the_options_say) {
            emit();
        }
    }

    // Goes on past the levels that cannot be shown.
    void show_next(bool forwards) {
        const auto& names = library_.names();
        auto wanted = index_;
        for (std::size_t tried = 0; tried < names.size(); ++tried) {
            wanted = (wanted + (forwards ? 1 : names.size() - 1)) % names.size();
            try {
                show(wanted, false);
                return;
            } catch (const std::exception& error) {
                report(names[wanted] + " cannot be shown: " + error.what());
            }
        }
        throw std::runtime_error("no level can be shown");
    }

    void launch(effects::EffectKind kind) {
        if (effects_) {
            const auto ahead = camera.ahead();
            effects_->launch(kind, in_world_units(camera.position), {ahead.x, ahead.y, ahead.z}, solids_in_the_way());
        }
    }

    void emit() {
        if (effects_ && options_.emit) {
            const auto ahead = camera.ahead();
            effects_->emit(*options_.emit, in_world_units(camera.position), {ahead.x, ahead.y, ahead.z},
                           solids_in_the_way());
        }
    }

    void back_to_start() { camera = start_; }

    // The clear colour: the game clears to the colour of the fog.
    render::Colour clear_colour() const {
        return fog_shown && fog_ ? render::Colour{fog_->colour[0], fog_->colour[1], fog_->colour[2], 1.0F} : background;
    }

    void draw(VkCommandBuffer commands, VkExtent2D extent) {
        const auto to_clip = camera.to_clip(lens_, aspect(extent));
        const formats::Vec3 feet{camera.position.x, camera.position.y - camera_height_over_feet, camera.position.z};
        if (sky_shown && under_the_sky_) {
            sky_.draw(commands, extent, camera.view_projection(lens_, aspect(extent)),
                      {level_.place->segment,
                       level_.x + double{camera.position.x} * level::world_units_per_level_unit,
                       level_.z + double{camera.position.z} * level::world_units_per_level_unit, hour(), daylight(),
                       weather, fog_colour()});
        }
        const auto lit_effects =
            effects_ ? std::span(effects_->lights()) : std::span<const LaunchedEffects::Lit>{};
        renderer_.fog = fog_shown ? fog_ : std::nullopt;
        renderer_.lights.clear();
        if (party_light_shown) {
            renderer_.lights.push_back(party_light_.on_walls(level_.bsp, feet, camera.yaw, flicker_, placements()));
        }
        for (const auto& lit : lit_effects) {
            renderer_.lights.push_back(lit.light.on_walls(lit.position));
        }
        renderer_.draw(commands, extent, to_clip, model_transforms_);
        if ((props_shown && first_monster_ != 0) || (monsters_shown && first_item_ != first_monster_) ||
            (items_shown && props_.size() != first_item_)) {
            render::View view;
            view.world = glm::scale(glm::mat4(1.0F), glm::vec3(1.0F / level::world_units_per_level_unit)) *
                         render::ModelRenderer::axis_conversion();
            view.projection = to_clip;
            view.camera_position = camera.position;
            view.leaves = model::leaf_sway_at(seconds_);
            view.light_direction = {0.4F, 1.0F, 0.3F};
            if (renderer_.fog) {
                view.fog = render::Fog{glm::make_vec3(fog_->colour.data()), fog_->start, fog_->end};
            }
            auto visible = prop_renderer_.visible(view, props_);
            visible_props_ = static_cast<std::size_t>(
                std::count(visible.begin(), visible.begin() + static_cast<std::ptrdiff_t>(first_monster_), true));
            const bool dressed = monsters_shown && gear_shown;
            if (dressed) {
                // What a creature holds can be visible when its body is culled, and is lit as the body.
                held_.clear();
                for (const auto& piece : pieces_) {
                    held_.push_back(worn_by(props_[piece.monster], piece));
                }
                const auto held_visible = prop_renderer_.visible(view, held_);
                for (std::size_t i = 0; i < pieces_.size(); ++i) {
                    if (held_visible[i]) {
                        visible[pieces_[i].monster] = true;
                    }
                }
            }
            for (const auto& monster : acting_monsters_) {
                if (!actor_of(monster).is_seen()) {
                    visible[monster.prop] = false;
                }
            }
            if (renderer_.lit) {
                gather_the_lights_of_the_frame();
                light_props(visible);
            }
            const auto& all = renderer_.lit ? props_ : props_in_the_viewers_light_;
            shown_.clear();
            for (std::size_t i = 0; i < all.size(); ++i) {
                const bool wanted = i < first_monster_ ? props_shown : i < first_item_ ? monsters_shown : items_shown;
                if (!wanted || !visible[i]) {
                    continue;
                }
                shown_.push_back(all[i]);
                if (const auto bare = bare_bodies_.find(i); !gear_shown && bare != bare_bodies_.end()) {
                    shown_.back().model = bare->second;
                }
            }
            for (const auto& piece : pieces_) {
                if (dressed && visible[piece.monster]) {
                    shown_.push_back(worn_by(all[piece.monster], piece));
                }
            }
            prop_renderer_.draw(commands, extent, view, shown_);
        }
        if (water_shown) {
            renderer_.draw_water(commands, extent, to_clip, camera.position, level::WaterMotion::at(seconds_));
        }
        if (effects_) {
            effects_->draw(commands, extent,
                           {camera.view_projection(lens_, aspect(extent)), glm::dvec3(camera.position),
                            1.0F / level::world_units_per_level_unit},
                           renderer_.fog,
                           [&](const formats::Vec3& centre, float radius) {
                               return lighting_of_an_effect(centre, radius);
                           },
                           [&](const formats::Vec3& emitter) { return lighting_of_particles(emitter); });
        }
    }

    void advance(float seconds) {
        const auto flickers_before = static_cast<std::uint64_t>(seconds_ * flickers_per_second);
        seconds_ += std::max(seconds, 0.0F);
        if (static_cast<std::uint64_t>(seconds_ * flickers_per_second) != flickers_before) {
            flicker_ = static_cast<unsigned>(flickering_() % level::PartyLight::flickers);
        }
        if (effects_) {
            effects_->advance(seconds, solids_in_the_way(), in_world_units(camera.position));
        }
        prop_renderer_.advance(seconds);
        const auto play = [&](const std::vector<std::size_t>& models) {
            for (const auto model : models) {
                const auto& drawable = prop_renderer_.drawable(model);
                prop_renderer_.set_pose(drawable.pose(&*drawable.animation, static_cast<float>(seconds_)), model);
            }
        };
        if (props_shown) {
            play(moving_props_);
        }
        if (monsters_shown) {
            play(moving_);
        }
        simulation_->update(seconds, seconds_, member());
        for (const auto& monster : acting_monsters_) {
            place(monster);
        }
        show_active_props();
        give_own_poses();
        sky_.advance(seconds);
        if (simulation_->doors_moved()) {
            place_models();
            find_lights_of_props();
        }
        fade_lights(seconds);
    }

    void step_weather(bool forwards) {
        if (!steam_release_) {
            return;
        }
        weather = (weather + (forwards ? 1 : sky::weather_count - 1)) % sky::weather_count;
        fog_ = fog_of_the_level();
    }

    void open_or_shut_doors() {
        simulation_->open_doors(!simulation_->doors().are_open());
    }

    // Uses the nearest prop that can be used and that the camera looks at from within reach, or
    // speaks to a character that is nearer. A prop of which nothing comes in the game turns on
    // and off all the same.
    void use_what_is_ahead() {
        const auto ahead = in_world_units(camera.ahead()) * (1.0F / level::world_units_per_level_unit);
        const auto eye = in_world_units(camera.position);
        float nearest = reach * level::world_units_per_level_unit;
        std::optional<std::uint32_t> found;
        for (const auto& [object, sphere] : prop_spheres_) {
            const auto* prop = active_prop(object);
            const bool turns = prop != nullptr && prop->can_turn();
            const auto& shown = turns ? prop->shown().sphere : sphere;
            if (!shown || !(turns || simulation_->can_use(object))) {
                continue;
            }
            const auto centre = in_world_units({shown->centre.x, shown->centre.y, shown->centre.z});
            const auto along = meets(eye, ahead, centre, shown->radius * level::world_units_per_level_unit);
            if (along && *along < nearest) {
                found = object;
                nearest = *along;
            }
        }
        if (const auto aimed = monsters_shown ? aimed_at(simulation_->actors(), eye, ahead, nearest) : std::nullopt) {
            aimed->actor->life.speak();
        } else if (found && !simulation_->use(*found, seconds_)) {
            auto* prop = active_prop(*found);
            prop->turn(!prop->on(), seconds_);
        }
        show_active_props();
        give_own_poses();
    }

    // Turns every prop that can be on, or all of them off when none is left to turn on. Unlike
    // when one is used, nothing comes of it.
    void operate_every_prop() {
        const auto props = simulation_->props();
        const bool on = std::ranges::any_of(
            props, [](const level::ActiveProp& prop) { return prop.can_turn() && !prop.on(); });
        for (auto& prop : props) {
            if (prop.can_turn() && prop.on() != on) {
                prop.turn(on, seconds_);
            }
        }
        show_active_props();
        give_own_poses();
    }

    void move_lightmaps() {
        renderer_.lightmap_offset = renderer_.lightmap_offset == 0.0F ? level::lightmap_correction : 0.0F;
    }

    // Places the camera at a waypoint, looking along its first link; at the centre of a level without any.
    void move_camera_to(std::size_t waypoint) {
        camera = {};
        if (waypoints().empty()) {
            if (!level_.bsp.models.empty()) {
                const auto& walls = level_.bsp.models.front();
                camera.position = (glm::vec3(walls.mins.x, walls.mins.y, walls.mins.z) +
                                   glm::vec3(walls.maxs.x, walls.maxs.y, walls.maxs.z)) * 0.5F;
            }
            waypoint_ = 0;
            return;
        }
        waypoint_ = waypoint % waypoints().size();
        const auto& here = waypoints()[waypoint_];
        camera.position = glm::vec3(here.position.x, here.position.y, here.position.z) +
                          glm::vec3(0.0F, camera_height_over_waypoint, 0.0F);
        if (const auto next = first_link_of(here)) {
            const auto& there = waypoints()[*next].position;
            camera.face({there.x, camera.position.y, there.z});
        }
    }

    void step_waypoint(bool forwards) {
        const auto count = waypoints().size();
        if (count != 0) {
            move_camera_to((waypoint_ + (forwards ? 1 : count - 1)) % count);
        }
    }

    std::string title() const {
        const auto whole = [](float number) { return std::to_string(std::lround(number)); };
        std::string shown;
        if (!level_.has_lightmaps) {
            shown += ", no lightmaps";
        }
        if (!renderer_.lit) {
            shown += ", unlit";
        } else if (!renderer_.textured) {
            shown += ", light alone";
        }
        if (renderer_.lit && renderer_.lightmap_offset != 0.0F) {
            shown += ", light where its samples were taken";
        }
        if (models_ != nullptr) {
            const auto count = std::to_string(first_monster_);
            shown += ", " + (props_shown ? std::to_string(visible_props_) + " of " + count + " props visible"
                                         : count + " props hidden");
            const auto said = [&](std::size_t number, const char* one, const char* many, bool is_shown) {
                if (number != 0) {
                    shown += ", " + std::to_string(number) + " " + (number == 1 ? one : many) +
                             (is_shown ? "" : " hidden");
                }
            };
            const auto props = simulation_->props();
            if (const auto on = std::ranges::count_if(props, &level::ActiveProp::on); on != 0) {
                shown += ", " + std::to_string(on) + " of " +
                         std::to_string(std::ranges::count_if(props, &level::ActiveProp::can_turn)) + " turned on";
            }
            said(first_item_ - first_monster_, "monster", "monsters", monsters_shown);
            if (monsters_shown && !gear_shown && !(pieces_.empty() && bare_bodies_.empty())) {
                shown += " without their gear";
            }
            said(props_.size() - first_item_, "item", "items", items_shown);
        }
        if (!level_.doors.empty()) {
            const auto& doors = simulation_->doors();
            shown += ", " + std::to_string(level_.doors.size()) + (level_.doors.size() == 1 ? " door" : " doors") +
                     (doors.moving() ? (doors.are_open() ? " opening" : " shutting") : doors.are_open() ? " open" : "");
        }
        if (has_water_) {
            shown += water_shown ? ", water" : ", water hidden";
        }
        if (!party_light_shown) {
            shown += ", no party light";
        }
        if (monsters_shown && !acting_monsters_.empty()) {
            const auto after_you = std::ranges::count_if(
                simulation_->actors(), [](const level::Actor& actor) { return actor.life.behaviour().has_target; });
            shown += !noticed ? ", unnoticed"
                     : after_you != 0
                         ? ", " + std::to_string(after_you) + (after_you == 1 ? " has" : " have") + " noticed you"
                         : "";
        }
        if (const auto alive = effects_ ? effects_->alive() : 0; alive != 0) {
            shown += ", " + std::to_string(alive) + (alive == 1 ? " effect" : " effects") + " alight";
        }
        if (const auto particles = effects_ ? effects_->particles() : 0; particles != 0) {
            shown += ", " + std::to_string(particles) + (particles == 1 ? " particle" : " particles");
        }
        if (fog_ && !fog_shown) {
            shown += ", no fog";
        }
        if (under_the_sky_) {
            shown += sky_shown ? ", under the sky" : ", sky hidden";
            if (steam_release_) {
                shown += ", weather " + std::to_string(weather);
            }
        }
        return level_.name + ", " + std::to_string(level_.mesh.drawn_faces) + " faces" + shown + ", at " +
               whole(camera.position.x) + "," + whole(camera.position.y) + "," + whole(camera.position.z) +
               " - dlview";
    }

private:
    const std::vector<formats::LevelNavigation::Node>& waypoints() const { return level_.navigation.nodes; }

    static std::optional<std::size_t> first_link_of(const formats::LevelNavigation::Node& waypoint) {
        const auto link = std::ranges::find_if(
            waypoint.links, [](std::int16_t to) { return to != formats::LevelNavigation::none; });
        return link != waypoint.links.end() ? std::optional(static_cast<std::size_t>(*link)) : std::nullopt;
    }

    // Some levels begin with waypoints that nothing leads to, outside their walls.
    std::size_t first_linked_waypoint() const {
        for (std::size_t i = 0; i < waypoints().size(); ++i) {
            if (first_link_of(waypoints()[i])) {
                return i;
            }
        }
        return 0;
    }

    struct Loaded {
        // The whole drawable, until the renderer takes it.
        model::Drawable whole;
        std::optional<std::size_t> number;
        // The meshes without their textures, in the model's initial pose: what the bounds are computed from.
        model::Drawable shape;
        model::Pose pose;
        // Those of a prop's model or of a creature that acts, until the model has its number.
        model::AnimationSet animations;
    };
    using LoadedModels = std::unordered_map<std::size_t, std::optional<Loaded>>;

    // `load` reads the model of a number, or gives nothing where the game has no file for it. A
    // model loaded once is shared by every instance of it.
    template <typename Load>
    static Loaded* loaded(LoadedModels& models, std::size_t number, const char* what, Load&& load) {
        auto found = models.find(number);
        if (found == models.end()) {
            std::optional<Loaded> model;
            try {
                if (auto drawable = load(number)) {
                    model.emplace();
                    model->whole = std::move(*drawable);
                    model->shape.meshes = model->whole.meshes;
                    model->shape.models = model->whole.models;
                    model->shape.animation = model->whole.animation;
                    model->pose = model->shape.initial_pose();
                }
            } catch (const std::exception& error) {
                report(std::string(what) + ' ' + std::to_string(number) + ": " + error.what());
                model.reset();
            }
            found = models.emplace(number, std::move(model)).first;
        }
        return found->second ? &*found->second : nullptr;
    }

    // The renderer's index of a model. A model whose animation moves it joins `playing`, where
    // there is one: the game keeps the animation of an object playing.
    std::size_t number_of(Loaded& model, std::vector<std::size_t>* playing) {
        if (!model.number) {
            model.number = prop_renderer_.add(std::move(model.whole));
            if (playing != nullptr && model.shape.animation && !model.shape.animation->still()) {
                playing->push_back(*model.number);
            }
            if (!model.animations.animations.empty()) {
                animations_.emplace(*model.number, std::move(model.animations));
            }
        }
        return *model.number;
    }

    // Adds one more instance to the level.
    void stand(Loaded& model, const model::Matrix& transform, const data::LightFactors& factors,
               std::vector<std::size_t>* playing) {
        props_in_the_viewers_light_.push_back({number_of(model, playing), glm::make_mat4(transform.data())});
        lit_props_.push_back({level::bounding_sphere_of(model.shape, model.pose, transform), factors});
    }

    const model::AnimationSet& animations_of(std::size_t model) const {
        static const model::AnimationSet none;
        const auto found = animations_.find(model);
        return found != animations_.end() ? found->second : none;
    }

    // The props the game draws, each with the model of its kind, lit by the lights of the level
    // and of what the props carry, and on the level's walls the light that props paint there;
    // then the monsters the game draws, each in its body's standing animation, and the items.
    void load_props() {
        props_.clear();
        props_in_the_viewers_light_.clear();
        lit_props_.clear();
        lights_.clear();
        lasting_lights_ = 0;
        prop_lights_.clear();
        moving_.clear();
        moving_props_.clear();
        animations_.clear();
        active_props_.clear();
        prop_spheres_.clear();
        acting_monsters_.clear();
        own_poses_.clear();
        pieces_.clear();
        bare_bodies_.clear();
        prop_renderer_.clear();
        first_monster_ = 0;
        first_item_ = 0;
        if (models_ == nullptr || !tables_->prop_kinds) {
            return;
        }
        LoadedModels models;
        const auto model_of = [&](std::size_t number) {
            const bool known = models.contains(number);
            auto* model = loaded(models, number, "model",
                                 [&](std::size_t wanted) { return models_->load_model(wanted); });
            if (!known && model != nullptr && !model->shape.models.empty()) {
                try {
                    model->animations = models_->prop_animations(number, model->shape.models.front());
                } catch (const std::exception& error) {
                    report("the animations of model " + std::to_string(number) + ": " + error.what());
                }
            }
            return model;
        };

        lights_ = level_.lights;
        for (const auto& prop : level_.props.props) {
            const auto* model = model_of(prop.model);
            const auto kind = formats::PropRecord::parse(tables_->prop_kinds->record(prop.kind));
            const auto bone_position = [&](std::string_view bone) {
                return model != nullptr ? level::bone_world_position(model->shape, model->pose, prop.transform, bone)
                                        : std::nullopt;
            };
            const auto carried = level::carried_lights(tables_->prop_lights, prop, kind, bone_position);
            lights_.insert(lights_.end(), carried.begin(), carried.end());
            for (const auto& light : level::wall_lights(tables_->prop_lights, prop, kind, bone_position)) {
                level::paint(level_.mesh, level_.bsp, light);
            }
            if (const auto emitter = level::carried_emitter(tables_->prop_lights, prop, kind, bone_position)) {
                effects_->add_emitter(*emitter);
            }
        }

        const auto report_missing = [&](std::size_t number, const std::string& what) {
            if (number != 0) {
                report(level_.name + ": " + std::to_string(number) + ' ' + what);
            }
        };
        std::size_t left_out = level_.props.refused + level_.props.without_model;
        std::vector<level::ModelledProp> made;
        std::vector<ActiveModels> made_models;
        for (const auto& prop : level_.props.props) {
            auto* model = model_of(prop.model);
            const auto sphere_of = [&](const Loaded& one) {
                return level::bounding_sphere_of(one.shape, one.pose, prop.transform);
            };
            if (prop.hidden) {
                prop_spheres_.emplace_back(prop.object, model != nullptr ? sphere_of(*model) : std::nullopt);
                continue;
            }
            if (model == nullptr) {
                ++left_out;
                continue;
            }
            stand(*model, prop.transform,
                  tables_->prop_lights.factors_of(prop.kind, tables_->models.model(prop.model)), &moving_props_);
            const auto shown_by = [&](std::size_t number, const std::optional<level::BoundingSphere>& sphere) {
                return level::PropModel{&prop_renderer_.drawable(number), &animations_of(number), sphere};
            };
            const auto& sphere = lit_props_.back().sphere;
            prop_spheres_.emplace_back(prop.object, sphere);
            made.push_back({prop, formats::PropRecord::parse(tables_->prop_kinds->record(prop.kind)),
                            shown_by(*model->number, sphere)});
            made_models.push_back({props_in_the_viewers_light_.size() - 1, *model->number});
            if (auto* second = prop.second_model ? model_of(*prop.second_model) : nullptr) {
                made_models.back().second_model = number_of(*second, &moving_props_);
                made.back().second_model = shown_by(made_models.back().second_model, sphere_of(*second));
            }
        }
        for (const auto index : simulation_->add_props(made)) {
            active_props_.push_back(made_models[index]);
        }
        first_monster_ = props_in_the_viewers_light_.size();
        report_missing(left_out, "props left out, they cannot be made or their models shown");

        const auto& usual = tables_->prop_lights.usual;
        LoadedModels bodies;
        // By the body and its texture swaps.
        std::map<std::pair<std::size_t, std::vector<data::TextureSwap>>, LoadedModels> dressed_bodies;
        LoadedModels item_models;
        // By the item's model and the body that wears it.
        std::map<std::pair<std::size_t, std::size_t>, LoadedModels> worn_models;
        const auto item_model = [&](std::size_t number) {
            return loaded(item_models, number, "item model",
                          [&](std::size_t model) { return models_->load_item_model(model); });
        };
        std::map<std::size_t, std::set<std::uint8_t>> played;
        std::vector<std::optional<std::size_t>> actors;
        for (const auto& creature : level_.creatures.creatures) {
            const auto kind = formats::MonsterRecord::parse(tables_->monsters->record(creature.kind));
            actors.push_back(simulation_->add_creature(
                creature, kind, assets::character_script(install_, *tables_, creature, kind), tables_->actions));
            if (actors.back()) {
                const auto& numbers = simulation_->actors()[*actors.back()].animations();
                played[creature.body].insert(numbers.begin(), numbers.end());
            }
        }
        const auto animate = [&](Loaded* model, std::size_t body) {
            if (const auto numbers = played.find(body);
                model != nullptr && !model->number && !model->shape.models.empty() && numbers != played.end()) {
                model->animations = models_->body_animations(body, tables_->bodies.body(body).style,
                                                             model->shape.models.front(), numbers->second);
            }
        };
        left_out = level_.creatures.refused;
        std::size_t pieces_skipped = 0;
        for (std::size_t i = 0; i < level_.creatures.creatures.size(); ++i) {
            const auto& creature = level_.creatures.creatures[i];
            if (creature.unseen) {
                continue;
            }
            auto* body = creature.swaps.empty()
                             ? loaded(bodies, creature.body, "body",
                                      [&](std::size_t number) { return models_->load_body(number); })
                             : loaded(dressed_bodies[{creature.body, creature.swaps}], creature.body, "body",
                                      [&](std::size_t number) {
                                          return models_->load_dressed_body(number, creature.swaps);
                                      });
            if (body == nullptr) {
                ++left_out;
                continue;
            }
            animate(body, creature.body);
            stand(*body, creature.transform, usual, &moving_);
            const std::size_t monster = props_in_the_viewers_light_.size() - 1;
            if (actors[i]) {
                acting_monsters_.push_back(acting(*actors[i], monster));
            }
            if (!creature.swaps.empty()) {
                if (auto* bare = loaded(bodies, creature.body, "body",
                                        [&](std::size_t number) { return models_->load_body(number); })) {
                    animate(bare, creature.body);
                    bare_bodies_.emplace(monster, number_of(*bare, &moving_));
                }
            }
            const float body_scale = tables_->bodies.body(creature.body).model.scale;
            for (const auto& attachment : creature.gear) {
                if (!attachment.socket) {
                    auto* worn = loaded(worn_models[{attachment.model, creature.body}], attachment.model, "item model",
                                        [&](std::size_t model) { return models_->load_worn(model, creature.body); });
                    if (worn != nullptr) {
                        animate(worn, creature.body);
                        pieces_.push_back({monster, number_of(*worn, &moving_), std::nullopt, 1.0F});
                        if (actors[i]) {
                            acting_monsters_.back().pieces.push_back(pieces_.size() - 1);
                        }
                    } else {
                        ++pieces_skipped;
                    }
                    continue;
                }
                const auto bone = body->shape.bone_of(tables_->attachments.sockets[*attachment.socket]);
                auto* model = bone ? item_model(attachment.model) : nullptr;
                if (model == nullptr) {
                    ++pieces_skipped;
                    continue;
                }
                const float scale = tables_->item_models.find(attachment.model)->scale;
                pieces_.push_back(
                    {monster, number_of(*model, nullptr), bone, model::size_against_body(scale, body_scale)});
            }
        }
        first_item_ = props_in_the_viewers_light_.size();
        report_missing(left_out, "monsters left out, they cannot be made or their bodies shown");
        report_missing(pieces_skipped, "pieces of what the monsters wear left out: a body without the bone, or a "
                                       "model that cannot be shown");

        left_out = level_.items.refused + level_.items.without_model;
        for (const auto& item : level_.items.items) {
            auto* model = item_model(item.model);
            if (model == nullptr) {
                ++left_out;
                continue;
            }
            stand(*model, item.transform, usual, nullptr);
        }
        report_missing(left_out, "items left out, they cannot be made or their models shown");
        props_ = props_in_the_viewers_light_;
        lasting_lights_ = lights_.size();
        find_lights_of_props();
        fade_lights(0.0F);
    }

    float hour() const { return std::clamp(options_.hour, 0.0F, 24.0F); }

    // The three that follow are for a level of a segment.
    float daylight() const {
        const auto whole_hour = static_cast<std::size_t>(hour()) % data::SegmentTable::hours_per_day;
        return tables_->segments.daylight_at(whole_hour, hour() - std::floor(hour()));
    }

    data::FogColour::Rgb fog_colour() const {
        return sky::fog_colour(tables_->segments.fog_colours, level_.settings->fog_colour, daylight(), weather);
    }

    // By the hour and the release: the colour of a level under the sky follows the daylight.
    std::optional<level::Fog> fog_of_the_level() const {
        if (!level_.settings) {
            return std::nullopt;
        }
        return level::fog_of(*level_.settings, as_colour(fog_colour()),
                             steam_release_ ? level::WallFogEnd::AsSet : level::WallFogEnd::ByViewDistance);
    }

    // The lights that join those of the level for a frame: the party's and those of the effects.
    void gather_the_lights_of_the_frame() {
        lights_.resize(lasting_lights_);
        if (party_light_shown) {
            const formats::Vec3 at{camera.position.x, camera.position.y, camera.position.z};
            lights_.push_back(party_light_.on_objects(
                level_.bsp, {at.x, at.y - camera_height_over_feet, at.z}, at, placements()));
        }
        if (effects_) {
            for (const auto& lit : effects_->lights()) {
                lights_.push_back(lit.light.on_level_objects(lit.position));
            }
        }
    }

    std::optional<LaunchedEffects::ModelLighting> lighting_of_an_effect(const formats::Vec3& centre, float radius) {
        if (!renderer_.lit) {
            return std::nullopt;
        }
        gather_the_lights_of_the_frame();
        return LaunchedEffects::ModelLighting::of(
            level::lighting_of(lights_, level_.bsp, centre, radius, tables_->prop_lights.usual, placements()),
            lights_);
    }

    effects::ParticleLighting lighting_of_particles(const formats::Vec3& emitter) {
        effects::ParticleLighting lighting;
        if (!renderer_.lit) {
            lighting.least = {255.0F, 255.0F, 255.0F};
            return lighting;
        }
        gather_the_lights_of_the_frame();
        constexpr float world_unit = 1.0F / level::world_units_per_level_unit;
        // shortcut: a door cuts a light off or lets it through at once, fade it as for the props
        // when a lit emitter stands near one.
        for (const auto& light :
             level::lights_in_reach(lights_, level_.bsp, emitter * world_unit, world_unit, placements())) {
            if (light.share > 0.0F) {
                lighting.lights.push_back(lights_[light.source]);
            }
        }
        return lighting;
    }

    // What a door occludes changes as the door moves.
    void find_lights_of_props() {
        for (auto& prop : lit_props_) {
            find_lights_of(prop);
        }
    }

    void fade_lights(float seconds) {
        for (auto& prop : lit_props_) {
            if (prop.lit_by != prop.in_reach) {
                auto lit_by = prop.in_reach;
                level::fade(lit_by, prop.lit_by, seconds);
                prop.lit_by = std::move(lit_by);
            }
        }
    }

    // A monster that does more than stand.
    struct Monster {
        // Its index among the actors of the simulation, and in `props_`.
        std::size_t actor = 0;
        std::size_t prop = 0;
        // The centre of its bounding sphere, in model space.
        glm::vec4 centre{0.0F, 0.0F, 0.0F, 1.0F};
        // Those of `pieces_` that it wears on skeletons of their own.
        std::vector<std::size_t> pieces{};
    };

    level::Actor& actor_of(const Monster& monster) { return simulation_->actors()[monster.actor]; }

    Monster acting(std::size_t actor, std::size_t prop) {
        const auto& sphere = lit_props_[prop].sphere;
        Monster monster{actor, prop};
        if (sphere) {
            const auto to_world =
                render::ModelRenderer::axis_conversion() * props_in_the_viewers_light_[prop].transform;
            const auto centre = in_world_units({sphere->centre.x, sphere->centre.y, sphere->centre.z});
            monster.centre = glm::inverse(to_world) * glm::vec4(centre.x, centre.y, centre.z, 1.0F);
        }
        actor_of(monster).start(animations_of(props_in_the_viewers_light_[prop].model),
                                sphere ? sphere->radius * level::world_units_per_level_unit : 0.0F, seconds_);
        return monster;
    }

    // Among those of the segment, and what the scripts of characters know it by.
    std::uint32_t level_number() const { return static_cast<std::uint32_t>(level_.place ? level_.place->number : 0); }

    std::optional<level::Member> member() const {
        return noticed ? std::optional(level::member_at(in_world_units(
                             camera.position - glm::vec3(0.0F, camera_height_over_feet, 0.0F))))
                       : std::nullopt;
    }

    void load_events() {
        events_.reset();
        flags_ = {};
        scene_ = level_.place ? assets::scene_logic(install_, level_.place->segment) : std::nullopt;
        if (scene_) {
            events_.emplace(static_cast<std::int32_t>(level_.place->segment), std::move(scene_->tables),
                            scene_->scripts, flags_);
        }
    }

    // Shows a monster where it has gone.
    void place(const Monster& monster) {
        auto& actor = actor_of(monster);
        if (!std::exchange(actor.moved, false)) {
            return;
        }
        const auto transform = glm::make_mat4(level::transform_of(actor.creature, tables_->bodies).data());
        props_[monster.prop].transform = transform;
        props_in_the_viewers_light_[monster.prop].transform = transform;
        auto& prop = lit_props_[monster.prop];
        if (prop.sphere) {
            const auto centre = glm::vec3(render::ModelRenderer::axis_conversion() * transform * monster.centre) /
                                level::world_units_per_level_unit;
            prop.sphere->centre = {centre.x, centre.y, centre.z};
            find_lights_of(prop);
        }
    }

    static formats::Vec3 in_world_units(const glm::vec3& position) {
        return {position.x * level::world_units_per_level_unit, position.y * level::world_units_per_level_unit,
                position.z * level::world_units_per_level_unit};
    }

    effects::Obstacle solids_in_the_way() const {
        return [nearby = level::NearbyTrace(level_.bsp, placements())](
                   const formats::Vec3& from, const formats::Vec3& to) mutable -> std::optional<formats::Vec3> {
            constexpr float scale = 1.0F / level::world_units_per_level_unit;
            const formats::Vec3 end{to.x * scale, to.y * scale, to.z * scale};
            const auto reached = nearby({from.x * scale, from.y * scale, from.z * scale}, end);
            if (reached == end) {
                return std::nullopt;
            }
            return in_world_units({reached.x, reached.y, reached.z});
        };
    }

    // Those culled are not drawn, and are left unlit.
    void light_props(const std::vector<bool>& visible) {
        prop_lights_.clear();
        struct Lit {
            std::size_t light_count = 0;
            level::Colour ambient{};
            level::Colour specular{};
        };
        std::vector<Lit> lit;
        lit.reserve(lit_props_.size());
        for (std::size_t i = 0; i < lit_props_.size(); ++i) {
            if (!visible[i]) {
                lit.push_back({});
                continue;
            }
            const auto& prop = lit_props_[i];
            level::ObjectLighting lighting;
            if (prop.sphere) {
                const auto& [centre, radius] = *prop.sphere;
                auto lit_by = prop.lit_by;
                for (const auto& light :
                     level::lights_in_reach(lights_of_the_frame(), level_.bsp, centre, radius, placements())) {
                    lit_by.push_back({lasting_lights_ + light.source, light.share});
                }
                lighting = level::lighting_by(lit_by, lights_, centre, radius, prop.factors);
            }
            for (const auto& light : lighting.lights) {
                const auto& at = lights_[light.source].position;
                prop_lights_.push_back({{at.x, at.y, at.z}, light.range, glm::make_vec3(light.colour.data())});
            }
            lit.push_back({lighting.lights.size(), lighting.ambient, lighting.specular});
        }
        std::size_t first_light = 0;
        for (std::size_t i = 0; i < props_.size(); ++i) {
            props_[i].lighting = render::Lighting{std::span(prop_lights_).subspan(first_light, lit[i].light_count),
                                                  glm::make_vec3(lit[i].ambient.data()),
                                                  glm::make_vec3(lit[i].specular.data())};
            first_light += lit[i].light_count;
        }
    }

    // How the prop of that index among the simulation's active ones is shown.
    struct ActiveModels {
        // Its index in `props_`.
        std::size_t prop = 0;
        // The renderer's indices of its model and of the one that takes its place while it is on.
        std::size_t model = 0;
        std::size_t second_model = 0;
    };

    // The pose of the props or the monsters that show one model and play the same.
    struct OwnPose {
        std::size_t model = 0;
        model::Playback playback;
        model::Pose pose;
        std::optional<double> posed_at;
        bool used = false;
    };

    level::ActiveProp* active_prop(std::uint32_t object) {
        const auto props = simulation_->props();
        const auto found = std::ranges::find_if(
            props, [&](const level::ActiveProp& prop) { return prop.prop().object == object; });
        return found != props.end() ? &*found : nullptr;
    }

    // Has the active props show the model that they do now.
    void show_active_props() {
        const auto props = simulation_->props();
        for (std::size_t i = 0; i < props.size(); ++i) {
            const auto& numbers = active_props_[i];
            const auto model = props[i].shows_second_model() ? numbers.second_model : numbers.model;
            if (props_[numbers.prop].model == model) {
                continue;
            }
            for (auto* instances : {&props_, &props_in_the_viewers_light_}) {
                (*instances)[numbers.prop].model = model;
            }
            auto& lit = lit_props_[numbers.prop];
            lit.sphere = props[i].shown().sphere;
            find_lights_of(lit);
        }
    }

    // Those that show one model and play the same share a pose, and one that holds still is
    // computed once. It lasts until `give_own_poses` is called again.
    const model::Pose* own_pose(std::size_t model, const model::Playback& playback) {
        auto found = std::ranges::find_if(
            own_poses_, [&](const auto& own) { return own->model == model && own->playback == playback; });
        if (found == own_poses_.end()) {
            own_poses_.push_back(std::make_unique<OwnPose>(OwnPose{model, playback, {}, std::nullopt}));
            found = std::prev(own_poses_.end());
        }
        auto& own = **found;
        const auto& animations = animations_of(model);
        if (!own.posed_at || (*own.posed_at != seconds_ && !playback.holds_still(animations))) {
            own.pose = model::pose_at(prop_renderer_.drawable(model), animations, playback, seconds_);
            own.posed_at = seconds_;
        }
        own.used = true;
        return &own.pose;
    }

    // Gives the props that have been turned and the monsters that act their poses of the moment.
    void give_own_poses() {
        for (auto& own : own_poses_) {
            own->used = false;
        }
        for (const auto& monster : acting_monsters_) {
            const auto* playing = actor_of(monster).playing();
            const auto pose_on = [&](std::size_t model) {
                return playing != nullptr ? own_pose(model, *playing) : nullptr;
            };
            const auto* pose = pose_on(props_[monster.prop].model);
            props_[monster.prop].pose = pose;
            props_in_the_viewers_light_[monster.prop].pose = pose;
            for (const auto piece : monster.pieces) {
                pieces_[piece].pose = pose_on(pieces_[piece].model);
            }
        }
        const auto props = simulation_->props();
        for (std::size_t i = 0; i < props.size(); ++i) {
            const auto index = active_props_[i].prop;
            const auto* playing = props[i].playing();
            const auto* pose = playing != nullptr ? own_pose(props_[index].model, *playing) : nullptr;
            props_[index].pose = pose;
            props_in_the_viewers_light_[index].pose = pose;
        }
        std::erase_if(own_poses_, [](const auto& own) { return !own->used; });
    }

    // One for each of the level's models, or none in a level without doors.
    const std::vector<level::ModelPlacement>& placements() const { return simulation_->doors().placements(); }

    void place_models() {
        model_transforms_.clear();
        for (const auto& placement : placements()) {
            const auto& turn = placement.rotation;
            model_transforms_.emplace_back(glm::vec4(turn[0], turn[3], turn[6], 0.0F),
                                           glm::vec4(turn[1], turn[4], turn[7], 0.0F),
                                           glm::vec4(turn[2], turn[5], turn[8], 0.0F),
                                           glm::vec4(placement.translation.x, placement.translation.y,
                                                     placement.translation.z, 1.0F));
        }
    }

    render::LevelRenderer& renderer_;
    render::ModelRenderer& prop_renderer_;
    SkyView& sky_;
    const assets::Install& install_;
    const assets::LevelLibrary& library_;
    // Null when the props are not wanted.
    const assets::Tables* tables_;
    const assets::ModelLibrary* models_;
    const LevelOptions& options_;
    const bool steam_release_;
    Lens lens_;
    assets::Level level_;
    // The props, from `first_monster_` on the monsters, and from `first_item_` on the items.
    std::vector<render::ModelRenderer::Instance> props_;
    std::vector<render::ModelRenderer::Instance> props_in_the_viewers_light_;
    std::size_t first_monster_ = 0;
    std::size_t first_item_ = 0;
    // Those of them that the frame draws.
    std::vector<render::ModelRenderer::Instance> shown_;
    std::size_t visible_props_ = 0;
    // The renderer's indices of the bodies whose standing animation plays, and of the models of
    // props that the animation they start in moves.
    std::vector<std::size_t> moving_;
    std::vector<std::size_t> moving_props_;
    // The animations of the props' models, by the renderer's index of each model that has any.
    std::unordered_map<std::size_t, model::AnimationSet> animations_;
    // An object that a monster wears or holds.
    struct Piece {
        // The index in `props_` of the monster.
        std::size_t monster = 0;
        // The renderer's index of its model.
        std::size_t model = 0;
        // The bone of the body's first model it is attached to. Without one it has a skeleton of
        // its own and shares the body's world transform.
        std::optional<std::size_t> bone;
        float scale_relative_to_body = 1.0F;
        // That skeleton's while the monster is in a pose of its own.
        const model::Pose* pose = nullptr;
    };

    render::ModelRenderer::Instance worn_by(const render::ModelRenderer::Instance& body, const Piece& piece) const {
        if (piece.bone) {
            return prop_renderer_.attached(body, piece.model, *piece.bone, piece.scale_relative_to_body);
        }
        auto copy = body;
        copy.model = piece.model;
        copy.pose = piece.pose;
        return copy;
    }

    std::vector<Piece> pieces_;
    // One for each of the active props of the simulation.
    std::vector<ActiveModels> active_props_;
    // Of every prop of the level its number among the objects and the bounding sphere that it is
    // made with. Those that are not drawn, as the locks of doors are, are among them.
    std::vector<std::pair<std::uint32_t, std::optional<level::BoundingSphere>>> prop_spheres_;
    std::vector<std::unique_ptr<OwnPose>> own_poses_;
    std::vector<Monster> acting_monsters_;
    // What has happened in the segment of the level on show, and what makes things happen there.
    level::WorldFlags flags_;
    std::optional<assets::SceneLogic> scene_;
    std::optional<level::SceneEvents> events_;
    // Of the level on show. It reads the level, the scene logic and the models.
    std::optional<level::Simulation> simulation_;
    // The monsters whose bodies get texture swaps from what they wear: by the index of each in
    // `props_`, the renderer's index of its body without the swaps.
    std::unordered_map<std::size_t, std::size_t> bare_bodies_;
    std::vector<render::ModelRenderer::Instance> held_;
    std::vector<render::Light> prop_lights_;
    // Every light of the level and of what its props carry, and after those the ones of the
    // frame: the party's and those of the effects.
    std::vector<level::PointLight> lights_;
    std::size_t lasting_lights_ = 0;
    struct LitProp {
        std::optional<level::BoundingSphere> sphere;
        data::LightFactors factors;
        // Of the lasting lights: what it is lit by, and what that is to become.
        std::vector<level::InReach> lit_by = {};
        std::vector<level::InReach> in_reach = {};
    };
    std::span<const level::PointLight> lasting_lights() const { return std::span(lights_).first(lasting_lights_); }
    std::span<const level::PointLight> lights_of_the_frame() const {
        return std::span(lights_).subspan(lasting_lights_);
    }
    void find_lights_of(LitProp& prop) const {
        if (prop.sphere) {
            prop.in_reach = level::lights_in_reach(lasting_lights(), level_.bsp, prop.sphere->centre,
                                                   prop.sphere->radius, placements());
        }
    }

    // One for each of `props_`.
    std::vector<LitProp> lit_props_;
    // One for each of the level's models, or none in a level without doors.
    std::vector<glm::mat4> model_transforms_;
    bool has_water_ = false;
    double seconds_ = 0.0;
    level::PartyLight party_light_;
    // None without the props: their table comes from the import too.
    std::optional<LaunchedEffects> effects_;
    std::minstd_rand flickering_;
    unsigned flicker_ = 0;
    std::optional<level::Fog> fog_;
    bool under_the_sky_ = false;
    Fly start_;
    std::size_t index_ = 0;
    std::size_t waypoint_ = 0;
};

void apply(const LevelOptions& options, render::LevelRenderer& renderer) {
    renderer.textured = options.textured;
    renderer.lit = options.lit;
    renderer.lightmap_offset = options.lightmaps_where_taken ? level::lightmap_correction : 0.0F;
}

std::size_t first_level(const assets::LevelLibrary& library, const LevelOptions& options) {
    if (library.names().empty()) {
        throw std::runtime_error("no levels in " + formats::text_of(options.game_dir));
    }
    return options.level.empty() ? 0 : library.find(options.level);
}

} // namespace

int shoot_level(const LevelOptions& options) {
    const Game game(options);
    const auto index = first_level(game.levels, options);
    const render::Device device(options.device);
    render::OffscreenTarget target(device, options.size);
    render::LevelRenderer renderer(device, target.render_pass());
    render::ModelRenderer prop_renderer(device, target.render_pass());
    apply(options, renderer);
    SkyView sky(device, target.render_pass(), game.install);
    render::BillboardRenderer billboards(device, target.render_pass());
    render::ModelRenderer effect_models(device, target.render_pass());
    Stage stage(renderer, prop_renderer, sky, billboards, effect_models, game, options);
    stage.show(index, true);
    stage.advance(options.seconds);
    const auto image = target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); }, stage.clear_colour());
    formats::write_file(*options.shot, formats::encode_png(image));
    std::cout << "wrote " << formats::text_of(*options.shot) << " with " << device.name() << '\n';
    if (options.frames) {
        std::cout << "drawing " << stage.title() << '\n';
        time_frames(
            target, *options.frames, [&](float seconds) { stage.advance(seconds); },
            [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); }, stage.clear_colour());
    }
    return finish(device);
}

int show_level(const LevelOptions& options) {
    const Game game(options);
    const auto index = first_level(game.levels, options);
    const Sdl sdl;
    const Window window(options.size);
    const render::Device device(for_window(options.device, window));
    std::cout << "drawing with " << device.name() << std::endl;
    render::WindowTarget target(device, window.pixels());
    render::LevelRenderer renderer(device, target.render_pass());
    render::ModelRenderer prop_renderer(device, target.render_pass());
    apply(options, renderer);
    SkyView sky(device, target.render_pass(), game.install);
    render::BillboardRenderer billboards(device, target.render_pass());
    render::ModelRenderer effect_models(device, target.render_pass());
    Stage stage(renderer, prop_renderer, sky, billboards, effect_models, game, options);
    stage.show(index, true);

    FlyingInput input(400.0F);
    std::string title;
    std::uint64_t shown = 0;
    Uint64 last = SDL_GetTicksNS();
    for (bool running = true; running;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            input.handle(event, stage.camera);
            switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                running = false;
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                target.resize(window.pixels());
                break;
            case SDL_EVENT_KEY_DOWN:
                if (is_unwanted_repeat(event.key)) {
                    break;
                }
                switch (event.key.key) {
                case SDLK_ESCAPE:
                    running = false;
                    break;
                case SDLK_PAGEDOWN:
                    stage.show_next(true);
                    break;
                case SDLK_PAGEUP:
                    stage.show_next(false);
                    break;
                case SDLK_N:
                    stage.step_waypoint(true);
                    break;
                case SDLK_P:
                    stage.step_waypoint(false);
                    break;
                case SDLK_R:
                    stage.back_to_start();
                    break;
                case SDLK_L:
                    show_next_part(renderer);
                    break;
                case SDLK_M:
                    stage.move_lightmaps();
                    break;
                case SDLK_O:
                    stage.props_shown = !stage.props_shown;
                    break;
                case SDLK_X:
                    stage.monsters_shown = !stage.monsters_shown;
                    break;
                case SDLK_I:
                    stage.items_shown = !stage.items_shown;
                    break;
                case SDLK_J:
                    stage.gear_shown = !stage.gear_shown;
                    break;
                case SDLK_F:
                    stage.open_or_shut_doors();
                    break;
                case SDLK_U:
                case SDLK_RETURN:
                    stage.use_what_is_ahead();
                    break;
                case SDLK_K:
                    stage.operate_every_prop();
                    break;
                case SDLK_1:
                case SDLK_2:
                case SDLK_3:
                case SDLK_4:
                case SDLK_5:
                    stage.launch(launches[event.key.key - SDLK_1].kind);
                    break;
                case SDLK_6:
                    stage.emit();
                    break;
                case SDLK_0:
                    stage.noticed = !stage.noticed;
                    break;
                case SDLK_H:
                    stage.water_shown = !stage.water_shown;
                    break;
                case SDLK_T:
                    stage.party_light_shown = !stage.party_light_shown;
                    break;
                case SDLK_G:
                    stage.fog_shown = !stage.fog_shown;
                    break;
                case SDLK_Y:
                    stage.sky_shown = !stage.sky_shown;
                    break;
                case SDLK_HOME:
                    stage.step_weather(false);
                    break;
                case SDLK_END:
                    stage.step_weather(true);
                    break;
                default:
                    break;
                }
                break;
            default:
                break;
            }
        }

        const Uint64 now = SDL_GetTicksNS();
        const float passed = static_cast<float>(now - last) * 1e-9F;
        last = now;
        stage.camera.move(input.hold(passed, stage.camera));

        if (auto current = stage.title(); current != title) {
            title = std::move(current);
            SDL_SetWindowTitle(window.handle, title.c_str());
        }
        stage.advance(passed);
        const bool drawn = target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); }, stage.clear_colour());
        if (!drawn) {
            SDL_Delay(20);
        }
        if (drawn && options.frames && ++shown >= *options.frames) {
            running = false;
        }
    }
    device.wait_idle();
    return finish(device);
}
