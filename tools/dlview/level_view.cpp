#include "level_view.h"

#include "aim.h"
#include "fly.h"
#include "launch.h"
#include "report.h"
#include "timing.h"
#include "window.h"

#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/formats/io.h"
#include "engine/formats/image.h"
#include "engine/simulation/active_prop.h"
#include "engine/simulation/actor.h"
#include "engine/level/level_mesh.h"
#include "engine/simulation/acting_creature.h"
#include "engine/level/props.h"
#include "engine/platform/window.h"
#include "engine/render/targets.h"
#include "engine/rules/lock_attempt.h"
#include "engine/scene/level_scene.h"
#include "engine/sky/sky_models.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>

using namespace odl;

namespace {

// Waypoints are 64 level units above the floor, about a third of a door's height.
constexpr float camera_height_over_waypoint = 80.0F;
// The camera represents a player character whose feet are this far below it. When the camera is at a waypoint, this
// puts the player's light at waypoint height.
constexpr float camera_height_over_feet = 64.0F + camera_height_over_waypoint;
// How far ahead of the camera a prop can be operated, in level units.
constexpr float reach = 640.0F;

formats::Vec3 vec3(const glm::vec3& position) { return {position.x, position.y, position.z}; }

formats::Vec3 in_world_units(const formats::Vec3& position) { return position * level::world_units_per_level_unit; }

// Data read from the game.
struct Game {
    explicit Game(const LevelOptions& options)
        : install(options.game_dir, report),
          tables(options.props ? std::optional(assets::Tables::read(install, options.import_dir)) : std::nullopt) {
        if (tables) {
            models.emplace(install, *tables);
        }
    }

    assets::Install install;
    // Tables and models are empty when props are turned off.
    std::optional<assets::Tables> tables;
    std::optional<assets::ModelLibrary> models;
    assets::LevelLibrary levels{install, tables ? &*tables : nullptr};
};

// The level on show and the camera in it.
class Stage {
public:
    Stage(const render::Device& device, VkRenderPass render_pass, const Game& game, const LevelOptions& options)
        : scene(device, render_pass, game.install, game.tables ? &*game.tables : nullptr,
                game.models ? &*game.models : nullptr),
          player_light_shown(options.player_light), noticed(options.noticed), library_(game.levels), options_(options),
          tables_(game.tables ? &*game.tables : nullptr), steam_version_(game.install.is_steam_version()),
          lens_(steam_version_, options.field_of_view) {
        scene.monsters_shown = options.monsters;
        scene.gear_shown = options.gear;
        scene.items_shown = options.items;
        scene.water_shown = options.water;
        scene.fog_shown = options.fog;
        scene.sky_shown = options.sky;
        scene.textured = options.textured;
        scene.lit = options.lit;
        scene.lightmap_offset = options.lightmaps_where_taken ? level::lightmap_correction : 0.0F;
        scene.hour = std::clamp(options.hour, 0.0F, 24.0F);
        if (steam_version_) {
            scene.weather = std::min(options.weather, sky::weather_count - 1);
        }
    }

    scene::LevelScene scene;
    Fly camera;
    bool player_light_shown = true;
    // Whether creatures treat the camera as a player character.
    bool noticed = true;

    void show(std::size_t index, bool where_the_options_say) {
        scene.load(library_.load(index), options_.doors);
        index_ = index;
        if (options_.props_on) {
            operate_every_prop();
        }
        if (where_the_options_say && options_.waypoint && *options_.waypoint >= waypoints().size()) {
            throw std::runtime_error(scene.level().name + " has " + std::to_string(waypoints().size()) +
                                     " waypoints");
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

    // Skips levels that cannot be shown.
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
        if (auto* effects = scene.effects()) {
            const auto ahead = vec3(camera.ahead());
            const auto on = scene.monsters_shown && tables_ != nullptr
                                ? creature_ahead(scene.simulation().actors(), eye(), ahead, tables_->attachments)
                                : std::nullopt;
            ::launch(*effects, kind, eye(), ahead, scene.obstacle(), on);
        }
    }

    void emit() {
        if (auto* effects = scene.effects(); effects != nullptr && options_.emit) {
            ::emit(*effects, *options_.emit, eye(), vec3(camera.ahead()), scene.obstacle());
        }
    }

    void back_to_start() { camera = start_; }

    render::Colour clear_colour() const { return scene::clear_colour(scene.fog_shown ? scene.fog() : std::nullopt); }

    void draw(VkCommandBuffer commands, VkExtent2D extent) {
        scene.draw(commands, extent, {camera.view_projection(lens_, platform::aspect(extent)), camera.position},
                   player_light_shown ? std::optional(scene::LightBearer{feet(), camera.yaw}) : std::nullopt);
    }

    void advance(float seconds) {
        scene.under_water = scene.barriers().under_water(eye());
        scene.advance(seconds, camera.position,
                      noticed ? std::optional(simulation::target_at(in_world_units(feet()))) : std::nullopt);
    }

    void step_weather(bool forwards) {
        if (!steam_version_) {
            return;
        }
        scene.weather = (scene.weather + (forwards ? 1 : sky::weather_count - 1)) % sky::weather_count;
    }

    void open_or_shut_doors() {
        auto& simulation = scene.simulation();
        simulation.open_doors(!simulation.doors().are_open());
    }

    // Uses the nearest usable prop that the camera looks at within reach, or speaks to a character if one is nearer.
    void use_interaction_target() {
        auto& simulation = scene.simulation();
        const auto ahead = vec3(camera.ahead());
        float nearest = reach * level::world_units_per_level_unit;
        std::optional<std::uint32_t> found;
        for (const auto& [object, sphere] : scene.usable_props()) {
            const auto along = meets(eye(), ahead, sphere->centre, sphere->radius);
            if (along && *along < nearest) {
                found = object;
                nearest = *along;
            }
        }
        const auto aimed =
            scene.monsters_shown ? aimed_at(simulation.actors(), eye(), ahead, nearest) : std::nullopt;
        if (aimed) {
            aimed->actor->life.speak();
        } else if (found) {
            // A prop that the scene logic makes nothing of turns on or off here, which the game never does.
            if (!scene.use(*found)) {
                const auto props = simulation.props();
                const auto prop = std::ranges::find(props, *found, [](const auto& each) { return each.prop().object; });
                if (prop != props.end() && prop->can_turn()) {
                    prop->turn(!prop->on(), scene.seconds());
                }
            }
            // The viewer has no screen of a lock or a trap: every attempt succeeds.
            if (const auto attempt = simulation.take_attempt()) {
                simulation.conclude(*attempt, rules::LockAttempt::Outcome::Solved);
            }
        }
    }

    // Turns on every prop that can be turned on, or turns all of them off if none is left to turn on. Unlike using a
    // prop, this triggers nothing.
    void operate_every_prop() {
        const auto props = scene.simulation().props();
        const bool on = std::ranges::any_of(
            props, [](const simulation::ActiveProp& prop) { return prop.can_turn() && !prop.on(); });
        for (auto& prop : props) {
            if (prop.can_turn() && prop.on() != on) {
                prop.turn(on, scene.seconds());
            }
        }
    }

    void move_lightmaps() {
        scene.lightmap_offset = scene.lightmap_offset == 0.0F ? level::lightmap_correction : 0.0F;
    }

    // Places the camera at a waypoint, looking along its first link; at the centre of a level without any.
    void move_camera_to(std::size_t waypoint) {
        camera = {};
        if (waypoints().empty()) {
            if (const auto& models = scene.level().bsp.models; !models.empty()) {
                const auto& walls = models.front();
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
        const auto rounded = [](float number) { return std::to_string(std::lround(number)); };
        const auto& level = scene.level();
        const auto& simulation = scene.simulation();
        const auto* effects = scene.effects();
        std::string shown;
        if (!level.has_lightmaps) {
            shown += ", no lightmaps";
        }
        if (!scene.lit) {
            shown += ", unlit";
        } else if (!scene.textured) {
            shown += ", light alone";
        }
        if (scene.lit && scene.lightmap_offset != 0.0F) {
            shown += ", light where its samples were taken";
        }
        if (effects != nullptr) {
            const auto count = std::to_string(scene.prop_count());
            shown += ", " + (scene.props_shown
                                 ? std::to_string(scene.visible_props()) + " of " + count + " props visible"
                                 : count + " props hidden");
            const auto said = [&](std::size_t number, const char* one, const char* many, bool is_shown) {
                if (number != 0) {
                    shown += ", " + std::to_string(number) + " " + (number == 1 ? one : many) +
                             (is_shown ? "" : " hidden");
                }
            };
            const auto props = simulation.props();
            if (const auto on = std::ranges::count_if(props, &simulation::ActiveProp::on); on != 0) {
                shown += ", " + std::to_string(on) + " of " +
                         std::to_string(std::ranges::count_if(props, &simulation::ActiveProp::can_turn)) + " turned on";
            }
            said(scene.monster_count(), "monster", "monsters", scene.monsters_shown);
            if (scene.monsters_shown && !scene.gear_shown && scene.has_gear()) {
                shown += " without their gear";
            }
            said(scene.item_count(), "item", "items", scene.items_shown);
        }
        if (!level.doors.empty()) {
            const auto& doors = simulation.doors();
            shown += ", " + std::to_string(level.doors.size()) + (level.doors.size() == 1 ? " door" : " doors") +
                     (doors.moving() ? (doors.are_open() ? " opening" : " shutting") : doors.are_open() ? " open" : "");
        }
        if (scene.has_water()) {
            shown += scene.water_shown ? ", water" : ", water hidden";
        }
        if (!player_light_shown) {
            shown += ", no player light";
        }
        if (scene.monsters_shown && !simulation.actors().empty()) {
            const auto after_you = std::ranges::count_if(
                simulation.actors(), [](const simulation::Actor& actor) { return actor.life.behaviour().has_target; });
            shown += !noticed ? ", unnoticed"
                     : after_you != 0
                         ? ", " + std::to_string(after_you) + (after_you == 1 ? " has" : " have") + " noticed you"
                         : "";
        }
        if (const auto alive = effects != nullptr ? effects->alive() : 0; alive != 0) {
            shown += ", " + std::to_string(alive) + (alive == 1 ? " effect" : " effects") + " alight";
        }
        if (const auto particles = effects != nullptr ? effects->particles() : 0; particles != 0) {
            shown += ", " + std::to_string(particles) + (particles == 1 ? " particle" : " particles");
        }
        if (scene.fog() && !scene.fog_shown) {
            shown += ", no fog";
        }
        if (scene.under_the_sky()) {
            shown += scene.sky_shown ? ", under the sky" : ", sky hidden";
            if (steam_version_) {
                shown += ", weather " + std::to_string(scene.weather);
            }
        }
        return level.name + ", " + std::to_string(level.mesh.drawn_faces) + " faces" + shown + ", at " +
               rounded(camera.position.x) + "," + rounded(camera.position.y) + "," + rounded(camera.position.z) +
               " - dlview";
    }

private:
    const std::vector<formats::LevelNavigation::Node>& waypoints() const { return scene.level().navigation.nodes; }

    static std::optional<std::size_t> first_link_of(const formats::LevelNavigation::Node& waypoint) {
        const auto link = std::ranges::find_if(
            waypoint.links, [](std::int16_t to) { return to != formats::LevelNavigation::none; });
        return link != waypoint.links.end() ? std::optional(static_cast<std::size_t>(*link)) : std::nullopt;
    }

    // In some levels, the first waypoints are outside the walls and have no links.
    std::size_t first_linked_waypoint() const {
        for (std::size_t i = 0; i < waypoints().size(); ++i) {
            if (first_link_of(waypoints()[i])) {
                return i;
            }
        }
        return 0;
    }

    // In world units.
    formats::Vec3 eye() const { return in_world_units(vec3(camera.position)); }
    // In level units.
    formats::Vec3 feet() const { return vec3(camera.position - glm::vec3(0.0F, camera_height_over_feet, 0.0F)); }

    const assets::LevelLibrary& library_;
    const LevelOptions& options_;
    const assets::Tables* tables_;
    const bool steam_version_;
    const Lens lens_;
    Fly start_;
    std::size_t index_ = 0;
    std::size_t waypoint_ = 0;
};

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
    Stage stage(device, target.render_pass(), game, options);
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
    const platform::Sdl sdl;
    const platform::Window window("dlview", options.size);
    const render::Device device(platform::for_window(options.device, window));
    std::cout << "drawing with " << device.name() << std::endl;
    render::WindowTarget target(device, window.pixels());
    Stage stage(device, target.render_pass(), game, options);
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
                    show_next_part(stage.scene);
                    break;
                case SDLK_M:
                    stage.move_lightmaps();
                    break;
                case SDLK_O:
                    stage.scene.props_shown = !stage.scene.props_shown;
                    break;
                case SDLK_X:
                    stage.scene.monsters_shown = !stage.scene.monsters_shown;
                    break;
                case SDLK_I:
                    stage.scene.items_shown = !stage.scene.items_shown;
                    break;
                case SDLK_J:
                    stage.scene.gear_shown = !stage.scene.gear_shown;
                    break;
                case SDLK_F:
                    stage.open_or_shut_doors();
                    break;
                case SDLK_U:
                case SDLK_RETURN:
                    stage.use_interaction_target();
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
                    stage.scene.water_shown = !stage.scene.water_shown;
                    break;
                case SDLK_T: stage.player_light_shown = !stage.player_light_shown; break;
                case SDLK_G:
                    stage.scene.fog_shown = !stage.scene.fog_shown;
                    break;
                case SDLK_Y:
                    stage.scene.sky_shown = !stage.scene.sky_shown;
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
