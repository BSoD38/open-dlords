#include "audio.h"
#include "controls.h"
#include "films.h"
#include "play.h"
#include "start_screen.h"
#include "ui.h"

#include "engine/data/save_files.h"
#include "engine/formats/image.h"
#include "engine/formats/io.h"
#include "engine/formats/text.h"
#include "engine/importer/settings_import.h"
#include "engine/platform/cursor.h"
#include "engine/platform/film.h"
#include "engine/platform/overlay.h"
#include "engine/platform/window.h"
#include "engine/ui/pointer_file.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl;

namespace {

// In seconds. Caps a frame's time step, so that the player does not walk on through a longer stall.
constexpr float max_frame_seconds = 0.1F;

struct Options {
    // Empty when the games are those of the settings or of the start screen.
    std::filesystem::path game_dir;
    // The folder of the other version of the game. May be empty.
    std::filesystem::path other_game_dir;
    // Without one, the folder among the user's files.
    std::filesystem::path import_dir;
    bool choose_games = false;
    std::filesystem::path load;
    Start start;
    // Without one, the display of the settings.
    std::optional<VkExtent2D> size;
    render::DeviceOptions device;
    std::optional<std::uint64_t> frames;
};

int usage() {
    std::cerr << "usage: open-dlords [<game-dir> [<other-game-dir>]] [options]\n\n"
                 "Plays the game that is installed in <game-dir>: so far, one player character walks\n"
                 "about on the overworld or in a level, and talks with the characters there. It opens with\n"
                 "a main menu, but for --load and --level, which go straight into play.\n\n"
                 "The game has two versions, the Collector's Edition and Steam's. <other-game-dir> is the\n"
                 "folder of the one that is not played, for the rules that need it.\n\n"
                 "Without a folder, the first start opens a window to choose the folders and the main game.\n"
                 "The choice is kept in settings.json.\n\n"
                 "  --choose-games        Open that window again, to change the choice\n"
                 "  --load <file>         Go on from a saved game: one of this program, or one of the game's\n"
                 "                        own, of which it takes the character that is played, the place, the\n"
                 "                        hour and the state flags.\n"
                 "                        --level and --hour then change nothing\n"
                 "  --level <name>        Start in the level of that name, as a human Fighter\n"
                 "  --hour <0-24>         The hour of the day that a new game begins at, 12 if not given\n"
                 "  --doors-give-up       Have a door that somebody blocks go back and stay there. In the\n"
                 "                        game it tries again and again, and may crush somebody to death\n"
                 "  --no-encounters       Have no creatures appear around the player at random\n"
                 "  --size <W>x<H>        Play in a window of that size, whatever settings.json says\n"
                 "  --import-dir <dir>    Where the data imported from the executable in <game-dir> is kept\n"
                 "  --device <name>       Part of the name of the GPU to use\n"
                 "  --validate            Have Vulkan's validation layer check every call\n"
                 "  --frames <n>          Leave after showing n frames\n\n"
                 "The keys are those of settings.json beside the saved games, which is made of the game's own\n"
                 "options and keys when it is not there. With the Collector's Edition's, by where they are\n"
                 "on a QWERTY keyboard: W, S, A and D or the arrows to go forward, back, left and right,\n"
                 "Space to jump, Shift to use what is ahead or to speak to the character there, 1 of the\n"
                 "number pad to strike and 3 to raise the guard, Delete and End to have the camera\n"
                 "nearer or farther, Escape to open the menu. The mouse turns and looks up and down, and round\n"
                 "the player with Ctrl held; its wheel has the camera nearer or farther, its left button\n"
                 "strikes at what is ahead and its right one raises the guard. O opens and shuts all\n"
                 "doors of a level, for testing. Insert saves the game and Home goes back to where the character was\n"
                 "saved, or shows the saved games of all characters if it has none. L shows the quests and\n"
                 "E what the player carries. Escape shuts a window, ends a conversation or, in the Steam\n"
                 "release, clears the target before it opens the menu, which saves the game and leads\n"
                 "back to the main menu.\n"
                 "Tab makes the next foe the target there.\n"
                 "1 to 8 use what is on the quick slots, and with Steam's 1 to = and F1 to F12 do.\n\n"
                 "settings.json also has the fixes, each off until it is set to true: run_diagonally has\n"
                 "forward and a sideways key together run at 45 degrees, as in the Steam release, and\n"
                 "tilt_under_water has the body lean to where the player looks also while it hovers and\n"
                 "fights under water. orbit_camera has the mouse turn the camera round a player who\n"
                 "stands still, and a player who moves or acts turn to face away from the camera.\n"
                 "stiff_camera has the camera follow the mouse without easing. damage_stops_healing has\n"
                 "drowning, burning and bleeding stop the natural healing of the Steam release, as an\n"
                 "attack does. goblin_mage_footsteps gives the goblin mage the footsteps that it lacks.\n"
                 "attacks_break_props has every melee hit that meets no creature break the crate or the\n"
                 "barrel in front.\n\n"
                 "Its rules can each be those of either version, collectors or steam: movement, survival,\n"
                 "healing, encounters, locks, loot, conversation and music. The encounters of the\n"
                 "Collector's Edition in a game of Steam need the folders of both, and so does Steam's\n"
                 "music in the Collector's Edition.\n\n"
                 "Pause opens a window that changes the volumes, the fixes, the rules, the resolution,\n"
                 "fullscreen and the skins of the UI while you play, and writes them to the file.\n";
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

VkExtent2D size_from(std::string_view text) {
    const auto x = text.find('x');
    if (x == std::string_view::npos) {
        throw std::runtime_error("a size is written like 1280x720");
    }
    const VkExtent2D size{number<std::uint32_t>(text.substr(0, x), "a width"),
                          number<std::uint32_t>(text.substr(x + 1), "a height")};
    if (std::min(size.width, size.height) == 0 ||
        std::max(size.width, size.height) > formats::Image::max_dimension) {
        throw std::runtime_error("a size that cannot be drawn");
    }
    return size;
}

std::optional<Options> parse(const std::vector<std::string_view>& args) {
    Options options;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto arg = args[i];
        const auto value = [&]() {
            if (i + 1 >= args.size()) {
                throw std::runtime_error(std::string(arg) + " needs a value");
            }
            return args[++i];
        };
        if (arg == "--load") {
            options.load = std::filesystem::path(value());
        } else if (arg == "--level") {
            options.start.level = value();
        } else if (arg == "--hour") {
            options.start.hour = std::clamp(number<float>(value(), "an hour"), 0.0F, 24.0F);
        } else if (arg == "--doors-give-up") {
            options.start.blocked_doors_try_again = false;
        } else if (arg == "--no-encounters") {
            options.start.no_random_encounters = true;
        } else if (arg == "--size") {
            options.size = size_from(value());
        } else if (arg == "--choose-games") {
            options.choose_games = true;
        } else if (arg == "--import-dir") {
            options.import_dir = std::filesystem::path(value());
        } else if (arg == "--device") {
            options.device.device_name = value();
        } else if (arg == "--validate") {
            options.device.validate = true;
        } else if (arg == "--frames") {
            options.frames = number<std::uint64_t>(value(), "a number of frames");
        } else if (arg.starts_with("--") || !options.other_game_dir.empty()) {
            return std::nullopt;
        } else {
            (options.game_dir.empty() ? options.game_dir : options.other_game_dir) = std::filesystem::path(arg);
        }
    }
    if (options.choose_games && !options.game_dir.empty()) {
        return std::nullopt;
    }
    return options;
}

void report(const std::string& message) { std::cerr << "open-dlords: " << message << '\n'; }

data::Save saved_in(const std::filesystem::path& file, const Game& game) {
    return data::Save::read(formats::read_file(file), game.tables.segments, game.tables.items);
}

// A failure is reported, given to `tell`, and the game continues.
template <typename Work>
void or_say_why_not(const Work& work, const std::function<void(const std::exception&)>& tell = {}) {
    try {
        work();
    } catch (const std::exception& error) {
        report(error.what());
        if (tell) {
            tell(error);
        }
    }
}

struct Pointers {
    platform::Cursor arrow;
    platform::Cursor hourglass;
};

// Nothing without the art of the game: then the pointer of the system stays.
std::optional<Pointers> read_pointers(const assets::Install& install) {
    std::optional<Pointers> pointers;
    or_say_why_not([&] {
        const auto read = [&](const char* name) {
            return platform::Cursor(
                ui::PointerFile::read(name, [&](std::string_view path) { return install.read(path); }));
        };
        pointers = Pointers{read(ui::PointerFile::arrow_file), read(ui::PointerFile::hourglass_file)};
    });
    return pointers;
}

// What is loaded before the window of the game opens.
struct LoadedGame {
    // `import_dir` is for the game in `folder`, and may be empty. So may `other_folder`.
    LoadedGame(const std::filesystem::path& folder, const std::filesystem::path& other_folder,
               const std::filesystem::path& import_dir)
        : game(folder, import_dir.empty() ? default_import_dir_of(folder) : import_dir, report) {
        if (!other_folder.empty()) {
            const assets::Install other(other_folder, report);
            if (other.is_steam_version() == game.install.is_steam_version()) {
                throw std::runtime_error("both folders have the same version of the game");
            }
            game.other_version.emplace(other_folder, default_import_dir_of(other_folder), report);
        }
        audio.emplace(game);
        game.models.load_resident();
    }

    static std::filesystem::path default_import_dir_of(const std::filesystem::path& folder) {
        return platform::default_import_dir(assets::Install(folder, {}).is_steam_version());
    }

    data::Settings read_settings() const {
        return importer::settings_in(platform::settings_file(), game.install.directory(),
                                     game.install.is_steam_version());
    }

    data::Games games() const {
        data::Games loaded{.main = game.version(), .folders = {}};
        const auto main = static_cast<std::size_t>(loaded.main);
        loaded.folders[main] = std::filesystem::absolute(game.install.directory());
        if (game.other_version) {
            loaded.folders[1 - main] = std::filesystem::absolute(game.other_version->install.directory());
        }
        return loaded;
    }

    Game game;
    std::optional<GameAudio> audio;
};

void write_settings(const data::Settings& settings) {
    const auto json = settings.serialize();
    formats::replace_file(platform::settings_file(), std::as_bytes(std::span(json)));
}

std::unique_ptr<LoadedGame> load_games(const data::Games& games, const Options& options) {
    return std::make_unique<LoadedGame>(games.main_folder(), games.other_folder(), options.import_dir);
}

// Opens the start screen with `games` filled in, and loads what the player chooses. Returns nothing when the player
// closes it.
std::unique_ptr<LoadedGame> choose_games(const data::Games& games, const Options& options) {
    std::unique_ptr<LoadedGame> loaded;
    show_start_screen(options.device, games, [&](const data::Games& chosen) {
        loaded = load_games(chosen, options);
        or_say_why_not([&] {
            auto settings = loaded->read_settings();
            settings.games = chosen;
            write_settings(settings);
        });
    });
    return loaded;
}

// Loads the games of the settings. Without any that can be played, the player chooses them first.
std::unique_ptr<LoadedGame> load_saved_games(const Options& options) {
    data::Games games;
    if (const auto file = platform::settings_file(); std::filesystem::exists(file)) {
        games = data::Settings::parse(formats::read_file(file)).games;
    }
    return !options.choose_games && can_play(games) ? load_games(games, options) : choose_games(games, options);
}

// Returns the exit code of the program, or nothing when the player wants to change the main game.
std::optional<int> play(const Options& options, LoadedGame& loaded) {
    auto& game = loaded.game;
    auto& game_audio = *loaded.audio;
    auto settings = loaded.read_settings();
    game_audio.set_volumes(settings.options);
    const auto size_of = [](const data::Display& display) { return VkExtent2D{display.width, display.height}; };
    const platform::Window window("open-dlords", options.size.value_or(size_of(settings.display)));
    if (settings.display.fullscreen && !options.size) {
        or_say_why_not([&] { window.resize(size_of(settings.display), true); });
    }
    auto pointers = read_pointers(game.install);
    // Whether a window has the mouse cursor. Otherwise the mouse turns the player. Empty until the next frame sets it.
    std::optional<bool> mouse_is_free;
    const auto show_hourglass = [&] {
        if (pointers) {
            SDL_SetWindowRelativeMouseMode(window.handle, false);
            mouse_is_free.reset();
            SDL_ShowCursor();
            pointers->hourglass.advance(0.0F, window.handle);
            // Sends the cursor to the window system before the program is busy.
            SDL_PumpEvents();
        }
    };
    show_hourglass();
    const render::Device device(platform::for_window(options.device, window));
    render::WindowTarget target(device, window.pixels());
    auto start = options.start;
    if (!options.load.empty()) {
        start.save = saved_in(options.load, game);
    }
    start.random_encounters = static_cast<int>(settings.options.random_encounters);
    start.monster_difficulty = static_cast<int>(settings.options.monster_difficulty);
    start.rules = settings.rules;
    Play play(device, target.render_pass(), game, start);
    const auto saves = platform::save_dir(game.install.is_steam_version());
    Controls controls(settings, game.install.is_steam_version());
    controls.turn_as_in(play.goes_by_steam(data::RuleGroup::Movement));
    platform::Overlay overlay(window.handle, device, target.render_pass());
    if (pointers) {
        overlay.leave_the_cursor();
    }
    Ui ui(game, device, target.render_pass(), settings.ui, target.colour_format());
    ui.set_options(settings.options);
    ui.set_keys(settings.keys);
    play.show_target_cone(settings.options.target_cone);
    ui.keep_saves_in(saves, report);
    const auto before_a_game = [&] {
        show_hourglass();
        play.set_encounters(static_cast<int>(settings.options.random_encounters),
                            static_cast<int>(settings.options.monster_difficulty));
    };
    const auto play_films = [&](const Films& films) {
        const auto files = film_files(game, films.films);
        if (files.empty()) {
            return;
        }
        game_audio.fall_silent();
        const float volume = static_cast<float>(settings.options.master_volume) / 100.0F;
        for (const auto& file : files) {
            bool is_escaped = false;
            or_say_why_not([&] { is_escaped = !platform::play_film(file, {window, device, target, overlay}, volume); });
            if (is_escaped && films.escape_ends_all) {
                break;
            }
        }
    };
    ui.set_before_a_new_game([&] {
        play_films({.films = {Film::Story}});
        before_a_game();
    });
    play.set_on_leaving_a_segment([&] { ui.autosave(play); });
    if (!start.save && !start.level) {
        ui.open_main_menu();
        if (!options.frames) {
            play_films({.films = {Film::PublisherLogo, Film::DeveloperLogo, Film::Intro}});
        }
    }
    const auto load = [&](const std::filesystem::path& file) {
        before_a_game();
        or_say_why_not(
            [&] {
                play.load(saved_in(file, game));
                ui.close_window();
            },
            [&](const std::exception& error) { ui.tell_not_loaded(file, error); });
    };
    bool types = false;
    // The settings have changed since they were last in the file.
    bool is_unwritten = false;
    bool has_new_keys = false;

    std::uint64_t shown = 0;
    Uint64 last = SDL_GetTicksNS();
    for (bool running = true; running;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                target.resize(window.pixels());
            }
            if (pointers && event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
                pointers->arrow.press();
            }
            if (ui.take_the_key_to_bind(event)) {
                continue;
            }
            overlay.handle(event);
            const auto action = controls.action_of(event);
            // Escape closes what is open even when it is the key of a quick slot or of a page.
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE &&
                ui.handle(event, play, action)) {
                continue;
            }
            if (const auto slot = controls.quick_slot_of(event)) {
                ui.press_quick_slot(*slot, play);
                continue;
            }
            if (ui.press_page_key(action) || ui.handle(event, play, action)) {
                continue;
            }
            switch (controls.handle(event)) {
            case Controls::Command::Use:
                play.use_interaction_target();
                break;
            case Controls::Command::Doors:
                play.move_doors();
                break;
            case Controls::Command::SwapWeapon:
                play.swap_weapons();
                break;
            case Controls::Command::Cast:
                ui.sounds().cast(play.cast_again());
                break;
            case Controls::Command::ReadySpell:
                play.toggle_ready_spell();
                break;
            case Controls::Command::CycleTarget:
                play.cycle_target();
                break;
            case Controls::Command::Save:
                ui.save_quickly(play);
                break;
            case Controls::Command::Load:
                if (const data::SaveSlot quick_save{play.character().id}; data::has_save(saves, quick_save)) {
                    load(data::save_file(saves, quick_save));
                } else {
                    ui.choose_a_save();
                }
                break;
            case Controls::Command::Menu:
                // Steam `00453d80`
                if (!play.clear_target()) {
                    ui.open_menu(play);
                }
                break;
            case Controls::Command::Leave:
                running = false;
                break;
            case Controls::Command::None:
                break;
            }
        }
        const Uint64 now = SDL_GetTicksNS();
        const float passed = std::min(static_cast<float>(now - last) * 1e-9F, max_frame_seconds);
        last = now;
        if (pointers) {
            pointers->arrow.advance(passed, window.handle);
        }
        if (ui.stops_play()) {
            controls.let_go();
        } else {
            play.set_behind_a_page(ui.shows_a_page());
            play.advance(passed, controls.take(passed));
        }
        game_audio.advance(passed, play, ui.in_the_menu());
        ui.advance(passed, play);
        overlay.begin_frame();
        ui.show(play);
        const auto changed = ui.show_settings(settings, window.handle);
        running = running && !ui.quits() && !ui.changes_the_main_game();
        if (changed) {
            or_say_why_not([&] {
                if (changed->display != settings.display) {
                    window.resize(size_of(changed->display), changed->display.fullscreen);
                }
                if (changed->ui != settings.ui) {
                    ui.set_skins(game, changed->ui);
                }
                ui.set_options(changed->options);
                play.show_target_cone(changed->options.target_cone);
                controls.set_options(changed->options);
                controls.set_fixes(changed->fixes);
                if (changed->keys != settings.keys) {
                    ui.set_keys(changed->keys);
                    controls.set_keys(*changed);
                    has_new_keys = true;
                }
                game_audio.set_volumes(changed->options);
                if (changed->rules != settings.rules) {
                    play.set_rules(changed->rules);
                    controls.turn_as_in(play.goes_by_steam(data::RuleGroup::Movement));
                }
                settings = *changed;
                is_unwritten = true;
            });
        }
        if (is_unwritten && (!ui.holds_a_slider() || !running)) {
            is_unwritten = false;
            or_say_why_not([&] {
                // The player may have edited the rest of the file since the start.
                auto kept = loaded.read_settings();
                kept.options = settings.options;
                kept.display = settings.display;
                kept.fixes = settings.fixes;
                kept.rules = settings.rules;
                kept.ui = settings.ui;
                if (has_new_keys) {
                    kept.keys = settings.keys;
                }
                write_settings(kept);
            });
        }
        for (const auto number : ui.sounds().take()) {
            game_audio.play_sound(number, audio::Bus::Interface);
        }
        if (const auto heard = ui.take_volume_sound()) {
            game_audio.play_sound(heard->number, heard->bus);
        }
        play_films(ui.take_films());
        if (const auto file = ui.take_chosen_save()) {
            load(*file);
        }
        if (std::exchange(mouse_is_free, ui.is_open()) != ui.is_open()) {
            SDL_SetWindowRelativeMouseMode(window.handle, !ui.is_open());
            controls.let_go();
            if (const auto place = ui.cursor_place(play, target.extent()); place && ui.is_open()) {
                const float density = SDL_GetWindowPixelDensity(window.handle);
                SDL_WarpMouseInWindow(window.handle, place->x / density, place->y / density);
            }
        }
        if (pointers) {
            ui.hides_the_cursor(play) ? SDL_HideCursor() : SDL_ShowCursor();
        }
        if (std::exchange(types, ui.types_a_name()) != ui.types_a_name()) {
            types ? SDL_StartTextInput(window.handle) : SDL_StopTextInput(window.handle);
        }
        ui.prepare(play, target.extent());
        const bool in_play = !ui.in_the_menu();
        const bool drawn = target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                if (in_play) {
                    play.draw(commands, extent);
                }
                ui.draw(commands, extent, play);
                overlay.draw(commands);
            },
            in_play ? play.clear_colour() : render::Colour{0.0F, 0.0F, 0.0F, 1.0F});
        if (!drawn) {
            SDL_Delay(20);
        }
        if (drawn && options.frames && ++shown >= *options.frames) {
            running = false;
        }
    }
    device.wait_idle();
    if (device.validation_messages() != 0) {
        std::cerr << "open-dlords: Vulkan's validation layer found fault " << device.validation_messages()
                  << " times\n";
        return 3;
    }
    return ui.changes_the_main_game() ? std::nullopt : std::optional(0);
}

} // namespace

int main(int argc, char** argv) {
    try {
        auto options = parse({argv + 1, argv + argc});
        if (!options) {
            return usage();
        }
        const platform::Sdl sdl;
        auto loaded = options->game_dir.empty() ? load_saved_games(*options)
                                                : std::make_unique<LoadedGame>(options->game_dir,
                                                                               options->other_game_dir,
                                                                               options->import_dir);
        while (loaded) {
            if (const auto exit_code = play(*options, *loaded)) {
                return *exit_code;
            }
            const auto games = loaded->games();
            loaded.reset();
            // These are for the game that the program started with.
            options->import_dir.clear();
            options->load.clear();
            options->start.level.reset();
            loaded = choose_games(games, *options);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "open-dlords: " << error.what() << '\n';
        return 1;
    }
}
