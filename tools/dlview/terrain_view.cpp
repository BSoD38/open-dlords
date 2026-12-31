#include "terrain_view.h"

#include "aim.h"
#include "fly.h"
#include "launch.h"
#include "report.h"
#include "timing.h"
#include "window.h"

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/data/segment_table.h"
#include "engine/formats/io.h"
#include "engine/formats/image.h"
#include "engine/formats/terrain.h"
#include "engine/simulation/actor.h"
#include "engine/platform/window.h"
#include "engine/render/model_renderer.h"
#include "engine/render/targets.h"
#include "engine/scene/overworld_scene.h"
#include "engine/sky/sky_models.h"
#include "engine/terrain/day.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace odl;
using formats::Terrain;

namespace {

// The camera height above the ground, equal to a level camera's height above the floor at a waypoint. The camera
// represents a party member whose feet are this far below it.
constexpr double camera_height_over_ground = 144.0 * 16.0;
constexpr float nearest = 32.0F;
constexpr std::size_t blocks_taken_a_frame = 4;
constexpr double min_view_distance = 8.0 * Terrain::cell_size;
constexpr double max_view_distance = 4096.0 * Terrain::cell_size;

// Data read from the game.
struct Game {
    explicit Game(const TerrainOptions& options)
        : install(options.game_dir, report), tables(assets::Tables::read(install, options.import_dir)) {
        try {
            models.emplace(install, tables);
        } catch (const std::exception& error) {
            report(std::string("no models, ") + error.what());
        }
    }

    assets::Install install;
    assets::Tables tables;
    std::optional<assets::ModelLibrary> models;
};

// The overworld on show and the camera over it.
class Stage {
public:
    Stage(const render::Device& device, VkRenderPass render_pass, const Game& game, const TerrainOptions& options)
        : scene(device, render_pass, game.install, game.tables, game.models ? &*game.models : nullptr, options.props),
          party_light_shown(options.party_light), noticed(options.noticed),
          steam_version_(game.install.is_steam_version()), lens_(steam_version_, options.field_of_view),
          emit_(options.emit), attachments_(game.tables.attachments) {
        scene.placed_shown = options.placed;
        scene.cover_shown = options.cover;
        scene.monsters_shown = options.monsters;
        scene.gear_shown = options.gear;
        scene.items_shown = options.items;
        scene.water_shown = options.water;
        scene.fog_shown = options.fog;
        scene.sky_shown = options.sky;
        scene.textured = options.textured;
        scene.lit = options.lit;
        scene.roads = options.roads;
        scene.hour = std::clamp(options.hour, 0.0F, 24.0F);
        if (steam_version_) {
            scene.weather = std::min(options.weather, sky::weather_count - 1);
        }
        if (options.view_distance) {
            scene.view_distance = double{*options.view_distance} * Terrain::cell_size;
        }
        const auto& segment = game.tables.segments.segment(scene::OverworldScene::segment);
        for (const auto& entry : segment.entries) {
            arrivals_.push_back(entry.arrival);
        }
        if (arrivals_.empty() && segment.arrival) {
            arrivals_.push_back(*segment.arrival);
        }
        if (options.arrival) {
            const auto found = std::ranges::find(segment.entries, *options.arrival, &data::SegmentEntry::number);
            if (found == segment.entries.end()) {
                throw std::runtime_error("the overworld has no arrival " + std::to_string(*options.arrival));
            }
            move_camera_to(static_cast<std::size_t>(found - segment.entries.begin()));
        } else {
            move_camera_to(0);
        }
        if (options.position) {
            camera_position = *options.position;
            look = {};
        }
        look.yaw = options.yaw.value_or(look.yaw);
        look.pitch = options.pitch.value_or(look.pitch);
        start_camera_position_ = camera_position;
        start_look_ = look;
        if (options.launch) {
            launch(*options.launch);
        }
        emit();
    }

    void emit() {
        if (emit_) {
            ::emit(scene.effects(), *emit_, eye(), ahead(), scene.obstacle());
        }
    }

    // Speaks to the nearest character that the camera looks at, which hears it only if near enough.
    void speak() {
        auto* simulation = scene.simulation();
        if (simulation == nullptr || !scene.monsters_shown) {
            return;
        }
        if (const auto aimed =
                aimed_at(simulation->actors(), eye(), ahead(), std::numeric_limits<float>::infinity())) {
            aimed->actor->life.speak();
        }
    }

    void launch(effects::EffectKind kind) {
        auto* simulation = scene.simulation();
        const auto on = simulation != nullptr && scene.monsters_shown
                            ? creature_ahead(simulation->actors(), eye(), ahead(), attachments_)
                            : std::nullopt;
        ::launch(scene.effects(), kind, eye(), ahead(), scene.obstacle(), on);
    }

    scene::OverworldScene scene;
    // Only its orientation is used; the camera position is `camera_position`.
    Fly look;
    glm::dvec3 camera_position{0.0};
    bool party_light_shown = true;
    // Whether creatures treat the camera as a party member.
    bool noticed = true;
    // Frame rate for the window title; 0 until measured.
    long frames_a_second = 0;

    void move(glm::vec3 along) {
        look.position = glm::vec3(0.0F);
        look.move(along);
        camera_position += glm::dvec3(look.position);
        look.position = glm::vec3(0.0F);
    }

    void back_to_start() {
        camera_position = start_camera_position_;
        look = start_look_;
    }

    // Places the camera at an arrival entry, facing the entry's heading, or over the centre of the overworld when the
    // game has no arrivals.
    void move_camera_to(std::size_t arrival) {
        look = {};
        if (arrivals_.empty()) {
            constexpr double centre = double{Terrain::block_size} * Terrain::blocks_per_side / 2.0;
            camera_position = {centre, scene.land().height_at(centre, centre) + camera_height_over_ground, centre};
            return;
        }
        arrival_ = arrival % arrivals_.size();
        const auto& place = arrivals_[arrival_];
        const double x = place.x;
        const double z = place.z;
        camera_position = {x, scene.land().height_at(x, z) + camera_height_over_ground, z};
        look.yaw = static_cast<float>(place.heading) * 2.0F * std::numbers::pi_v<float> /
                   static_cast<float>(data::SegmentArrival::heading_units_per_turn);
    }

    void step_arrival(bool forwards) {
        const auto count = arrivals_.size();
        if (count != 0) {
            move_camera_to((arrival_ + (forwards ? 1 : count - 1)) % count);
        }
    }

    void step_hour(float hours) { scene.hour = std::fmod(scene.hour + hours + 24.0F, 24.0F); }

    void step_weather(bool forwards) {
        if (steam_version_) {
            scene.weather = (scene.weather + (forwards ? 1 : sky::weather_count - 1)) % sky::weather_count;
        }
    }

    void scale_view_distance(double times) {
        scene.view_distance = std::clamp(scene.view_distance * times, min_view_distance, max_view_distance);
    }

    void load_whole_view() { scene.load_whole_view(camera_position); }
    void stream() { scene.stream(camera_position, blocks_taken_a_frame); }

    render::Colour clear_colour() const {
        return scene::clear_colour(scene.fog_shown ? std::optional(scene.fog(camera_position)) : std::nullopt);
    }

    void draw(VkCommandBuffer commands, VkExtent2D extent) {
        const auto view_projection =
            render::ModelRenderer::perspective(lens_.vertical_field_of_view(platform::aspect(extent)), platform::aspect(extent), nearest,
                                               static_cast<float>(scene.view_distance)) *
            glm::lookAtLH(glm::vec3(0.0F), look.ahead(), glm::vec3(0.0F, 1.0F, 0.0F));
        scene.draw(commands, extent, {view_projection, camera_position},
                   party_light_shown ? std::optional(scene::LightBearer{feet(), look.yaw}) : std::nullopt);
    }

    void advance(float seconds) {
        scene.under_water = scene.barriers().under_water(eye());
        scene.advance(seconds, camera_position, noticed ? std::optional(simulation::target_at(feet())) : std::nullopt);
    }

    // For the last drawn frame: how many of the loaded blocks, and of their props, were visible.
    std::string blocks_shown() const {
        const auto& ground = scene.ground();
        const auto& scenery = scene.scenery();
        const auto held = ground.block_count();
        std::string shown = std::to_string(ground.visible_blocks()) + " of " + std::to_string(held) +
                            (held == 1 ? " block" : " blocks") + " visible";
        if (scene.has_scenery() && (scene.props_shown || scene.placed_shown)) {
            shown += ", " + std::to_string(scenery.visible_props()) + " of " +
                     std::to_string(scenery.prop_count()) + " props";
        }
        const auto among = [&](std::size_t visible, std::size_t held_now, const char* what) {
            if (scene.has_scenery() && held_now != 0) {
                shown += ", " + std::to_string(visible) + " of " + std::to_string(held_now) + " " + what;
            }
        };
        among(scenery.visible_monsters(), scenery.monster_count(), "monsters");
        among(scenery.visible_items(), scenery.item_count(), "items");
        if (scene.has_scenery() && scene.cover_shown && scenery.sprite_count() != 0) {
            shown += ", " + std::to_string(scenery.visible_sprites()) + " of " +
                     std::to_string(scenery.sprite_count()) + " sprites";
        }
        return shown;
    }

    std::string title() const {
        const auto rounded = [](double number) { return std::to_string(std::llround(number)); };
        const auto minutes = std::lround(scene.hour * 60.0F) % (24 * 60);
        std::string shown;
        if (!scene.lit) {
            shown += ", unlit";
        } else if (!scene.textured) {
            shown += ", light alone";
        }
        if (!scene.roads) {
            shown += ", no roads";
        }
        if (scene.has_water() && !scene.water_shown) {
            shown += ", water hidden";
        }
        if (scene.has_scenery() && !scene.props_shown) {
            shown += ", scenery's props hidden";
        }
        if (scene.has_scenery() && !scene.cover_shown) {
            shown += ", ground cover hidden";
        }
        if (scene.has_scenery() && !scene.placed_shown) {
            shown += ", placed props hidden";
        }
        if (scene.has_scenery() && !scene.monsters_shown) {
            shown += ", monsters hidden";
        } else if (scene.has_scenery() && !scene.gear_shown) {
            shown += ", monsters without their gear";
        }
        if (scene.has_scenery() && !scene.items_shown) {
            shown += ", items hidden";
        }
        if (!party_light_shown) {
            shown += ", no party light";
        }
        if (const auto alive = scene.effects().alive(); alive != 0) {
            shown += ", " + std::to_string(alive) + (alive == 1 ? " effect" : " effects") + " alight";
        }
        if (const auto particles = scene.effects().particles(); particles != 0) {
            shown += ", " + std::to_string(particles) + (particles == 1 ? " particle" : " particles");
        }
        if (const auto* simulation = scene.simulation();
            scene.monsters_shown && simulation != nullptr && !simulation->actors().empty()) {
            const auto after_you = std::ranges::count_if(simulation->actors(), [](const simulation::Actor& actor) {
                return actor.life.behaviour().has_target;
            });
            shown += !noticed ? ", unnoticed"
                     : after_you != 0
                         ? ", " + std::to_string(after_you) + (after_you == 1 ? " has" : " have") + " noticed you"
                         : "";
        }
        if (!scene.fog_shown) {
            shown += ", no fog";
        }
        if (!scene.sky_shown) {
            shown += ", sky hidden";
        }
        if (steam_version_) {
            shown += ", weather " + std::to_string(scene.weather);
        }
        if (terrain::under_red_sky(camera_position.x, camera_position.z)) {
            shown += ", under the red sky";
        }
        const auto two_digits = [](long number) { return (number < 10 ? "0" : "") + std::to_string(number); };
        const std::string rate =
            frames_a_second == 0 ? "" : ", " + std::to_string(frames_a_second) + " frames a second";
        return "overworld, " + blocks_shown() + ", view distance " + rounded(scene.view_distance / Terrain::cell_size) +
               " cells, " + two_digits(minutes / 60) + ":" + two_digits(minutes % 60) + shown + ", at " +
               rounded(camera_position.x) + "," + rounded(camera_position.y) + "," + rounded(camera_position.z) + rate +
               " - dlview";
    }

private:
    formats::Vec3 eye() const {
        return {static_cast<float>(camera_position.x), static_cast<float>(camera_position.y),
                static_cast<float>(camera_position.z)};
    }
    formats::Vec3 feet() const {
        return {static_cast<float>(camera_position.x),
                static_cast<float>(camera_position.y - camera_height_over_ground),
                static_cast<float>(camera_position.z)};
    }
    formats::Vec3 ahead() const {
        const auto ahead = look.ahead();
        return {ahead.x, ahead.y, ahead.z};
    }

    const bool steam_version_;
    const Lens lens_;
    const std::optional<std::size_t> emit_;
    const data::AttachmentTable& attachments_;
    std::vector<data::SegmentArrival> arrivals_;
    std::size_t arrival_ = 0;
    glm::dvec3 start_camera_position_{0.0};
    Fly start_look_;
};

} // namespace

int shoot_terrain(const TerrainOptions& options) {
    const Game game(options);
    const render::Device device(options.device);
    render::OffscreenTarget target(device, options.size);
    Stage stage(device, target.render_pass(), game, options);
    stage.load_whole_view();
    const auto& left_out = stage.scene.left_out();
    const auto report_left_out = [](std::size_t number, const char* what) {
        if (number != 0) {
            report(std::to_string(number) + ' ' + what);
        }
    };
    report_left_out(left_out.props, "props left out, they cannot be made");
    report_left_out(left_out.monsters, "monsters left out, they cannot be made");
    report_left_out(left_out.pieces, "pieces of what the monsters wear left out: a body without the bone, or a model "
                                     "that cannot be shown");
    report_left_out(left_out.items, "items left out, they cannot be made");
    report_left_out(left_out.sprites, "sprites of the ground cover left out");
    stage.advance(options.seconds);
    const auto image = target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); }, stage.clear_colour());
    formats::write_file(*options.shot, formats::encode_png(image));
    std::cout << "wrote " << formats::text_of(*options.shot) << " with " << device.name() << '\n';
    if (options.frames) {
        std::cout << "drawing " << stage.blocks_shown() << '\n';
        time_frames(
            target, *options.frames, [&](float seconds) { stage.advance(seconds); },
            [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); }, stage.clear_colour());
    }
    return finish(device);
}

int show_terrain(const TerrainOptions& options) {
    constexpr double view_distance_step = 1.25;
    constexpr double seconds_per_count = 0.5;

    const Game game(options);
    const platform::Sdl sdl;
    const platform::Window window("dlview", options.size);
    const render::Device device(platform::for_window(options.device, window));
    std::cout << "drawing with " << device.name() << std::endl;
    render::WindowTarget target(device, window.pixels(), options.vsync);
    Stage stage(device, target.render_pass(), game, options);
    stage.load_whole_view();

    FlyingInput input(6400.0F);
    std::string title;
    std::uint64_t shown = 0;
    std::uint64_t counted_from_frame = 0;
    const Uint64 start = SDL_GetTicksNS();
    Uint64 counted_from = start;
    Uint64 last = start;
    for (bool running = true; running;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            input.handle(event, stage.look);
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
                    stage.step_hour(1.0F);
                    break;
                case SDLK_PAGEUP:
                    stage.step_hour(-1.0F);
                    break;
                case SDLK_N:
                    stage.step_arrival(true);
                    break;
                case SDLK_P:
                    stage.step_arrival(false);
                    break;
                case SDLK_R:
                    stage.back_to_start();
                    break;
                case SDLK_L:
                    show_next_part(stage.scene);
                    break;
                case SDLK_K:
                    stage.scene.roads = !stage.scene.roads;
                    break;
                case SDLK_0:
                    stage.noticed = !stage.noticed;
                    break;
                case SDLK_H:
                    stage.scene.water_shown = !stage.scene.water_shown;
                    break;
                case SDLK_T:
                    stage.party_light_shown = !stage.party_light_shown;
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
                case SDLK_O:
                    stage.scene.props_shown = !stage.scene.props_shown;
                    break;
                case SDLK_RETURN:
                    stage.speak();
                    break;
                case SDLK_U:
                    stage.scene.cover_shown = !stage.scene.cover_shown;
                    break;
                case SDLK_B:
                    stage.scene.placed_shown = !stage.scene.placed_shown;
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
                case SDLK_V:
                    stage.scale_view_distance(view_distance_step);
                    break;
                case SDLK_C:
                    stage.scale_view_distance(1.0 / view_distance_step);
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
        if (const double counting = static_cast<double>(now - counted_from) * 1e-9; counting >= seconds_per_count) {
            stage.frames_a_second = std::lround(static_cast<double>(shown - counted_from_frame) / counting);
            counted_from = now;
            counted_from_frame = shown;
        }
        stage.move(input.hold(passed, stage.look));

        stage.stream();
        if (auto current = stage.title(); current != title) {
            title = std::move(current);
            SDL_SetWindowTitle(window.handle, title.c_str());
        }
        stage.advance(passed);
        const bool drawn = target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); }, stage.clear_colour());
        if (!drawn) {
            SDL_Delay(20);
        } else if (++shown; options.frames && shown >= *options.frames) {
            running = false;
        }
    }
    device.wait_idle();
    if (!options.vsync && shown != 0) {
        const double seconds = static_cast<double>(SDL_GetTicksNS() - start) * 1e-9;
        std::cout << "showed " << shown << " frames in " << seconds << " s with " << device.name() << ", "
                  << static_cast<double>(shown) / seconds << " a second\n";
    }
    return finish(device);
}
