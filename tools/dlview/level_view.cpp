#include "level_view.h"

#include "fly.h"
#include "launched_effects.h"
#include "level_library.h"
#include "model_library.h"
#include "sky_view.h"
#include "timing.h"
#include "window.h"

#include "engine/data/segment_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/io.h"
#include "engine/formats/image.h"
#include "engine/formats/npc_script.h"
#include "engine/level/acting_creature.h"
#include "engine/level/character_script.h"
#include "engine/level/creature_animation.h"
#include "engine/level/fog.h"
#include "engine/level/lighting.h"
#include "engine/level/moving_light.h"
#include "engine/level/prop_animation.h"
#include "engine/level/props.h"
#include "engine/level/walking.h"
#include "engine/level/water.h"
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
#include <ranges>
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
// The speed that most of the game's triggers give a door.
constexpr float door_speed = 4.0F;
// The camera carries the light of a member of the party whose feet are this far under it, which
// puts the light at the height of a waypoint when the camera is at one.
constexpr float camera_height_over_feet = 64.0F + camera_height_over_waypoint;
// The game picks a new intensity for the party's light with every frame it draws.
constexpr double flickers_per_second = 60.0;
// How far ahead of the camera a prop can be operated, in level units.
constexpr float reach = 640.0F;
// The game runs the emitter of a prop it has just made for this long (1.5C `0050bd00`).
constexpr float prop_emitter_warm_up_seconds = 3.0F;

// The level on show and the camera in it.
class Stage {
public:
    // `models` is null when the props are not wanted.
    Stage(render::LevelRenderer& renderer, render::ModelRenderer& prop_renderer, SkyView& sky,
          render::BillboardRenderer& billboards, render::ModelRenderer& effect_models, const LevelLibrary& library,
          const ModelLibrary* models, const LevelOptions& options)
        : monsters_shown(options.monsters), gear_shown(options.gear), items_shown(options.items),
          water_shown(options.water),
          party_light_shown(options.party_light), fog_shown(options.fog), sky_shown(options.sky),
          weather(library.steam_release() ? std::min(options.weather, sky::weather_count - 1) : sky::fair_weather),
          renderer_(renderer), prop_renderer_(prop_renderer), sky_(sky), library_(library), models_(models),
          options_(options), lens_(library.steam_release(), options.field_of_view),
          party_light_(library.steam_release() ? level::steam_party_light : level::collectors_party_light) {
        if (models_ != nullptr) {
            effects_.emplace(options.game_dir, options.import_dir, billboards, effect_models, models_);
            sky_.load_models(*models_);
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
    std::size_t weather = sky::fair_weather;

    void show(std::size_t index, bool where_the_options_say) {
        level_ = library_.load(index);
        index_ = index;
        door_positions_.clear();
        for (const auto& door : level_.doors) {
            door_positions_.push_back(door.rotates_endlessly() ? 0.0F : door.open_at * options_.doors);
        }
        doors_open_ = options_.doors >= 1.0F;
        doors_moving_ = false;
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
        under_the_sky_ = library_.segments() != nullptr && level_.home &&
                         sky::over_level(*library_.segments(), level_.home->segment, level_.home->number);
        if (where_the_options_say && options_.waypoint && *options_.waypoint >= level_.waypoints.size()) {
            throw std::runtime_error(level_.name + " has " + std::to_string(level_.waypoints.size()) + " waypoints");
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
                std::cerr << "dlview: " << names[wanted] << " cannot be shown: " << error.what() << '\n';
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
            const auto& home = *level_.home;
            sky_.draw(commands, extent, camera.view_projection(lens_, aspect(extent)),
                      {home.segment, home.x + double{camera.position.x} * level::world_units_per_level_unit,
                       home.z + double{camera.position.z} * level::world_units_per_level_unit, hour(), daylight(),
                       weather, fog_colour()});
        }
        const auto lit_effects =
            effects_ ? std::span(effects_->lights()) : std::span<const LaunchedEffects::Lit>{};
        renderer_.fog = fog_shown ? fog_ : std::nullopt;
        renderer_.lights.clear();
        if (party_light_shown) {
            renderer_.lights.push_back(party_light_.on_walls(level_.solids, feet, camera.yaw, flicker_, placements_));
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
            for (const auto& actor : actors_) {
                if (actor.life && actor.life->gone()) {
                    visible[actor.monster] = false;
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
        for (auto& actor : actors_) {
            act(actor, std::max(seconds, 0.0F));
        }
        give_own_poses();
        sky_.advance(seconds);
        const bool turning_on = doors_open_ && std::ranges::any_of(level_.doors, &level::Door::rotates_endlessly);
        if (seconds <= 0.0F || !(doors_moving_ || turning_on)) {
            return;
        }
        const float amount = door_speed * seconds / level::seconds_per_door_speed;
        doors_moving_ = false;
        for (std::size_t i = 0; i < level_.doors.size(); ++i) {
            const auto& door = level_.doors[i];
            if (door.rotates_endlessly()) {
                door_positions_[i] = doors_open_ ? door.nearer_open(door_positions_[i], amount) : door_positions_[i];
                continue;
            }
            const float position = doors_open_ ? door.nearer_open(door_positions_[i], amount)
                                               : door.nearer_shut(door_positions_[i], amount);
            doors_moving_ = doors_moving_ || position != door_positions_[i];
            door_positions_[i] = position;
        }
        place_models();
        choose_lights_of_props();
    }

    void step_weather(bool forwards) {
        if (!library_.steam_release()) {
            return;
        }
        weather = (weather + (forwards ? 1 : sky::weather_count - 1)) % sky::weather_count;
        fog_ = fog_of_the_level();
    }

    void open_or_shut_doors() {
        doors_open_ = !doors_open_;
        doors_moving_ = !level_.doors.empty();
    }

    // Turns on, or off, the nearest prop that can be and that the camera looks at from within reach.
    void operate_prop_ahead() {
        const auto ahead = camera.ahead();
        Operable* found = nullptr;
        float nearest = reach;
        for (auto& operable : operable_) {
            const auto& sphere = lit_props_[operable.prop].sphere;
            if (!sphere) {
                continue;
            }
            const auto to_centre = glm::vec3(sphere->centre.x, sphere->centre.y, sphere->centre.z) - camera.position;
            const float along = glm::dot(to_centre, ahead);
            if (along > 0.0F && along < nearest && glm::length(to_centre - along * ahead) <= sphere->radius) {
                found = &operable;
                nearest = along;
            }
        }
        if (found != nullptr) {
            operate(*found, !found->on);
            give_own_poses();
            choose_lights_of_props();
        }
    }

    // Turns every prop that can be on, or all of them off when none is left to turn on.
    void operate_every_prop() {
        const bool on = std::ranges::any_of(operable_, [](const Operable& operable) { return !operable.on; });
        for (auto& operable : operable_) {
            if (operable.on != on) {
                operate(operable, on);
            }
        }
        give_own_poses();
        choose_lights_of_props();
    }

    void move_lightmaps() {
        renderer_.lightmap_offset = renderer_.lightmap_offset == 0.0F ? level::lightmap_correction : 0.0F;
    }

    // Places the camera at a waypoint, looking along its first link; at the centre of a level without any.
    void move_camera_to(std::size_t waypoint) {
        camera = {};
        if (level_.waypoints.empty()) {
            camera.position = level_.centre;
            waypoint_ = 0;
            return;
        }
        waypoint_ = waypoint % level_.waypoints.size();
        const auto& here = level_.waypoints[waypoint_];
        camera.position = here.position + glm::vec3(0.0F, camera_height_over_waypoint, 0.0F);
        if (!here.links.empty()) {
            const auto next = level_.waypoints[here.links.front()].position;
            camera.face({next.x, camera.position.y, next.z});
        }
    }

    void step_waypoint(bool forwards) {
        const auto count = level_.waypoints.size();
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
            if (const auto on = std::ranges::count_if(operable_, &Operable::on); on != 0) {
                shown += ", " + std::to_string(on) + " of " + std::to_string(operable_.size()) + " turned on";
            }
            said(first_item_ - first_monster_, "monster", "monsters", monsters_shown);
            if (monsters_shown && !gear_shown && !(pieces_.empty() && bare_bodies_.empty())) {
                shown += " without their gear";
            }
            said(props_.size() - first_item_, "item", "items", items_shown);
        }
        if (!level_.doors.empty()) {
            shown += ", " + std::to_string(level_.doors.size()) + (level_.doors.size() == 1 ? " door" : " doors") +
                     (doors_moving_ ? (doors_open_ ? " opening" : " shutting") : doors_open_ ? " open" : "");
        }
        if (has_water_) {
            shown += water_shown ? ", water" : ", water hidden";
        }
        if (!party_light_shown) {
            shown += ", no party light";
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
            if (library_.steam_release()) {
                shown += ", weather " + std::to_string(weather);
            }
        }
        return level_.name + ", " + std::to_string(level_.mesh.drawn_faces) + " faces" + shown + ", at " +
               whole(camera.position.x) + "," + whole(camera.position.y) + "," + whole(camera.position.z) +
               " - dlview";
    }

private:
    // Some levels begin with waypoints that nothing leads to, outside their walls.
    std::size_t first_linked_waypoint() const {
        for (std::size_t i = 0; i < level_.waypoints.size(); ++i) {
            if (!level_.waypoints[i].links.empty()) {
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
                std::cerr << "dlview: " << what << ' ' << number << ": " << error.what() << '\n';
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
        prop_lights_.clear();
        moving_.clear();
        moving_props_.clear();
        animations_.clear();
        operable_.clear();
        own_poses_.clear();
        actors_.clear();
        paths_.reset();
        pieces_.clear();
        bare_bodies_.clear();
        prop_renderer_.clear();
        first_monster_ = 0;
        first_item_ = 0;
        if (models_ == nullptr || !library_.prop_kinds()) {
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
                    std::cerr << "dlview: the animations of model " << number << ": " << error.what() << '\n';
                }
            }
            return model;
        };

        lights_ = level_.lights;
        for (const auto& prop : level_.props.props) {
            const auto* model = model_of(prop.model);
            const auto kind = formats::PropRecord::parse(library_.prop_kinds()->record(prop.kind));
            const auto bone_position = [&](std::string_view bone) {
                return model != nullptr ? level::bone_world_position(model->shape, model->pose, prop.transform, bone)
                                        : std::nullopt;
            };
            const auto carried = level::carried_lights(models_->prop_lights(), prop, kind, bone_position);
            lights_.insert(lights_.end(), carried.begin(), carried.end());
            for (const auto& light : level::wall_lights(models_->prop_lights(), prop, kind, bone_position)) {
                level::paint(level_.mesh, level_.solids, light);
            }
            if (const auto emitter = level::carried_emitter(models_->prop_lights(), prop, kind, bone_position)) {
                effects_->add_emitter(*emitter);
            }
        }

        const auto report = [&](std::size_t number, const char* what) {
            if (number != 0) {
                std::cerr << "dlview: " << level_.name << ": " << number << ' ' << what << '\n';
            }
        };
        std::size_t left_out = level_.props.refused + level_.props.without_model;
        for (const auto& prop : level_.props.props) {
            if (prop.hidden) {
                continue;
            }
            auto* model = model_of(prop.model);
            if (model == nullptr) {
                ++left_out;
                continue;
            }
            stand(*model, prop.transform,
                  models_->prop_lights().factors_of(prop.kind, models_->models().model(prop.model)), &moving_props_);
            Operable operable{props_in_the_viewers_light_.size() - 1, prop.kind, *model->number};
            operable.sphere = lit_props_.back().sphere;
            if (auto* second = prop.second_model ? model_of(*prop.second_model) : nullptr) {
                operable.second_model = number_of(*second, &moving_props_);
                operable.second_sphere = level::bounding_sphere_of(second->shape, second->pose, prop.transform);
            }
            const auto& animations = animations_of(operable.model);
            if (animations.first) {
                operable.playback.play(animations, *animations.first, 0.0);
            }
            const auto& when_on = animations_of(operable.second_model.value_or(operable.model));
            if (operable.second_model || when_on.find(level::prop_animation::on) != nullptr ||
                when_on.find(level::prop_animation::turning_on) != nullptr) {
                operable_.push_back(std::move(operable));
            }
        }
        first_monster_ = props_in_the_viewers_light_.size();
        report(left_out, "props left out, they cannot be made or their models shown");

        const auto& usual = models_->prop_lights().usual;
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
        paths_.emplace(level_.solids, level_.navigation);
        std::map<std::size_t, std::set<std::uint8_t>> played;
        std::vector<std::optional<level::CharacterScript>> scripts;
        for (const auto& creature : level_.creatures.creatures) {
            scripts.push_back(acts(creature) ? script_of(creature, played[creature.body]) : std::nullopt);
        }
        const auto animate = [&](Loaded* model, std::size_t body) {
            if (const auto numbers = played.find(body);
                model != nullptr && !model->number && !model->shape.models.empty() && numbers != played.end()) {
                model->animations = models_->body_animations(body, models_->bodies().body(body).style,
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
            if (acts(creature)) {
                actors_.push_back(actor_of(creature, monster, std::move(scripts[i])));
            }
            if (!creature.swaps.empty()) {
                if (auto* bare = loaded(bodies, creature.body, "body",
                                        [&](std::size_t number) { return models_->load_body(number); })) {
                    animate(bare, creature.body);
                    bare_bodies_.emplace(monster, number_of(*bare, &moving_));
                }
            }
            const float body_scale = models_->bodies().body(creature.body).model.scale;
            for (const auto& attachment : creature.gear) {
                if (!attachment.socket) {
                    auto* worn = loaded(worn_models[{attachment.model, creature.body}], attachment.model, "item model",
                                        [&](std::size_t model) { return models_->load_worn(model, creature.body); });
                    if (worn != nullptr) {
                        animate(worn, creature.body);
                        pieces_.push_back({monster, number_of(*worn, &moving_), std::nullopt, 1.0F});
                        if (acts(creature)) {
                            actors_.back().pieces.push_back(pieces_.size() - 1);
                        }
                    } else {
                        ++pieces_skipped;
                    }
                    continue;
                }
                const auto bone = body->shape.bone_of(models_->attachments().sockets[*attachment.socket]);
                auto* model = bone ? item_model(attachment.model) : nullptr;
                if (model == nullptr) {
                    ++pieces_skipped;
                    continue;
                }
                const float scale = models_->item_models().find(attachment.model)->scale;
                pieces_.push_back(
                    {monster, number_of(*model, nullptr), bone, model::size_against_body(scale, body_scale)});
            }
        }
        first_item_ = props_in_the_viewers_light_.size();
        report(left_out, "monsters left out, they cannot be made or their bodies shown");
        report(pieces_skipped, "pieces of what the monsters wear left out: a body without the bone, or a model that"
                               " cannot be shown");

        left_out = level_.items.refused + level_.items.without_model;
        for (const auto& item : level_.items.items) {
            auto* model = item_model(item.model);
            if (model == nullptr) {
                ++left_out;
                continue;
            }
            stand(*model, item.transform, usual, nullptr);
        }
        report(left_out, "items left out, they cannot be made or their models shown");
        props_ = props_in_the_viewers_light_;
        choose_lights_of_props();
    }

    float hour() const { return std::clamp(options_.hour, 0.0F, 24.0F); }

    // The three that follow are for a level of a segment.
    float daylight() const {
        const auto whole_hour = static_cast<std::size_t>(hour()) % data::SegmentTable::hours_per_day;
        return library_.segments()->daylight_at(whole_hour, hour() - std::floor(hour()));
    }

    data::FogColour::Rgb fog_colour() const {
        return sky::fog_colour(library_.segments()->fog_colours, level_.settings->fog_colour, daylight(), weather);
    }

    // By the hour and the release: the colour of a level under the sky follows the daylight.
    std::optional<level::Fog> fog_of_the_level() const {
        if (library_.segments() == nullptr || !level_.settings) {
            return std::nullopt;
        }
        return level::fog_of(*level_.settings, as_colour(fog_colour()),
                             library_.steam_release() ? level::WallFogEnd::AsSet : level::WallFogEnd::ByViewDistance);
    }

    // The lights that join those of the level for a frame: the party's and those of the effects.
    void gather_the_lights_of_the_frame() {
        lights_of_the_frame_.clear();
        if (party_light_shown) {
            const formats::Vec3 at{camera.position.x, camera.position.y, camera.position.z};
            lights_of_the_frame_.push_back(party_light_.on_objects(
                level_.solids, {at.x, at.y - camera_height_over_feet, at.z}, at, placements_));
        }
        if (effects_) {
            for (const auto& lit : effects_->lights()) {
                lights_of_the_frame_.push_back(lit.light.on_level_objects(lit.position));
            }
        }
    }

    level::ObjectLighting lighting_now(const formats::Vec3& centre, float radius, const data::LightFactors& factors) {
        gather_the_lights_of_the_frame();
        const auto of_the_level = level::lighting_of(lights_, level_.solids, centre, radius, factors, placements_);
        return level::lighting_with(lights_of_the_frame_, lights_, of_the_level, level_.solids, centre, radius,
                                    factors, placements_);
    }

    std::optional<LaunchedEffects::ModelLighting> lighting_of_an_effect(const formats::Vec3& centre, float radius) {
        if (!renderer_.lit) {
            return std::nullopt;
        }
        const auto chosen = lighting_now(centre, radius, models_->prop_lights().usual);
        return LaunchedEffects::ModelLighting::of(chosen, lights_, lights_of_the_frame_);
    }

    effects::ParticleLighting lighting_of_particles(const formats::Vec3& emitter) {
        effects::ParticleLighting lighting;
        if (!renderer_.lit) {
            lighting.least = {255.0F, 255.0F, 255.0F};
            return lighting;
        }
        // shortcut: the lights of an object stand in for the game's own choice for an emitter,
        // which leaves out every special light but the most intense; write that choice out if
        // two special lights on one emitter ever show.
        const auto chosen = lighting_now(emitter * (1.0F / level::world_units_per_level_unit),
                                         1.0F / level::world_units_per_level_unit, {});
        for (const auto& light : chosen.lights | std::views::take(2)) {
            lighting.lights.push_back(light.source < lights_.size()
                                          ? lights_[light.source]
                                          : lights_of_the_frame_[light.source - lights_.size()]);
        }
        return lighting;
    }

    // The game chooses the lights of an object anew whenever it draws the object, so what a door
    // occludes changes as the door moves. The lights of the level are chosen here, and the
    // party's light, which the game keeps besides, joins them as the frame is drawn.
    void choose_lights_of_props() {
        lightings_.clear();
        lightings_.reserve(lit_props_.size());
        for (const auto& prop : lit_props_) {
            lightings_.push_back(level_lights_on(prop));
        }
    }

    static bool acts(const level::Creature& creature) {
        const bool stays = creature.dead || (creature.dormant && creature.action == level::creature_action::stand);
        return !creature.unseen && !stays;
    }

    // Reads the script of a creature that has one, and adds the animations it may play to `played`.
    std::optional<level::CharacterScript> script_of(const level::Creature& creature,
                                                    std::set<std::uint8_t>& played) const {
        namespace action = level::creature_action;
        std::set<std::size_t> actions{action::stand, action::walk, action::run, creature.action};
        std::optional<level::CharacterScript> script;
        const auto kind = formats::MonsterRecord::parse(library_.monsters()->record(creature.kind));
        if (kind.npc != 0 && library_.scripts() && !creature.dormant) {
            try {
                auto code = formats::disassemble_npc_script(library_.scripts()->bytecode(kind.npc));
                script.emplace(std::move(code), static_cast<std::int32_t>(creature.instance));
                actions.merge(script->actions());
            } catch (const std::exception& error) {
                std::cerr << "dlview: the script of monster " << creature.kind << ": " << error.what() << '\n';
            }
        }
        for (const auto number : actions) {
            for (const auto& play : models_->actions().plays(number, creature.body)) {
                const auto at_ease = level::creature_stance::at_ease;
                played.insert({play.animation.value_or(at_ease), play.mirrored.value_or(at_ease),
                               play.next.value_or(at_ease)});
            }
        }
        return script;
    }

    // A monster that does more than stand.
    struct Actor {
        // Its index in `props_`.
        std::size_t monster = 0;
        level::Creature creature;
        // None for one that keeps to its first action.
        std::optional<level::ActingCreature> life;
        model::Playback playback;
        // While it plays the same it is in its model's pose, as those that only stand are.
        model::Playback as_made;
        // The centre of its bounding sphere, in model space.
        glm::vec4 centre{0.0F, 0.0F, 0.0F, 1.0F};
        // Those of `pieces_` that it wears on skeletons of their own.
        std::vector<std::size_t> pieces;
    };

    Actor actor_of(const level::Creature& creature, std::size_t monster,
                   std::optional<level::CharacterScript> script) const {
        Actor actor{monster, creature, std::nullopt, {}, {}, {}, {}};
        const auto& sphere = lit_props_[monster].sphere;
        if (sphere) {
            const auto to_world =
                render::ModelRenderer::axis_conversion() * props_in_the_viewers_light_[monster].transform;
            const auto centre = in_world_units({sphere->centre.x, sphere->centre.y, sphere->centre.z});
            actor.centre = glm::inverse(to_world) * glm::vec4(centre.x, centre.y, centre.z, 1.0F);
        }
        if (!creature.dormant) {
            const auto kind = formats::MonsterRecord::parse(library_.monsters()->record(creature.kind));
            const float radius = sphere ? sphere->radius * level::world_units_per_level_unit : 0.0F;
            actor.life.emplace(creature, kind, radius, std::move(script));
        }
        const auto& animations = animations_of(props_in_the_viewers_light_[monster].model);
        actor.as_made.play(animations, level::creature_stance::at_ease, 0.0);
        if (creature.action == level::creature_action::stand) {
            actor.playback = actor.as_made;
        } else {
            // It is in the pose from the start: the easing is over.
            constexpr double already = 1.0;
            level::act(actor.playback, animations, models_->actions(), creature.action,
                       {creature.body, creature.mirrored}, seconds_ - already);
        }
        return actor;
    }

    // Has a monster go on for the last `seconds`.
    void act(Actor& actor, float seconds) {
        constexpr float longest_step = 1.0F / 30.0F;
        const auto& animations = animations_of(props_[actor.monster].model);
        const level::Performer performer{actor.creature.body, actor.creature.mirrored};
        const auto level_number = static_cast<std::int32_t>(level_.home ? level_.home->number : 0);
        for (float left = seconds; left > 0.0F;) {
            const float step = std::min(left, longest_step);
            left -= step;
            const double now = seconds_ - left;
            if (actor.life) {
                actor.life->update(step, *paths_, level_number, acting_);
                if (const auto action = actor.life->take_action()) {
                    level::act(actor.playback, animations, models_->actions(), *action, performer, now);
                }
            }
            level::update(actor.playback, animations, models_->actions(), performer, now);
        }
        if (!actor.life || (actor.life->position() == actor.creature.position &&
                            actor.life->heading() == actor.creature.heading)) {
            return;
        }
        actor.creature.position = actor.life->position();
        actor.creature.heading = actor.life->heading();
        const auto transform = glm::make_mat4(level::transform_of(actor.creature, models_->bodies()).data());
        props_[actor.monster].transform = transform;
        props_in_the_viewers_light_[actor.monster].transform = transform;
        auto& prop = lit_props_[actor.monster];
        if (prop.sphere) {
            const auto centre = glm::vec3(render::ModelRenderer::axis_conversion() * transform * actor.centre) /
                                level::world_units_per_level_unit;
            prop.sphere->centre = {centre.x, centre.y, centre.z};
            lightings_[actor.monster] = level_lights_on(prop);
        }
    }

    static formats::Vec3 in_world_units(const glm::vec3& position) {
        return {position.x * level::world_units_per_level_unit, position.y * level::world_units_per_level_unit,
                position.z * level::world_units_per_level_unit};
    }

    effects::Obstacle solids_in_the_way() const {
        return [nearby = level::NearbyTrace(level_.solids, placements_)](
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
        const auto as_drawn = [](const level::PointLight& light, const level::ObjectLighting::Light& chosen) {
            return render::Light{{light.position.x, light.position.y, light.position.z}, chosen.range,
                                 glm::make_vec3(chosen.colour.data())};
        };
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
            const auto* chosen = &lightings_[i];
            level::ObjectLighting with_the_frame;
            if (!lights_of_the_frame_.empty() && prop.sphere) {
                with_the_frame = level::lighting_with(lights_of_the_frame_, lights_, *chosen, level_.solids,
                                                      prop.sphere->centre, prop.sphere->radius, prop.factors,
                                                      placements_);
                chosen = &with_the_frame;
            }
            for (const auto& light : chosen->lights) {
                const auto& source = light.source < lights_.size()
                                         ? lights_[light.source]
                                         : lights_of_the_frame_[light.source - lights_.size()];
                prop_lights_.push_back(as_drawn(source, light));
            }
            lit.push_back({chosen->lights.size(), chosen->ambient, chosen->specular});
        }
        std::size_t first_light = 0;
        for (std::size_t i = 0; i < props_.size(); ++i) {
            props_[i].lighting = render::Lighting{std::span(prop_lights_).subspan(first_light, lit[i].light_count),
                                                  glm::make_vec3(lit[i].ambient.data()),
                                                  glm::make_vec3(lit[i].specular.data())};
            first_light += lit[i].light_count;
        }
    }

    // A prop that can be turned on: its model has an animation for it, or another model takes its
    // place then.
    struct Operable {
        // Its index in `props_`.
        std::size_t prop = 0;
        std::uint16_t kind = 0;
        // The renderer's indices of its model and of the one that takes its place while it is on.
        std::size_t model = 0;
        std::optional<std::size_t> second_model = std::nullopt;
        // The bounding sphere of each.
        std::optional<level::BoundingSphere> sphere = std::nullopt;
        std::optional<level::BoundingSphere> second_sphere = std::nullopt;
        bool on = false;
        // Until it is operated it is in its model's pose, as every prop the game has just made.
        bool operated = false;
        model::Playback playback = {};
    };

    // The pose of the props or the monsters that show one model and play the same.
    struct OwnPose {
        std::size_t model = 0;
        model::Playback playback;
        model::Pose pose;
        std::optional<double> posed_at;
        bool used = false;
    };

    // The game turns a prop on by the action that opens it, and off again by the one that shuts
    // it where a switch does that. The viewer does without the animation in between where the
    // model has none, and puts back the first model of a prop that the game never mends.
    void operate(Operable& operable, bool on) {
        using namespace level::prop_animation;
        operable.on = on;
        const auto shown = on ? operable.second_model.value_or(operable.model) : operable.model;
        const auto& animations = animations_of(shown);
        if (on) {
            operable.operated = true;
            level::act(operable.playback, animations,
                       animations.find(turning_on) != nullptr ? level::PropAction::TurnOn : level::PropAction::StayOn,
                       operable.kind, seconds_);
        } else if (operable.second_model) {
            operable.operated = false;
            operable.playback = {};
        } else {
            level::act(operable.playback, animations,
                       animations.find(turning_off) != nullptr ? level::PropAction::TurnOff
                                                               : level::PropAction::StayOff,
                       operable.kind, seconds_);
        }
        lit_props_[operable.prop].sphere = on && operable.second_model ? operable.second_sphere : operable.sphere;
        for (auto* instances : {&props_, &props_in_the_viewers_light_}) {
            (*instances)[operable.prop].model = shown;
            (*instances)[operable.prop].pose = nullptr;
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

    // Gives the operated props and the monsters that act their poses of the moment.
    void give_own_poses() {
        for (auto& own : own_poses_) {
            own->used = false;
        }
        for (const auto& actor : actors_) {
            const auto pose_on = [&](std::size_t model) {
                return actor.playback == actor.as_made ? nullptr : own_pose(model, actor.playback);
            };
            const auto* pose = pose_on(props_[actor.monster].model);
            props_[actor.monster].pose = pose;
            props_in_the_viewers_light_[actor.monster].pose = pose;
            for (const auto piece : actor.pieces) {
                pieces_[piece].pose = pose_on(pieces_[piece].model);
            }
        }
        for (auto& operable : operable_) {
            if (!operable.operated) {
                continue;
            }
            const auto model = props_[operable.prop].model;
            const auto& animations = animations_of(model);
            operable.playback.update(seconds_);
            const auto* playing = operable.playback.find(model::Playback::Role::Base);
            // Back in the pose that the model's other props are in.
            if (!operable.on && playing != nullptr && playing->number == animations.first &&
                operable.playback.holds_still(animations)) {
                operable.operated = false;
                props_[operable.prop].pose = nullptr;
                props_in_the_viewers_light_[operable.prop].pose = nullptr;
                continue;
            }
            const auto* pose = own_pose(model, operable.playback);
            props_[operable.prop].pose = pose;
            props_in_the_viewers_light_[operable.prop].pose = pose;
        }
        std::erase_if(own_poses_, [](const auto& own) { return !own->used; });
    }

    void place_models() {
        placements_.clear();
        model_transforms_.clear();
        if (level_.doors.empty()) {
            return;
        }
        placements_ = level::placements(level_.solids, level_.doors, door_positions_);
        for (const auto& placement : placements_) {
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
    const LevelLibrary& library_;
    const ModelLibrary* models_;
    const LevelOptions& options_;
    Lens lens_;
    Level level_;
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
    std::vector<Operable> operable_;
    std::vector<std::unique_ptr<OwnPose>> own_poses_;
    std::vector<Actor> actors_;
    // Those of the level on show, for the monsters.
    std::optional<level::Paths> paths_;
    std::minstd_rand acting_;
    // The monsters whose bodies get texture swaps from what they wear: by the index of each in
    // `props_`, the renderer's index of its body without the swaps.
    std::unordered_map<std::size_t, std::size_t> bare_bodies_;
    std::vector<render::ModelRenderer::Instance> held_;
    std::vector<render::Light> prop_lights_;
    // Every light of the level and of what its props carry.
    std::vector<level::PointLight> lights_;
    // On the objects: the party's and those of the effects.
    std::vector<level::PointLight> lights_of_the_frame_;
    // What each of `props_` has of those lights.
    std::vector<level::ObjectLighting> lightings_;
    struct LitProp {
        std::optional<level::BoundingSphere> sphere;
        data::LightFactors factors;
    };
    level::ObjectLighting level_lights_on(const LitProp& prop) const {
        return prop.sphere ? level::lighting_of(lights_, level_.solids, prop.sphere->centre, prop.sphere->radius,
                                                prop.factors, placements_)
                           : level::ObjectLighting{};
    }

    // One for each of `props_`.
    std::vector<LitProp> lit_props_;
    // One for each of the level's doors.
    std::vector<float> door_positions_;
    bool doors_open_ = false;
    bool doors_moving_ = false;
    // One for each of the level's models, or none in a level without doors.
    std::vector<level::ModelPlacement> placements_;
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

std::optional<ModelLibrary> models_for(const LevelOptions& options) {
    return options.props ? std::optional<ModelLibrary>(std::in_place, options.game_dir, options.import_dir) : std::nullopt;
}

// To be asked once the models are: making their library imports what the table is read from.
std::optional<data::SegmentTable> segments_for(const LevelOptions& options) {
    if (!options.props) {
        return std::nullopt;
    }
    return data::SegmentTable::parse(formats::read_file(options.import_dir / data::SegmentTable::file_name));
}

LevelTables tables_of(const std::optional<ModelLibrary>& models) {
    return models ? LevelTables{&models->models(), &models->bodies(), &models->items(), &models->item_models(),
                                &models->attachments(), &models->body_textures()}
                  : LevelTables{};
}

std::size_t first_level(const LevelLibrary& library, const LevelOptions& options) {
    if (library.names().empty()) {
        throw std::runtime_error("no levels in " + formats::text_of(options.game_dir));
    }
    return options.level.empty() ? 0 : library.find(options.level);
}

} // namespace

int shoot_level(const LevelOptions& options) {
    const auto models = models_for(options);
    const auto segments = segments_for(options);
    const LevelLibrary library(options.game_dir, tables_of(models), segments ? &*segments : nullptr);
    const auto index = first_level(library, options);
    const render::Device device(options.device);
    render::OffscreenTarget target(device, options.size);
    render::LevelRenderer renderer(device, target.render_pass());
    render::ModelRenderer prop_renderer(device, target.render_pass());
    apply(options, renderer);
    SkyView sky(device, target.render_pass(), options.game_dir, library.steam_release());
    render::BillboardRenderer billboards(device, target.render_pass());
    render::ModelRenderer effect_models(device, target.render_pass());
    Stage stage(renderer, prop_renderer, sky, billboards, effect_models, library, models ? &*models : nullptr, options);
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
    const auto models = models_for(options);
    const auto segments = segments_for(options);
    const LevelLibrary library(options.game_dir, tables_of(models), segments ? &*segments : nullptr);
    const auto index = first_level(library, options);
    const Sdl sdl;
    const Window window(options.size);
    const render::Device device(for_window(options.device, window));
    std::cout << "drawing with " << device.name() << std::endl;
    render::WindowTarget target(device, window.pixels());
    render::LevelRenderer renderer(device, target.render_pass());
    render::ModelRenderer prop_renderer(device, target.render_pass());
    apply(options, renderer);
    SkyView sky(device, target.render_pass(), options.game_dir, library.steam_release());
    render::BillboardRenderer billboards(device, target.render_pass());
    render::ModelRenderer effect_models(device, target.render_pass());
    Stage stage(renderer, prop_renderer, sky, billboards, effect_models, library, models ? &*models : nullptr, options);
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
                    stage.operate_prop_ahead();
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
