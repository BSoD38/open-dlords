#include "launch.h"
#include "level_view.h"
#include "model_files.h"
#include "orbit.h"
#include "report.h"
#include "terrain_view.h"
#include "timing.h"
#include "window.h"

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/formats/io.h"
#include "engine/formats/image.h"
#include "engine/formats/text.h"
#include "engine/level/creatures.h"
#include "engine/level/gear.h"
#include "engine/model/world_transform.h"
#include "engine/model/playback.h"
#include "engine/platform/window.h"
#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/render/targets.h"
#include "engine/scene/view.h"
#include "engine/simulation/creature_animation.h"
#include "engine/sky/sky_models.h"

#include <SDL3/SDL.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace odl;

namespace {

constexpr float still_frame = 1.0F / 60.0F;
constexpr std::size_t largest_crowd = 10000;
constexpr float longest_seconds = 3600.0F;

struct Options {
    fs::path game_dir;
    std::string model;
    std::string animation;
    std::optional<std::size_t> body_type;
    std::optional<std::uint8_t> style;
    // The looks chosen for a party member with that body type.
    std::optional<data::Look> look;
    std::optional<std::size_t> action;
    std::optional<std::string> level;
    bool overworld = false;
    std::optional<std::uint8_t> arrival;
    std::optional<float> view_distance;
    bool no_roads = false;
    bool no_vsync = false;
    std::optional<glm::vec3> position;
    std::optional<std::size_t> waypoint;
    std::optional<float> yaw;
    std::optional<float> pitch;
    std::optional<double> field_of_view_degrees;
    bool unlit = false;
    bool light_alone = false;
    bool lightmaps_where_taken = false;
    bool no_props = false;
    bool no_monsters = false;
    bool no_gear = false;
    bool no_items = false;
    bool unnoticed = false;
    bool no_cover = false;
    bool no_placed = false;
    std::optional<float> doors;
    bool props_on = false;
    std::optional<effects::EffectKind> launch;
    std::optional<std::size_t> emit;
    bool no_water = false;
    bool no_party_light = false;
    bool no_fog = false;
    bool no_sky = false;
    std::optional<float> hour;
    std::optional<std::size_t> weather;
    fs::path import_dir;
    std::optional<fs::path> shot;
    VkExtent2D size{1280, 720};
    Orbit orbit;
    float seconds = 0;
    std::optional<std::uint64_t> frames;
    std::optional<std::size_t> crowd;
    render::DeviceOptions device;
    bool once = false;
    bool back_to_front = false;
    bool clear_undefined_alpha = false;
    bool list_devices = false;
};

int usage() {
    std::cerr << "usage: dlview <game-dir> [model] [options]\n"
                 "       dlview <game-dir> --level <name> [options]\n"
                 "       dlview <game-dir> --overworld [options]\n\n"
                 "Shows a model of the game the way the game draws it. <model> is the name of a file\n"
                 "in the game's grn_model folder, with or without .gr2; without it the first is shown.\n"
                 "With --level it shows a level instead, its walls and its props, to fly through, and\n"
                 "with --overworld the ground and the water of the land between the levels.\n\n"
                 "  --level <name>        Show the level of that name, as in Inn21.bsp, with or\n"
                 "                        without .bsp\n"
                 "  --waypoint <number>   Start at that waypoint of the level; if not given, at the\n"
                 "                        first that leads to another\n"
                 "  --at <x>,<y>,<z>      Start at that position of the level, in the level's units, or\n"
                 "                        of the overworld, in world units\n"
                 "  --unlit               Show a level's walls without their lightmaps, or the\n"
                 "                        overworld without its shade and the light of the day\n"
                 "  --light-alone         Show a level's lightmaps without the textures, or the\n"
                 "                        overworld's shade and daylight without them\n"
                 "  --light-where-taken   Lay a level's lightmaps where their samples were taken,\n"
                 "                        a quarter of a sample from where the game lays them\n"
                 "  --no-props            Show a level without the props that stand in it, which\n"
                 "                        needs nothing imported from the game's executable, or\n"
                 "                        the overworld with nothing standing on its ground\n"
                 "  --no-monsters         Show a level or the overworld without the monsters and\n"
                 "                        people that are placed there\n"
                 "  --no-gear             Show the monsters without what they wear and hold, their bodies\n"
                 "                        as the models have them\n"
                 "  --no-items            Show a level or the overworld without the items that lie\n"
                 "                        there\n"
                 "  --unnoticed           Have the creatures of a level or the overworld go about as if\n"
                 "                        nobody were there. Otherwise they take the camera for a\n"
                 "                        member of the party\n"
                 "  --no-cover            Show the overworld without the grass, scrub and flowers\n"
                 "                        on its ground\n"
                 "  --no-placed           Show the overworld without what is placed on it by hand:\n"
                 "                        buildings, walls, bridges, signs and furniture\n"
                 "  --doors <0-1>         How far open a level's doors stand: 0 for shut, 1 for open\n"
                 "  --props-on            Turn on the props of a level that can be: chests open,\n"
                 "                        levers go down and crates break as the level is shown\n"
                 "  --launch <effect>     Launch an effect from the camera as a level or the overworld\n"
                 "                        is shown: fire, bolt, shadow, orb or swirl, or the game's\n"
                 "                        number of a kind. With --seconds, it has lived that long. Not\n"
                 "                        with --no-props in a level\n"
                 "  --emit <kind>         Make a particle emitter of a kind of the effect table ahead\n"
                 "                        of the camera as a level or the overworld is shown. Not\n"
                 "                        with --no-props in a level\n"
                 "  --no-water            Show a level or the overworld without its water\n"
                 "  --no-party-light      Show a level or the overworld without the light that a\n"
                 "                        member of the party carries, which the camera carries here\n"
                 "  --no-fog              Show a level or the overworld without its fog\n"
                 "  --no-sky              Show the overworld or a level under the sky without its\n"
                 "                        sky\n"
                 "  --hour <0-24>         The hour that a level under the sky colours its fog by, and\n"
                 "                        that lights the overworld, 12 if not given\n"
                 "  --weather <0-3>       The weather of the Steam release's sky, from fair to\n"
                 "                        overcast; fair if not given\n"
                 "  --fov <degrees>       The vertical field of view of a level or the overworld; if\n"
                 "                        not given, the game's\n"
                 "  --overworld           Show the overworld\n"
                 "  --arrival <number>    Start where the party arrives in the overworld by that\n"
                 "                        entry; if not given, by the first\n"
                 "  --view-distance <cells>\n"
                 "                        How far the overworld's ground is drawn, in its cells of\n"
                 "                        1024 world units; if not given, as far as the game's view.\n"
                 "                        The fog's start and end are scaled with it\n"
                 "  --no-roads            Show the overworld without its roads\n"
                 "  --no-vsync            Show the overworld's frames as fast as they are drawn, not at\n"
                 "                        the display's rate, and report the frame rate on leaving\n"
                 "  --body <number>       Show the model of a creature's body type, by its number in\n"
                 "                        the game's table, with the animations the game plays on it\n"
                 "  --style <0-6>         Give a body type the animations of a way of holding a weapon\n"
                 "  --skin <0-2>          Give a body type that a member of the party can have the skin\n"
                 "                        that the player picks, with the textures of its head\n"
                 "  --hair-style <0-6>    Give it the hair worn that way\n"
                 "  --hair-colour <0-3>   Give it hair of that colour\n"
                 "  --action <number>     Have a body do an action of the game's table\n"
                 "  --shot <out.png>      Render one frame to that file and leave, without a window\n"
                 "  --size <W>x<H>        Size of the window or the image, 1280x720 if not given\n"
                 "  --yaw <degrees>       The camera's angle around the model; in a level, its\n"
                 "                        heading, from the level's Z towards its X\n"
                 "  --pitch <degrees>     Its elevation above the horizon; in a level, how far above\n"
                 "                        the horizon it looks\n"
                 "  --zoom <factor>       Above 1 the camera is nearer\n"
                 "  --animation <file>    Play the animation of another file of grn_model on the model\n"
                 "  --once                Play the animation once and hold its last frame, without looping\n"
                 "  --seconds <s>         With --shot: how long the animation and the scrolling\n"
                 "                        textures have run, and a level's water and props, 3600 at\n"
                 "                        most\n"
                 "  --back-to-front       Sort alpha-blended triangles back to front, not as the game does\n"
                 "  --clear-undefined     Leave out textures whose alpha the game reads from memory\n"
                 "                        that nothing wrote, as it does when that memory is fresh\n"
                 "  --import-dir <dir>    Where the data imported from the game's executable is kept\n"
                 "  --device <name>       Part of the name of the GPU to use\n"
                 "  --devices             List the GPUs and leave\n"
                 "  --validate            Have Vulkan's validation layer check every call\n"
                 "  --frames <n>          Leave after showing n frames; with --shot, go on to draw n\n"
                 "                        frames and say how long one takes\n"
                 "  --crowd <n>           Draw n instances of the model, each at its own time in the\n"
                 "                        animation, to see how drawing many creatures performs\n\n"
                 "In the window: drag to rotate, wheel to zoom, Left and Right for the model before and\n"
                 "after, Page Up and Page Down to go by 25, Up and Down for the animations that go\n"
                 "with the model, O to play them once at a time, B for the next body type made of\n"
                 "the model, S for the next way of holding a weapon, A and Shift+A to have a body do the\n"
                 "next and the previous action of the game's table, D to do it again, F to have it stand\n"
                 "in a fight or at ease, Space to stop time, R to reset the view, L for lighting, T for\n"
                 "the sorting of alpha-blended triangles, U for textures of undefined alpha, Escape to\n"
                 "leave.\n\n"
                 "In a level: the four keys where W, A, S and D are on a QWERTY keyboard to move, those\n"
                 "of Q and E to sink and rise, Shift to hurry, wheel for the speed, drag or the arrows\n"
                 "to look around, N and P for the next and the previous waypoint, Page Up and Page\n"
                 "Down for the level before and after, R to go back to the start, L for the walls lit,\n"
                 "unlit and as light alone, M to move the lightmaps where their samples were taken and\n"
                 "back, O for the props, X for the monsters, J for their gear, I for the items, 0 to\n"
                 "go unnoticed and to be noticed again, F to open and to shut the doors, U or Enter to\n"
                 "use the prop ahead or to speak to the character there, K to turn on and off every\n"
                 "prop that can be, H to hide and to show the water, T for the party's light, 1 to 5 to\n"
                 "launch an effect, 6 for the emitter of --emit again, G for the fog, Y for the sky,\n"
                 "Home and End for the weather before and after, Escape to leave.\n\n"
                 "Over the overworld: the same keys to move and to look around, N and P for the next\n"
                 "and the previous arrival, Page Up and Page Down for the hour before and after, R to\n"
                 "go back to the start, L for the ground lit, unlit and as light alone, K for the\n"
                 "roads, H for the water, O for the scenery's props, U for the ground cover, B for the\n"
                 "placed props, X for the monsters, J for their gear, I for the items, T for the\n"
                 "party's light, 0 to go unnoticed and to be noticed again, Enter to speak to the\n"
                 "character ahead, 1 to 5 to launch an effect, 6 for the emitter of --emit again, G for\n"
                 "the fog, Y for the sky, Home and End for the weather before and after, V and C to\n"
                 "raise and to lower the view distance by a quarter, Escape to leave.\n";
    return 2;
}

template <typename Number>
Number number(std::string_view text, const char* what) {
    const auto value = formats::number_from<Number>(text);
    if (!value) {
        throw std::runtime_error(std::string("not ") + what + ": " + std::string(text));
    }
    return *value;
}

float radians(std::string_view degrees) {
    return number<float>(degrees, "an angle") * std::numbers::pi_v<float> / 180.0F;
}

std::optional<float> field_of_view(const Options& options) {
    if (!options.field_of_view_degrees) {
        return std::nullopt;
    }
    return static_cast<float>(*options.field_of_view_degrees * std::numbers::pi / 180.0);
}

glm::vec3 parse_position(std::string_view text) {
    const auto first = text.find(',');
    const auto second = first == std::string_view::npos ? first : text.find(',', first + 1);
    if (second == std::string_view::npos) {
        throw std::runtime_error("a position is written like 100,64,-250");
    }
    return {number<float>(text.substr(0, first), "a position"),
            number<float>(text.substr(first + 1, second - first - 1), "a position"),
            number<float>(text.substr(second + 1), "a position")};
}

std::optional<Options> parse(const std::vector<std::string_view>& args) {
    Options options;
    std::vector<std::string_view> names;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto arg = args[i];
        const auto value = [&]() {
            if (i + 1 >= args.size()) {
                throw std::runtime_error(std::string(arg) + " needs a value");
            }
            return args[++i];
        };
        if (arg == "--shot") {
            options.shot = fs::path(value());
        } else if (arg == "--size") {
            const auto size = value();
            const auto x = size.find('x');
            if (x == std::string_view::npos) {
                throw std::runtime_error("a size is written like 1280x720");
            }
            options.size = {number<std::uint32_t>(size.substr(0, x), "a width"),
                            number<std::uint32_t>(size.substr(x + 1), "a height")};
            if (options.size.width == 0 || options.size.height == 0 ||
                options.size.width > formats::Image::max_dimension ||
                options.size.height > formats::Image::max_dimension) {
                throw std::runtime_error("a size the viewer cannot draw");
            }
        } else if (arg == "--yaw") {
            options.yaw = options.orbit.yaw = radians(value());
        } else if (arg == "--pitch") {
            options.pitch = options.orbit.pitch = radians(value());
        } else if (arg == "--level") {
            options.level = value();
        } else if (arg == "--overworld") {
            options.overworld = true;
        } else if (arg == "--arrival") {
            options.arrival = number<std::uint8_t>(value(), "an arrival's number");
        } else if (arg == "--view-distance") {
            options.view_distance = number<float>(value(), "a number of cells");
        } else if (arg == "--no-vsync") {
            options.no_vsync = true;
        } else if (arg == "--no-roads") {
            options.no_roads = true;
        } else if (arg == "--waypoint") {
            options.waypoint = number<std::size_t>(value(), "a waypoint's number");
        } else if (arg == "--at") {
            options.position = parse_position(value());
        } else if (arg == "--unlit") {
            options.unlit = true;
        } else if (arg == "--light-alone") {
            options.light_alone = true;
        } else if (arg == "--light-where-taken") {
            options.lightmaps_where_taken = true;
        } else if (arg == "--no-props") {
            options.no_props = true;
        } else if (arg == "--no-monsters") {
            options.no_monsters = true;
        } else if (arg == "--unnoticed") {
            options.unnoticed = true;
        } else if (arg == "--no-gear") {
            options.no_gear = true;
        } else if (arg == "--no-items") {
            options.no_items = true;
        } else if (arg == "--no-cover") {
            options.no_cover = true;
        } else if (arg == "--no-placed") {
            options.no_placed = true;
        } else if (arg == "--doors") {
            options.doors = number<float>(value(), "how far open the doors stand");
        } else if (arg == "--props-on") {
            options.props_on = true;
        } else if (arg == "--launch") {
            const auto name = value();
            options.launch = launch_named(name);
            if (!options.launch) {
                throw std::runtime_error("there is no effect to launch called " + std::string(name));
            }
        } else if (arg == "--emit") {
            options.emit = number<std::size_t>(value(), "a kind of emitter");
        } else if (arg == "--no-water") {
            options.no_water = true;
        } else if (arg == "--no-party-light") {
            options.no_party_light = true;
        } else if (arg == "--no-fog") {
            options.no_fog = true;
        } else if (arg == "--no-sky") {
            options.no_sky = true;
        } else if (arg == "--hour") {
            options.hour = number<float>(value(), "an hour");
        } else if (arg == "--weather") {
            options.weather = number<std::size_t>(value(), "a weather");
        } else if (arg == "--fov") {
            options.field_of_view_degrees = number<double>(value(), "a field of view");
        } else if (arg == "--zoom") {
            options.orbit.zoom = number<float>(value(), "a factor");
        } else if (arg == "--animation") {
            options.animation = value();
        } else if (arg == "--body") {
            options.body_type = number<std::size_t>(value(), "a body type's number");
        } else if (arg == "--style") {
            options.style = number<std::uint8_t>(value(), "a style's number");
        } else if (arg == "--skin" || arg == "--hair-style" || arg == "--hair-colour") {
            auto& look = options.look.emplace(options.look.value_or(data::Look{}));
            (arg == "--skin" ? look.skin : arg == "--hair-style" ? look.hair_style : look.hair_colour) =
                number<std::uint8_t>(value(), "a number of the look");
        } else if (arg == "--action") {
            options.action = number<std::size_t>(value(), "an action's number");
        } else if (arg == "--seconds") {
            options.seconds = number<float>(value(), "a time");
        } else if (arg == "--once") {
            options.once = true;
        } else if (arg == "--back-to-front") {
            options.back_to_front = true;
        } else if (arg == "--clear-undefined") {
            options.clear_undefined_alpha = true;
        } else if (arg == "--import-dir") {
            options.import_dir = fs::path(value());
        } else if (arg == "--device") {
            options.device.device_name = value();
        } else if (arg == "--devices") {
            options.list_devices = true;
        } else if (arg == "--validate") {
            options.device.validate = true;
        } else if (arg == "--frames") {
            options.frames = number<std::uint64_t>(value(), "a number of frames");
        } else if (arg == "--crowd") {
            options.crowd = number<std::size_t>(value(), "a number of models");
        } else if (arg.starts_with("--")) {
            return std::nullopt;
        } else {
            names.push_back(arg);
        }
    }
    if (options.list_devices) {
        return options;
    }
    const bool names_a_model_twice = names.size() == 2 && options.body_type;
    const bool names_a_model = names.size() == 2 || options.body_type;
    const bool flying = options.level || options.overworld;
    const bool for_a_level_only =
        options.waypoint || options.lightmaps_where_taken || options.doors || options.props_on;
    const bool for_the_overworld_only =
        options.arrival || options.view_distance || options.no_roads || options.no_vsync || options.no_cover ||
        options.no_placed;
    const bool for_a_flight_only = options.position || options.unlit || options.light_alone || options.no_water ||
                                   options.no_party_light || options.launch || options.emit ||
                                   options.no_fog || options.no_sky || options.hour || options.weather ||
                                   options.no_props ||
                                   options.no_monsters || options.no_gear || options.no_items ||
                                   options.unnoticed ||
                                   options.field_of_view_degrees;
    const bool not_for_what_is_shown = (options.level && options.overworld) || (flying && names_a_model) ||
                                       (!options.level && for_a_level_only) ||
                                       (!options.overworld && for_the_overworld_only) ||
                                       (!flying && for_a_flight_only) || (flying && options.crowd) ||
                                       (flying && options.look) || (options.look && !options.look->valid()) ||
                                       (options.arrival && options.position) || (options.no_vsync && options.shot);
    const bool bad_view_distance = options.view_distance &&
        !(*options.view_distance > 0.0F && *options.view_distance <= 4096.0F);
    const bool doors_too_far = options.doors && !(*options.doors >= 0.0F && *options.doors <= 1.0F);
    const bool no_such_hour = (options.hour && !(*options.hour >= 0.0F && *options.hour <= 24.0F)) ||
                              (options.weather && *options.weather >= sky::weather_count);
    const bool no_such_field_of_view =
        options.field_of_view_degrees &&
        !(*options.field_of_view_degrees >= 1.0 && *options.field_of_view_degrees <= 179.0);
    if (names.empty() || names.size() > 2 || names_a_model_twice || options.orbit.zoom <= 0.0F ||
        !(options.seconds >= 0.0F && options.seconds <= longest_seconds) ||
        (options.style && *options.style >= data::BodyTable::style_count) ||
        not_for_what_is_shown || (options.unlit && options.light_alone) || doors_too_far || no_such_hour ||
        no_such_field_of_view ||
        bad_view_distance || (options.crowd && (*options.crowd == 0 || *options.crowd > largest_crowd))) {
        return std::nullopt;
    }
    if (options.level && options.no_props && (options.launch || options.emit)) {
        throw std::runtime_error(
            "--launch and --emit need the import, which a level shown with --no-props does without");
    }
    options.game_dir = fs::path(names[0]);
    options.model = names.size() == 2 ? std::string(names[1]) : std::string();
    if (options.import_dir.empty() && !(options.level && options.no_props)) {
        options.import_dir = platform::default_import_dir(assets::Install(options.game_dir, report).is_steam_version());
    }
    return options;
}

struct Models {
    explicit Models(const Options& options)
        : install(options.game_dir, report), tables(assets::Tables::read(install, options.import_dir)) {}

    assets::Install install;
    assets::Tables tables;
    assets::ModelLibrary library{install, tables};
    ModelFiles files{install, tables, library};
};

// The model on show and the animation that plays on it.
class Stage {
public:
    // Draws `crowd` instances of every model.
    Stage(render::ModelRenderer& renderer, Orbit& orbit, const Models& models, std::size_t crowd,
          std::optional<data::Look> look = {})
        : renderer_(renderer), orbit_(orbit), files_(models.files), tables_(models.tables), library_(models.library),
          crowd_(crowd), look_(look), poses_(crowd > 1 ? crowd : 0) {}

    std::size_t index() const { return index_; }
    float seconds = 0;
    // Not reset when an animation restarts, so that the wind in the leaves continues.
    double wind_seconds = 0;
    // True: an animation plays once and holds its first and last frames. False: it loops forever, as the game plays
    // the animation of a newly created model.
    bool once = false;

    // Loads a model and prints what it holds; a file that cannot be read shows nothing. If `direction` is not 0,
    // skips files with nothing to draw, stepping forward (positive) or backward (negative). A model that body types use
    // is shown as `body_type`, or as the first of those body types.
    void show(std::size_t wanted, int direction, std::optional<std::size_t> body_type = {}) {
        const std::size_t count = files_.files().size();
        model::Drawable drawable;
        std::string description;
        for (std::size_t tried = 1;; ++tried) {
            drawable = {};
            try {
                drawable = files_.load(wanted);
                description = describe(drawable);
            } catch (const std::exception& error) {
                description = std::string("cannot be shown: ") + error.what() + '\n';
            }
            if (direction == 0 || !drawable.meshes.empty() || tried >= count) {
                break;
            }
            wanted = (wanted + (direction > 0 ? 1 : count - 1)) % count;
        }
        index_ = wanted;
        std::cout << formats::text_of(files_.files()[index_].filename()) << " (" << index_ + 1 << " of " << count
                  << "): " << description;
        body_types_ = files_.body_types_of(index_);
        const auto found =
            body_type ? std::find(body_types_.begin(), body_types_.end(), *body_type) : body_types_.begin();
        const auto shown = found == body_types_.end() ? 0 : static_cast<std::size_t>(found - body_types_.begin());
        const bool has_looks =
            look_ && !body_types_.empty() && !drawable.models.empty() && give_looks(drawable, body_types_[shown]);
        renderer_.load(std::move(drawable));
        hair_.reset();
        if (has_looks) {
            wear_hair(body_types_[shown]);
        }
        take_body_type(shown);
        orbit_.frame(renderer_.drawable(), pose(0));
        place_in_grid();
    }

    // A look applies to one body type, so with a look the model is reloaded.
    void next_body_type() {
        if (body_types_.size() > 1 && look_) {
            show(index_, 0, body_types_[(body_type_ + 1) % body_types_.size()]);
        } else if (body_types_.size() > 1) {
            take_body_type((body_type_ + 1) % body_types_.size());
        }
    }

    void hold(std::optional<std::uint8_t> style) {
        if (body_types_.empty()) {
            return;
        }
        style_ = style;
        list_animations(style ? armed_stance : 0);
    }

    // Cycles through no style and then each style.
    void next_style() {
        const std::size_t next = style_ ? *style_ + 1U : 0;
        hold(next < data::BodyTable::style_count ? std::optional(static_cast<std::uint8_t>(next)) : std::nullopt);
    }

    void play_file(const fs::path& file) {
        auto found = std::find_if(others_.entries.begin(), others_.entries.end(),
                                  [&](const ModelFiles::Animations::Entry& entry) { return entry.file == file; });
        if (found == others_.entries.end()) {
            found = others_.entries.insert(others_.entries.begin(), {file, std::nullopt});
        }
        play(static_cast<std::size_t>(found - others_.entries.begin()) + 1);
    }

    void play_next(bool forwards) {
        const std::size_t choices = others_.entries.size() + 1;
        play((playing_ + (forwards ? 1 : choices - 1)) % choices);
    }

    void toggle_once() {
        once = !once;
        if (!action_) {
            seconds = 0;
            update_poses();
        }
    }

    // Makes the body perform an action from the game's action table. Returns false when the body cannot do that
    // action.
    bool act(std::size_t action) {
        if (!can_do(action)) {
            return false;
        }
        if (!action_) {
            seconds = 0;
            playback_.stop();
            playback_.play(body_animations(), performer().stance, seconds);
        }
        action_ = action;
        playback_.let_go(seconds, simulation::ease_of_letting_go);
        simulation::act(playback_, body_animations(), tables_.actions, action, performer(), seconds,
                        std::uniform_real_distribution<float>()(random_));
        report_action();
        update_poses();
        return true;
    }

    void act_again() { act(action_.value_or(level::creature_action::stand)); }

    void act_next(bool forwards) {
        const std::size_t count = tables_.actions.actions.size();
        auto action = action_.value_or(level::creature_action::stand);
        for (std::size_t tried = 0; tried < count; ++tried) {
            action = (action + (forwards ? 1 : count - 1)) % count;
            if (act(action)) {
                return;
            }
        }
    }

    void toggle_fight() {
        fighting_ = !fighting_;
        act(level::creature_action::stand);
    }

    void update_poses() {
        if (action_) {
            simulation::update(playback_, body_animations(), tables_.actions, performer(), seconds);
        }
        const bool hair_in_place = hair_ && !hair_->bone;
        if (poses_.empty()) {
            renderer_.set_pose(pose(0));
            if (hair_in_place) {
                renderer_.set_pose(hair_pose(0), hair_->model);
            }
        }
        for (std::size_t i = 0; i < poses_.size(); ++i) {
            poses_[i] = pose(i);
            if (hair_in_place) {
                hair_->poses[i] = hair_pose(i);
            }
        }
    }

    void draw(VkCommandBuffer commands, VkExtent2D extent) const {
        auto view = orbit_.view(platform::aspect(extent));
        view.leaves = model::leaf_sway_at(wind_seconds);
        auto drawn = instances_;
        for (std::size_t i = 0; hair_ && i < instances_.size(); ++i) {
            if (hair_->bone) {
                drawn.push_back(renderer_.attached(instances_[i], hair_->model, *hair_->bone, hair_->scale));
            } else {
                drawn.push_back(instances_[i]);
                drawn.back().model = hair_->model;
                drawn.back().pose = hair_->poses.empty() ? nullptr : &hair_->poses[i];
            }
        }
        renderer_.draw(commands, extent, view, drawn);
    }

    void advance(float passed) {
        wind_seconds += passed;
        seconds += passed;
        const auto* playing = animation();
        if (once && !action_ && playing != nullptr && seconds > playing->duration + rest_at_end) {
            seconds = 0;
        }
        update_poses();
    }

    std::string title() const {
        auto title = formats::text_of(files_.files()[index_].filename()) + " (" + std::to_string(index_ + 1) +
                     " of " + std::to_string(files_.files().size()) + ")";
        if (!body_types_.empty()) {
            title += ", body type " + std::to_string(body_types_[body_type_]);
            title += style_ ? " in style " + std::to_string(*style_) : "";
        }
        if (action_) {
            title += " doing action " + std::to_string(*action_) + (fighting_ ? " in a fight" : "");
        } else if (playing_ != 0) {
            title += " playing " + name(others_.entries[playing_ - 1]);
        }
        if (once && !action_) {
            title += ", once at a time";
        }
        return title + " - dlview";
    }

private:
    // How long an animation played once stays at its end before the viewer starts it again.
    static constexpr float rest_at_end = 1.0F;
    // The animation number of a body type's armed stance. Each weapon style has its own animation for it.
    static constexpr std::uint8_t armed_stance = simulation::creature_stance::fighting;

    static std::string name(const ModelFiles::Animations::Entry& entry) {
        return (entry.number ? std::to_string(*entry.number) + " " : "") + formats::text_of(entry.file.filename());
    }

    // The hair that the look gives the body, as the game attaches it: at the bone of its socket,
    // or on a skeleton of its own that takes the body's pose.
    struct Hair {
        std::size_t model = 0;
        std::optional<std::size_t> bone;
        float scale = 1.0F;
        std::optional<model::Animation> other;
        std::optional<model::AnimationSet> set;
        std::vector<model::Pose> poses;
    };

    // Returns false for a body type that no party member can have.
    bool give_looks(model::Drawable& drawable, std::size_t body_type) const {
        const auto swaps = level::texture_swaps_of_member(static_cast<std::int32_t>(body_type), *look_, {},
                                                          tables_.body_textures);
        std::cout << "  body type " << body_type;
        if (swaps.empty()) {
            std::cout << " is not one that a member of the party has: it keeps its looks\n";
            return false;
        }
        std::cout << " with skin " << int{look_->skin} << ", hair style " << int{look_->hair_style}
                  << " and hair colour " << int{look_->hair_colour} << ": "
                  << library_.dress_member(drawable, swaps) << " textures replaced\n";
        return true;
    }

    void wear_hair(std::size_t body_type) {
        const auto worn = level::hair_of(static_cast<std::int32_t>(body_type), *look_, 0, tables_.gear());
        if (!worn) {
            std::cout << "  no hair\n";
            return;
        }
        std::cout << "  hair: item " << worn->item << ", model " << worn->model << '\n';
        try {
            Hair hair;
            std::optional<model::Drawable> drawable;
            if (worn->socket) {
                hair.bone = renderer_.drawable().bone_of(tables_.attachments.sockets[*worn->socket]);
                hair.scale = model::size_against_body(tables_.item_models.find(worn->model)->scale,
                                                      tables_.bodies.body_type(body_type).model.scale);
                drawable = hair.bone ? library_.load_item_model(worn->model) : std::nullopt;
            } else {
                drawable = library_.load_worn(worn->model, body_type);
                hair.poses.resize(poses_.size());
            }
            if (!drawable || drawable->models.empty()) {
                std::cout << "  the hair cannot be shown\n";
                return;
            }
            hair.model = renderer_.add(std::move(*drawable));
            hair_ = std::move(hair);
        } catch (const std::exception& error) {
            std::cout << "  the hair cannot be shown: " << error.what() << '\n';
        }
    }

    void take_body_type(std::size_t index) {
        body_type_ = index;
        style_ = body_types_.empty() ? std::nullopt : tables_.bodies.body_type(body_types_[index]).style;
        list_animations(0);
    }

    // Lists the model's animations and starts the default one. For a body type, that is animation number `first`. For
    // another model with animations in the game's table, it is the first listed.
    void list_animations(std::uint8_t first) {
        set_.reset();
        if (hair_) {
            hair_->set.reset();
        }
        if (body_types_.empty()) {
            others_ = files_.animations_of(index_);
            play(others_.listed && !others_.entries.empty() ? 1 : 0);
            return;
        }
        others_ = files_.animations_of_body(body_types_[body_type_], style_);
        std::cout << "  body type " << body_types_[body_type_] << " of " << tables_.bodies.body_types.size();
        if (body_types_.size() > 1) {
            std::cout << ", one of " << body_types_.size() << " made of this model";
        }
        std::cout << (style_ ? ", in style " + std::to_string(*style_) : std::string()) << ": "
                  << others_.entries.size() << " animations\n";
        const auto start = std::find_if(others_.entries.begin(), others_.entries.end(),
                                        [&](const auto& entry) { return entry.number == first; });
        play(start == others_.entries.end() ? 0 : static_cast<std::size_t>(start - others_.entries.begin()) + 1);
    }

    // Places the crowd in a square grid around the centre, in model space, where Z is up.
    void place_in_grid() {
        const auto side = static_cast<std::size_t>(std::ceil(std::sqrt(static_cast<double>(crowd_))));
        const float apart = orbit_.radius() * 1.2F;
        const float centre = static_cast<float>(side - 1) / 2.0F;
        instances_.clear();
        for (std::size_t i = 0; i < crowd_; ++i) {
            const float across = static_cast<float>(i % side) - centre;
            const float back = static_cast<float>(i / side) - centre;
            const auto transform = glm::translate(glm::mat4(1.0F), glm::vec3(across, back, 0.0F) * apart);
            instances_.push_back({0, transform, std::nullopt, poses_.empty() ? nullptr : &poses_[i]});
        }
        orbit_.widen(1.0F + 1.2F * std::numbers::sqrt2_v<float> * centre);
    }

    model::Pose pose(std::size_t one_of_the_crowd) const {
        return pose_of(renderer_.drawable(), other_, set_, one_of_the_crowd);
    }

    model::Pose hair_pose(std::size_t one_of_the_crowd) const {
        return pose_of(renderer_.drawable(hair_->model), hair_->other, hair_->set, one_of_the_crowd);
    }

    model::Pose pose_of(const model::Drawable& drawable, const std::optional<model::Animation>& other,
                        const std::optional<model::AnimationSet>& set, std::size_t one_of_the_crowd) const {
        constexpr float seconds_apart = 0.137F;
        const float moment = seconds + static_cast<float>(one_of_the_crowd) * seconds_apart;
        if (action_ && set) {
            return model::pose_at(drawable, *set, playback_, moment);
        }
        const auto& playing = playing_ != 0 ? other : drawable.animation;
        return drawable.pose(playing ? &*playing : nullptr, moment, once ? 1 : 0);
    }

    const model::Animation* animation() const {
        const auto& playing = playing_ != 0 ? other_ : renderer_.drawable().animation;
        return playing ? &*playing : nullptr;
    }

    const model::AnimationSet& body_animations() {
        if (!set_) {
            set_ = library_.body_animations(body_types_[body_type_], style_, renderer_.drawable().models.front());
            if (hair_ && !hair_->bone) {
                hair_->set = library_.body_animations(body_types_[body_type_], style_,
                                                      renderer_.drawable(hair_->model).models.front());
            }
        }
        return *set_;
    }

    simulation::Performer performer() {
        const bool can_fight = fighting_ && body_animations().find(armed_stance) != nullptr;
        return {body_types_[body_type_], false, can_fight ? armed_stance : simulation::creature_stance::at_ease};
    }

    bool can_do(std::size_t action) {
        if (body_types_.empty() || renderer_.drawable().models.empty()) {
            return false;
        }
        const auto& plays = tables_.actions.plays(action, body_types_[body_type_]);
        return std::any_of(plays.begin(), plays.end(), [&](const data::ActionTable::Play& play) {
            return body_animations().find(play.animation.value_or(performer().stance)) != nullptr;
        });
    }

    void report_action() const {
        constexpr std::array roles{"", " next", " over it", " held over it", " easing out"};
        std::cout << "  action " << *action_ << ": ";
        for (std::size_t i = 0; i < playback_.layers.size(); ++i) {
            const auto& layer = playback_.layers[i];
            std::cout << (i != 0 ? ", " : "") << int{layer.number} << roles[static_cast<std::size_t>(layer.role)];
        }
        std::cout << '\n';
    }

    // 0 for the model's own animation, else one more than an index into `others_.entries`.
    void play(std::size_t choice) {
        playing_ = choice;
        action_.reset();
        other_.reset();
        if (hair_) {
            hair_->other.reset();
        }
        seconds = 0;
        if (choice != 0 && !renderer_.drawable().models.empty()) {
            const auto& entry = others_.entries[choice - 1];
            std::cout << "  playing " << name(entry) << ": ";
            try {
                other_ = library_.animation(entry.file, renderer_.drawable().models.front());
                if (hair_ && !hair_->bone) {
                    hair_->other = library_.animation(entry.file, renderer_.drawable(hair_->model).models.front());
                }
                std::cout << (other_ ? std::to_string(other_->duration) + " s\n" : "it has nothing for this model\n");
            } catch (const std::exception& error) {
                std::cout << "cannot be read: " << error.what() << '\n';
            }
        } else if (!others_.entries.empty()) {
            std::cout << "  playing its own animation\n";
        }
        update_poses();
    }

    render::ModelRenderer& renderer_;
    Orbit& orbit_;
    const ModelFiles& files_;
    const assets::Tables& tables_;
    const assets::ModelLibrary& library_;
    std::size_t crowd_;
    std::optional<data::Look> look_;
    std::optional<Hair> hair_;
    // One pose per crowd instance; a single instance uses the renderer's pose.
    std::vector<model::Pose> poses_;
    std::vector<render::ModelRenderer::Instance> instances_;
    std::size_t index_ = 0;
    // The body types that use the model. `body_type_` is the index of the one shown.
    std::vector<std::size_t> body_types_;
    std::size_t body_type_ = 0;
    std::optional<std::uint8_t> style_;
    ModelFiles::Animations others_;
    std::size_t playing_ = 0;
    std::optional<model::Animation> other_;
    // The animations of the shown body type, loaded the first time it performs an action.
    std::optional<model::AnimationSet> set_;
    // The current action. While set, the body plays actions instead of a single animation.
    std::optional<std::size_t> action_;
    model::Playback playback_;
    bool fighting_ = false;
    std::minstd_rand random_;
};

void apply(const Options& options, render::ModelRenderer& renderer) {
    using Renderer = render::ModelRenderer;
    renderer.triangle_order = options.back_to_front ? Renderer::TriangleOrder::BackToFront
                                                    : Renderer::TriangleOrder::Game;
    renderer.undefined_alpha =
        options.clear_undefined_alpha ? Renderer::UndefinedAlpha::Clear : Renderer::UndefinedAlpha::Opaque;
}

void open(Stage& stage, const Options& options, const Models& models, std::size_t index,
          std::optional<std::size_t> animation) {
    stage.once = options.once;
    stage.show(index, 0, options.body_type);
    if (options.style) {
        stage.hold(options.style);
    }
    if (animation) {
        stage.play_file(models.files.files()[*animation]);
    }
    if (options.action && !stage.act(*options.action)) {
        throw std::runtime_error("the model on show is not a body type with an action " +
                                 std::to_string(*options.action));
    }
}

int shoot(const Options& options, const Models& models, std::size_t index,
          std::optional<std::size_t> animation) {
    const render::Device device(options.device);
    render::OffscreenTarget target(device, options.size);
    render::ModelRenderer renderer(device, target.render_pass());
    apply(options, renderer);
    Orbit orbit = options.orbit;
    Stage stage(renderer, orbit, models, options.crowd.value_or(1), options.look);
    open(stage, options, models, index, animation);
    stage.seconds = options.seconds;
    stage.wind_seconds = options.seconds;
    stage.update_poses();
    for (float done = 0; done + still_frame <= options.seconds; done += still_frame) {
        renderer.advance(still_frame);
    }
    const auto draw = [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); };
    const auto image = target.render(draw, scene::background);
    formats::write_file(*options.shot, formats::encode_png(image));
    std::cout << "wrote " << formats::text_of(*options.shot) << " with " << device.name() << '\n';
    if (options.frames) {
        const auto advance = [&](float seconds) {
            renderer.advance(seconds);
            stage.advance(seconds);
        };
        time_frames(target, *options.frames, advance, draw, scene::background);
    }
    return finish(device);
}

int show(const Options& options, const Models& models, std::size_t index,
         std::optional<std::size_t> animation) {
    constexpr float turn_per_pixel = 0.008F;
    constexpr float highest_pitch = 1.5F;
    constexpr float zoom_per_notch = 1.1F;
    constexpr std::size_t page = 25;

    const platform::Sdl sdl;
    const platform::Window window("dlview", options.size);
    const render::Device device(platform::for_window(options.device, window));
    std::cout << "drawing with " << device.name() << std::endl;
    render::WindowTarget target(device, window.pixels());
    render::ModelRenderer renderer(device, target.render_pass());
    apply(options, renderer);
    Orbit orbit = options.orbit;
    Stage stage(renderer, orbit, models, options.crowd.value_or(1), options.look);
    const auto name_window = [&]() { SDL_SetWindowTitle(window.handle, stage.title().c_str()); };
    const std::size_t count = models.files.files().size();
    const auto show_model = [&](std::size_t steps, bool forwards) {
        stage.show((stage.index() + (forwards ? steps : count - steps % count)) % count, forwards ? 1 : -1);
        name_window();
    };
    open(stage, options, models, index, animation);
    name_window();

    bool moving = true;
    std::uint64_t shown = 0;
    Uint64 last = SDL_GetTicksNS();
    for (bool running = true; running;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                running = false;
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                target.resize(window.pixels());
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if ((event.motion.state & SDL_BUTTON_LMASK) != 0) {
                    orbit.yaw += event.motion.xrel * turn_per_pixel;
                    orbit.pitch = std::clamp(orbit.pitch + event.motion.yrel * turn_per_pixel, -highest_pitch, highest_pitch);
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                orbit.zoom *= std::pow(zoom_per_notch, event.wheel.y);
                break;
            case SDL_EVENT_KEY_DOWN:
                if (is_unwanted_repeat(event.key)) {
                    break;
                }
                switch (event.key.key) {
                case SDLK_ESCAPE:
                    running = false;
                    break;
                case SDLK_RIGHT:
                    show_model(1, true);
                    break;
                case SDLK_LEFT:
                    show_model(1, false);
                    break;
                case SDLK_PAGEDOWN:
                    show_model(page, true);
                    break;
                case SDLK_PAGEUP:
                    show_model(page, false);
                    break;
                case SDLK_DOWN:
                    stage.play_next(true);
                    name_window();
                    break;
                case SDLK_UP:
                    stage.play_next(false);
                    name_window();
                    break;
                case SDLK_O:
                    stage.toggle_once();
                    name_window();
                    break;
                case SDLK_B:
                    stage.next_body_type();
                    name_window();
                    break;
                case SDLK_A:
                    stage.act_next((event.key.mod & SDL_KMOD_SHIFT) == 0);
                    name_window();
                    break;
                case SDLK_D:
                    stage.act_again();
                    name_window();
                    break;
                case SDLK_F:
                    stage.toggle_fight();
                    name_window();
                    break;
                case SDLK_S:
                    stage.next_style();
                    name_window();
                    break;
                case SDLK_R:
                    orbit.yaw = options.orbit.yaw;
                    orbit.pitch = options.orbit.pitch;
                    orbit.zoom = options.orbit.zoom;
                    break;
                case SDLK_L:
                    orbit.lit = !orbit.lit;
                    break;
                case SDLK_T:
                    renderer.triangle_order = renderer.triangle_order == render::ModelRenderer::TriangleOrder::Game
                                                  ? render::ModelRenderer::TriangleOrder::BackToFront
                                                  : render::ModelRenderer::TriangleOrder::Game;
                    break;
                case SDLK_U:
                    renderer.undefined_alpha = renderer.undefined_alpha == render::ModelRenderer::UndefinedAlpha::Opaque
                                                   ? render::ModelRenderer::UndefinedAlpha::Clear
                                                   : render::ModelRenderer::UndefinedAlpha::Opaque;
                    break;
                case SDLK_SPACE:
                    moving = !moving;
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
        if (moving) {
            const float passed = static_cast<float>(now - last) * 1e-9F;
            renderer.advance(passed);
            stage.advance(passed);
        }
        last = now;
        const bool drawn = target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); }, scene::background);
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

} // namespace

int main(int argc, char** argv) {
    try {
        const auto options = parse({argv + std::min(argc, 1), argv + argc});
        if (!options) {
            return usage();
        }
        if (options->list_devices) {
            for (const auto& name : render::Device::device_names()) {
                std::cout << name << '\n';
            }
            return 0;
        }
        if (options->level) {
            LevelOptions level;
            level.game_dir = options->game_dir;
            level.level = *options->level;
            level.shot = options->shot;
            level.size = options->size;
            level.position = options->position;
            level.waypoint = options->waypoint;
            level.yaw = options->yaw;
            level.pitch = options->pitch;
            level.field_of_view = field_of_view(*options);
            level.textured = !options->light_alone;
            level.lit = !options->unlit;
            level.lightmaps_where_taken = options->lightmaps_where_taken;
            level.props = !options->no_props;
            level.monsters = !options->no_monsters;
            level.gear = !options->no_gear;
            level.items = !options->no_items;
            level.noticed = !options->unnoticed;
            level.doors = options->doors.value_or(0.0F);
            level.props_on = options->props_on;
            level.launch = options->launch;
            level.emit = options->emit;
            level.water = !options->no_water;
            level.party_light = !options->no_party_light;
            level.fog = !options->no_fog;
            level.sky = !options->no_sky;
            level.hour = options->hour.value_or(level.hour);
            level.weather = options->weather.value_or(level.weather);
            level.seconds = options->seconds;
            level.import_dir = options->import_dir;
            level.frames = options->frames;
            level.device = options->device;
            return options->shot ? shoot_level(level) : show_level(level);
        }
        if (options->overworld) {
            TerrainOptions terrain;
            terrain.game_dir = options->game_dir;
            terrain.shot = options->shot;
            terrain.size = options->size;
            if (options->position) {
                terrain.position = glm::dvec3(*options->position);
            }
            terrain.arrival = options->arrival;
            terrain.yaw = options->yaw;
            terrain.pitch = options->pitch;
            terrain.field_of_view = field_of_view(*options);
            terrain.textured = !options->light_alone;
            terrain.lit = !options->unlit;
            terrain.roads = !options->no_roads;
            terrain.water = !options->no_water;
            terrain.props = !options->no_props;
            terrain.cover = !options->no_cover;
            terrain.placed = !options->no_placed;
            terrain.monsters = !options->no_monsters;
            terrain.gear = !options->no_gear;
            terrain.items = !options->no_items;
            terrain.noticed = !options->unnoticed;
            terrain.fog = !options->no_fog;
            terrain.party_light = !options->no_party_light;
            terrain.launch = options->launch;
            terrain.emit = options->emit;
            terrain.sky = !options->no_sky;
            terrain.hour = options->hour.value_or(terrain.hour);
            terrain.weather = options->weather.value_or(terrain.weather);
            terrain.seconds = options->seconds;
            terrain.view_distance = options->view_distance;
            terrain.import_dir = options->import_dir;
            terrain.frames = options->frames;
            terrain.vsync = !options->no_vsync;
            terrain.device = options->device;
            return options->shot ? shoot_terrain(terrain) : show_terrain(terrain);
        }
        const Models models(*options);
        const auto& files = models.files;
        if (files.files().empty()) {
            throw std::runtime_error("no models in " + formats::text_of(options->game_dir));
        }
        const auto index = options->body_type       ? files.file_of_body(*options->body_type)
                           : options->model.empty() ? 0
                                                    : files.find(options->model);
        const auto animation = options->animation.empty() ? std::optional<std::size_t>()
                                                          : files.find(options->animation);
        return options->shot ? shoot(*options, models, index, animation)
                             : show(*options, models, index, animation);
    } catch (const std::exception& error) {
        report(error.what());
        return 1;
    }
}
