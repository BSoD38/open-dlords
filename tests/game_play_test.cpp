#include "drawing.h"
#include "installs.h"
#include "temporary_directory.h"

#include "engine/assets/overworld.h"
#include "engine/assets/sound_library.h"
#include "engine/data/character_id.h"
#include "engine/data/save_files.h"
#include "engine/formats/io.h"
#include "engine/formats/string_table.h"
#include "engine/formats/text.h"
#include "engine/importer/settings_import.h"
#include "engine/platform/overlay.h"
#include "engine/platform/window.h"
#include "engine/rules/combat.h"
#include "engine/rules/growth.h"
#include "engine/rules/inventory.h"
#include "engine/rules/making.h"
#include "engine/rules/pack_list.h"
#include "engine/scene/portrait.h"
#include "engine/simulation/creature_animation.h"
#include "game/controls.h"
#include "game/key_rows.h"
#include "game/play.h"
#include "game/surrounding_sounds.h"
#include "game/ui.h"

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

using namespace odl;

namespace {

struct LoadedGame : Game {
    explicit LoadedGame(const std::filesystem::path& root, const std::filesystem::path& other = {})
        : Game(root, imported_from(root), [](const std::string&) {}) {
        models.keep_all_files();
        if (!other.empty()) {
            other_version.emplace(other, imported_from(other), assets::Install::Report{});
        }
    }
};

SDL_Event key(SDL_Scancode scancode, bool down, bool repeat = false) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = scancode;
    event.key.down = down;
    event.key.repeat = repeat;
    return event;
}

// With the keys that the engine has for a game of Steam, where V is that of a window.
bool press_in(Ui& ui, SDL_Scancode scancode, Play& play) {
    static const Controls controls{data::Settings(), true};
    const auto event = key(scancode, true);
    return ui.handle(event, play, controls.action_of(event));
}

SDL_Event mouse(float right, float down) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.xrel = right;
    event.motion.yrel = down;
    return event;
}

constexpr float frame = 1.0F / 60.0F;

// Without the random encounters, which would come at any time.
Start quiet() {
    Start start;
    start.no_random_encounters = true;
    return start;
}

// Moves the player in front of the NPC that runs `script`, facing it.
void stand_before(Play& play, std::int32_t script) {
    const auto actors = std::as_const(play).simulation().actors();
    const auto whom = std::ranges::find_if(actors, [&](const auto& actor) {
        return actor.life.script() != nullptr && actor.life.script()->number() == script;
    });
    REQUIRE(whom != actors.end());
    const float faces = whom->creature.heading * 6.2831853F / 1024.0F;
    auto save = play.save();
    save.players.front().position =
        whom->creature.position + formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 900.0F;
    save.players.front().heading = std::fmod(whom->creature.heading + 512.0F, 1024.0F);
    play.load(save);
}

// The player of `save` faces a chest of the overworld with a trap, near enough to use it.
data::Save before_trapped_chest(const Game& game, data::Save save) {
    const auto placements = assets::overworld_files(game.install).placements();
    const auto chest = std::ranges::find(placements, 562, &formats::TerrainPlacement::id);
    REQUIRE(chest != placements.end());
    auto& stands = save.players.front();
    stands.heading = std::fmod(chest->angles.y + 512.0F, 1024.0F);
    const float heading_radians = stands.heading * 6.2831853F / 1024.0F;
    const formats::Vec3 ahead{std::sin(heading_radians), 0.0F, std::cos(heading_radians)};
    stands.position = chest->position - ahead * 1500.0F;
    return save;
}

// The player of `save` is on the Moon Bridge of Arindale with the Moonstone, facing its middle, and knows the bridges
// of Fargrove and of the third row.
data::Save on_arindale_bridge(const Game& game, data::Save save) {
    const auto& bridges = game.tables.scene_rules.moon_bridges;
    REQUIRE(bridges.size() == 6);
    const auto placements = assets::overworld_files(game.install).placements();
    const auto prop = std::ranges::find(placements, static_cast<std::int32_t>(bridges[1].prop.value),
                                        &formats::TerrainPlacement::id);
    REQUIRE(prop != placements.end());
    auto& stands = save.players.front();
    REQUIRE(stands.character);
    stands.position = prop->position - formats::Vec3{0.0F, 0.0F, 1500.0F};
    stands.heading = 0.0F;
    stands.character->quests[rules::MoonBridgeChoice::known_bridges_quest] = 0b101;
    stands.character->carried.push_back({.item = 118});
    return save;
}

// Turns the player to the nearest living creature with this body type, and swings.
void strike_at_nearest(Play& play, std::size_t body_type) {
    const auto& player = play.player();
    const auto feet = player.movement.feet();
    const simulation::Actor* nearest = nullptr;
    for (const auto& actor : std::as_const(play).simulation().actors()) {
        const bool is_one = actor.creature.body_type == body_type && actor.is_seen() && actor.life.can_be_hurt();
        if (is_one && (nearest == nullptr ||
                       length(actor.life.position() - feet) < length(nearest->life.position() - feet))) {
            nearest = &actor;
        }
    }
    Controls::Input input;
    input.steering.strikes = true;
    if (nearest != nullptr) {
        input.steering.turn = std::remainder(
            simulation::heading_towards(feet, nearest->life.position()) - player.movement.heading(), 1024.0F);
    }
    play.advance(frame, input);
}

// Whether any creature moves within a second.
bool is_anybody_moving(Play& play) {
    const auto places = [&] {
        std::vector<formats::Vec3> at;
        for (const auto& actor : std::as_const(play).simulation().actors()) {
            at.push_back(actor.creature.position);
        }
        return at;
    };
    const auto before = places();
    for (int i = 0; i < 60; ++i) {
        play.advance(frame, {});
    }
    return places() != before;
}

// The green light of all pixels of a part of the image.
int light_of(const formats::Image& image, std::size_t left, std::size_t top, std::size_t width, std::size_t height) {
    int light = 0;
    for (std::size_t y = top; y < top + height; ++y) {
        for (std::size_t x = left; x < left + width; ++x) {
            light += std::to_integer<int>(image.rgba[(y * image.width + x) * 4 + 1]);
        }
    }
    return light;
}

// Waits until the player is no longer shown in `before`: another thread loads the models of what it changes into.
void change_from(const level::PlayerOutfit& before, Play& play) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    for (play.advance(0.0F, {}); *play.shown_dress() == before; play.advance(0.0F, {})) {
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

std::unique_ptr<SDL_Window, void (*)(SDL_Window*)> hidden_window(int width, int height) {
    std::unique_ptr<SDL_Window, void (*)(SDL_Window*)> window(SDL_CreateWindow("", width, height, SDL_WINDOW_HIDDEN),
                                                              SDL_DestroyWindow);
    REQUIRE(window != nullptr);
    return window;
}

// A game of Steam with its windows, on a screen with half of its layout across and down. Places are in pixels of the
// layout. Needs a `platform::Sdl`.
struct SteamScreen {
    using Button = Pointer::Button;
    struct At {
        float x = 0;
        float y = 0;
    };
    // Beside the bags and the equipment window.
    static constexpr At beside{200.0F, 800.0F};

    SteamScreen(const render::Device& graphics, const std::filesystem::path& root,
                const std::filesystem::path& other = {})
        : game(root, other), target(graphics, {640, 512}),
          play(std::make_unique<Play>(graphics, target.render_pass(), game, quiet())),
          overlay(window.get(), graphics, target.render_pass()), ui(game, graphics, target.render_pass()) {}

    // The number of the first item that `is_wanted`.
    template <typename Wanted>
    std::int32_t first_item(Wanted is_wanted) const {
        std::size_t number = 1;
        while (!is_wanted(game.tables.items.item(number))) {
            ++number;
        }
        return static_cast<std::int32_t>(number);
    }
    data::Character::Carried in_slot(std::uint16_t slot) const {
        const auto place = play->character().place_in(slot);
        return place ? play->character().carried[*place] : data::Character::Carried{};
    }

    // Returns the number of visible plain windows.
    int shown() {
        play->advance(frame, {});
        overlay.begin_frame();
        ui.advance(frame, *play);
        ui.show(*play);
        target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                ui.draw(commands, extent, *play);
                overlay.draw(commands);
            },
            play->clear_colour());
        return ImGui::GetIO().MetricsRenderWindows;
    }
    // Of what `ui` draws inside a rectangle.
    int light_in(float left, float top, float right, float bottom) {
        const auto drawn = target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
            {0.0F, 0.0F, 0.0F, 1.0F});
        int light = 0;
        for (auto y = static_cast<std::size_t>(top / 2.0F); y < static_cast<std::size_t>(bottom / 2.0F); ++y) {
            for (auto x = static_cast<std::size_t>(left / 2.0F); x < static_cast<std::size_t>(right / 2.0F); ++x) {
                light += std::to_integer<int>(drawn.rgba[(y * drawn.width + x) * 4]);
            }
        }
        return light;
    }
    // Of the texts over the creatures and the player in front of the camera.
    int light_over_heads() { return light_in(320.0F, 270.0F, 960.0F, 850.0F); }
    int light_on_pointer() {
        move_to(beside);
        return light_in(beside.x + 4.0F, beside.y + 4.0F, beside.x + 40.0F, beside.y + 40.0F);
    }

    bool send(SDL_Event event) {
        event.motion.windowID = SDL_GetWindowID(window.get());
        return ui.handle(event, *play);
    }
    bool press_key(SDL_Scancode scancode) { return press_in(ui, scancode, *play); }
    void move_to(At at) {
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.x = at.x / 2.0F;
        event.motion.y = at.y / 2.0F;
        CHECK(send(event));
    }
    void put(Button button, bool down, At at) {
        SDL_Event event{};
        event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.button = button == Button::Left ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
        event.button.down = down;
        event.button.x = at.x / 2.0F;
        event.button.y = at.y / 2.0F;
        CHECK(send(event));
    }
    void press(Button button, At at) {
        put(button, true, at);
        put(button, false, at);
    }
    void drag(std::uint16_t from, At to) {
        put(Button::Left, true, middle_of(from));
        move_to(to);
        put(Button::Left, false, to);
    }
    // Of a slot of the equipment window, or of the bags when the key has opened them.
    static At middle_of(std::uint16_t slot) {
        using ui::SteamBags;
        const auto bag = std::ranges::find(opened, slot / SteamBags::slot_count) - opened.begin();
        const auto place = data::PackSlot::is_worn(slot)
                               ? ui::SteamEquipment::slot_place(slot - data::PackSlot::Helmet)
                               : SteamBags::slot_place(static_cast<std::size_t>(bag), slot % SteamBags::slot_count);
        return {place.x + 26.0F, place.y + 26.0F};
    }

    // The order in which the key opens the bags.
    static constexpr std::array<std::size_t, 6> opened{0, 1, 3, 4, 5, 2};
    const std::unique_ptr<SDL_Window, void (*)(SDL_Window*)> window = hidden_window(640, 512);
    const LoadedGame game;
    render::OffscreenTarget target;
    const std::unique_ptr<Play> play;
    platform::Overlay overlay;
    Ui ui;
};

} // namespace

TEST_CASE("the keys of the game steer the player for as long as they are held") {
    Controls controls{data::Settings()};
    CHECK(controls.handle(key(SDL_SCANCODE_W, true)) == Controls::Command::None);
    controls.handle(key(SDL_SCANCODE_LEFT, true));
    auto input = controls.take(frame);
    CHECK(input.steering.forward);
    CHECK(input.steering.left);
    CHECK(!input.steering.back);
    CHECK(!input.steering.right);
    controls.handle(key(SDL_SCANCODE_W, false));
    input = controls.take(frame);
    CHECK(!input.steering.forward);
    CHECK(input.steering.left);
    // The window loses keyboard focus, so it will not receive the key releases.
    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    controls.handle(lost);
    CHECK(!controls.take(frame).steering.left);
}

TEST_CASE("the keys that turn the player reach their full rate at once in the Steam release") {
    for (const bool steam_version : {false, true}) {
        Controls controls{data::Settings(), steam_version};
        controls.handle(key(SDL_SCANCODE_KP_6, true));
        const float turn = controls.take(frame).steering.turn;
        CHECK((steam_version ? turn == doctest::Approx(400.0F * frame) : turn < 20.0F * frame));
    }
}

TEST_CASE("a key has the action of the settings, and where it has two, the version and the action decide") {
    using Action = Controls::Action;
    const auto action_in = [](const Controls& controls, SDL_Scancode scancode) {
        return controls.action_of(key(scancode, true));
    };
    data::Settings settings;
    const Controls controls{settings};
    CHECK(action_in(controls, SDL_SCANCODE_W) == Action::Forward);
    CHECK(action_in(controls, SDL_SCANCODE_L) == Action::QuestLog);
    CHECK(action_in(controls, SDL_SCANCODE_C) == Action::Character);
    CHECK(action_in(controls, SDL_SCANCODE_Z) == Action::MouseYLock);
    CHECK(action_in(controls, SDL_SCANCODE_X) == Action::None);
    CHECK(controls.action_of(key(SDL_SCANCODE_V, true, true)) == Action::None);
    CHECK(controls.action_of(key(SDL_SCANCODE_V, false)) == Action::None);
    CHECK(controls.action_of(mouse(1.0F, 1.0F)) == Action::None);
    CHECK(action_in(controls, SDL_SCANCODE_V) == Action::MousePage);
    CHECK(action_in(Controls{settings, true}, SDL_SCANCODE_V) == Action::ClassesAndSkills);

    settings.keys["cast"] = {"Z", "B", "V"};
    settings.keys["quick_slot_3"] = {"C"};
    settings.keys["help"] = {"L"};
    const Controls others(settings);
    CHECK(action_in(others, SDL_SCANCODE_Z) == Action::Cast);
    CHECK(action_in(others, SDL_SCANCODE_V) == Action::Cast);
    CHECK(action_in(others, SDL_SCANCODE_B) == Action::Spellbook);
    CHECK(action_in(others, SDL_SCANCODE_C) == Action::QuickSlot);
    CHECK(others.quick_slot_of(key(SDL_SCANCODE_C, true)) == 2);
    CHECK(action_in(others, SDL_SCANCODE_L) == Action::Help);
    const Controls steam_controls(settings, true);
    CHECK(action_in(steam_controls, SDL_SCANCODE_V) == Action::ClassesAndSkills);
    CHECK(action_in(steam_controls, SDL_SCANCODE_C) == Action::QuickSlot);
    CHECK(action_in(steam_controls, SDL_SCANCODE_L) == Action::QuestLog);
}

TEST_CASE("new keys work at once, and a key that is held is let go") {
    data::Settings settings;
    Controls controls(settings);
    controls.handle(key(SDL_SCANCODE_W, true));
    settings.bind("forward", 0, "X");
    controls.set_keys(settings);
    CHECK(!controls.take(frame).steering.forward);
    controls.handle(key(SDL_SCANCODE_W, true));
    CHECK(!controls.take(frame).steering.forward);
    controls.handle(key(SDL_SCANCODE_X, true));
    CHECK(controls.take(frame).steering.forward);

    settings.keys["jump"] = {"Spacebar"};
    CHECK_THROWS_AS(controls.set_keys(settings), std::runtime_error);
    CHECK(controls.take(frame).steering.forward);
}

TEST_CASE("each quick slot has a key, which any other action of the same key takes from it") {
    const Controls controls{data::Settings()};
    CHECK(controls.quick_slot_of(key(SDL_SCANCODE_1, true)) == 0);
    CHECK(controls.quick_slot_of(key(SDL_SCANCODE_0, true)) == 9);
    CHECK(controls.quick_slot_of(key(SDL_SCANCODE_EQUALS, true)) == 11);
    CHECK(controls.quick_slot_of(key(SDL_SCANCODE_F5, true)) == 16);
    CHECK(controls.quick_slot_of(key(SDL_SCANCODE_F12, true)) == 23);
    CHECK(!controls.quick_slot_of(key(SDL_SCANCODE_1, true, true)));
    CHECK(!controls.quick_slot_of(key(SDL_SCANCODE_1, false)));
    CHECK(!controls.quick_slot_of(key(SDL_SCANCODE_W, true)));
    CHECK(!controls.quick_slot_of(mouse(1.0F, 1.0F)));

    data::Settings settings;
    settings.keys["use"] = {"1"};
    settings.keys["quick_slot_2"] = {"E", "Q"};
    Controls others(settings);
    CHECK(!others.quick_slot_of(key(SDL_SCANCODE_1, true)));
    CHECK(others.handle(key(SDL_SCANCODE_1, true)) == Controls::Command::Use);
    CHECK(others.quick_slot_of(key(SDL_SCANCODE_E, true)) == 1);
    CHECK(!others.quick_slot_of(key(SDL_SCANCODE_2, true)));
    CHECK(others.handle(key(SDL_SCANCODE_Q, true)) == Controls::Command::SwapWeapon);
}

TEST_CASE("two quick presses of a movement key ask for one roll that way") {
    using simulation::Roll;
    Controls controls{data::Settings()};
    const auto rolls = [&](SDL_Scancode scancode, std::uint64_t at_ms) {
        auto press = key(scancode, true);
        press.key.timestamp = at_ms * 1'000'000;
        controls.handle(press);
        controls.handle(key(scancode, false));
        return controls.take(frame).steering.rolls;
    };
    CHECK(!rolls(SDL_SCANCODE_W, 1000));
    CHECK(rolls(SDL_SCANCODE_W, 1299) == Roll::Forward);
    CHECK(!controls.take(frame).steering.rolls);
    CHECK(!rolls(SDL_SCANCODE_W, 1599));
    CHECK(!rolls(SDL_SCANCODE_A, 1700));
    // The other key of the same command counts as well.
    CHECK(rolls(SDL_SCANCODE_LEFT, 1800) == Roll::Left);
    CHECK(!rolls(SDL_SCANCODE_D, 1900));
    CHECK(rolls(SDL_SCANCODE_D, 2000) == Roll::Right);
    CHECK(!rolls(SDL_SCANCODE_S, 2100));
    CHECK(!rolls(SDL_SCANCODE_S, 2200));
}

TEST_CASE("a jump is asked for once, a player always runs, and a key does what the settings give it") {
    Controls controls{data::Settings()};
    controls.handle(key(SDL_SCANCODE_SPACE, true));
    auto input = controls.take(frame);
    CHECK(input.steering.jumps);
    CHECK(input.steering.runs);
    input = controls.take(frame);
    CHECK(!input.steering.jumps);
    CHECK(input.steering.runs);

    // The left button and the action key attack once per press.
    SDL_Event click{};
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_LEFT;
    CHECK(controls.handle(click) == Controls::Command::None);
    CHECK(controls.take(frame).steering.strikes);
    CHECK(!controls.take(frame).steering.strikes);
    CHECK(!controls.take(frame).steering.blocks);
    click.type = SDL_EVENT_MOUSE_BUTTON_UP;
    controls.handle(click);
    CHECK(!controls.take(frame).steering.strikes);
    // The right button and the block key ask for the guard for as long as they are down.
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_RIGHT;
    controls.handle(click);
    CHECK(!controls.take(frame).steering.strikes);
    CHECK(controls.take(frame).steering.blocks);
    click.type = SDL_EVENT_MOUSE_BUTTON_UP;
    controls.handle(click);
    CHECK(!controls.take(frame).steering.blocks);
    controls.handle(key(SDL_SCANCODE_KP_3, true));
    CHECK(controls.take(frame).steering.blocks);
    controls.handle(key(SDL_SCANCODE_KP_3, false));
    CHECK(!controls.take(frame).steering.blocks);
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    controls.handle(click);
    controls.let_go();
    CHECK(!controls.take(frame).steering.blocks);
    controls.handle(key(SDL_SCANCODE_KP_1, true));
    controls.handle(key(SDL_SCANCODE_KP_1, true, true));
    CHECK(controls.take(frame).steering.strikes);
    CHECK(!controls.take(frame).steering.strikes);

    CHECK(controls.handle(key(SDL_SCANCODE_LSHIFT, true)) == Controls::Command::Use);
    CHECK(controls.handle(key(SDL_SCANCODE_LSHIFT, true, true)) == Controls::Command::None);
    CHECK(controls.handle(key(SDL_SCANCODE_F, true)) == Controls::Command::ReadySpell);
    CHECK(controls.handle(key(SDL_SCANCODE_O, true)) == Controls::Command::Doors);
    CHECK(controls.handle(key(SDL_SCANCODE_O, true, true)) == Controls::Command::None);
    CHECK(controls.handle(key(SDL_SCANCODE_Q, true)) == Controls::Command::SwapWeapon);
    CHECK(controls.handle(key(SDL_SCANCODE_TAB, true)) == Controls::Command::CycleTarget);
    CHECK(controls.handle(key(SDL_SCANCODE_TAB, true, true)) == Controls::Command::None);
    CHECK(controls.handle(key(SDL_SCANCODE_ESCAPE, true)) == Controls::Command::Menu);
    CHECK(controls.handle(key(SDL_SCANCODE_INSERT, true)) == Controls::Command::Save);
    CHECK(controls.handle(key(SDL_SCANCODE_HOME, true)) == Controls::Command::Load);
    controls.handle(key(SDL_SCANCODE_DELETE, true));
    controls.handle(key(SDL_SCANCODE_END, true));
    controls.handle(key(SDL_SCANCODE_DELETE, false));
    controls.handle(key(SDL_SCANCODE_DELETE, true));
    CHECK(controls.take(frame).zoom == 1.0F);

    data::Settings settings;
    settings.keys["use"] = {"E"};
    settings.keys["forward"] = {"Keypad 8"};
    settings.keys["menu"] = {"Home"};
    settings.keys["back"] = {"Q"};
    settings.keys["swap_weapon"] = {"Tab"};
    settings.keys["block"] = {"O"};
    Controls others(settings);
    CHECK(others.handle(key(SDL_SCANCODE_O, true)) == Controls::Command::None);
    CHECK(others.handle(key(SDL_SCANCODE_HOME, true)) == Controls::Command::Menu);
    CHECK(others.handle(key(SDL_SCANCODE_E, true)) == Controls::Command::Use);
    CHECK(others.handle(key(SDL_SCANCODE_LSHIFT, true)) == Controls::Command::None);
    CHECK(others.handle(key(SDL_SCANCODE_TAB, true)) == Controls::Command::SwapWeapon);
    CHECK(others.handle(key(SDL_SCANCODE_Q, true)) == Controls::Command::None);
    others.handle(key(SDL_SCANCODE_W, true));
    CHECK(!others.take(frame).steering.forward);
    others.handle(key(SDL_SCANCODE_KP_8, true));
    CHECK(others.take(frame).steering.forward);
    CHECK(!others.take(frame).steering.is_running_diagonally);
    CHECK(!others.take(frame).steering.has_underwater_tilt);
    settings.fixes.run_diagonally = true;
    settings.fixes.tilt_under_water = true;
    CHECK(Controls{settings}.take(frame).steering.is_running_diagonally);
    CHECK(Controls{settings}.take(frame).steering.has_underwater_tilt);
    others.set_fixes(settings.fixes);
    CHECK(others.take(frame).steering.is_running_diagonally);
    CHECK(others.take(frame).steering.has_underwater_tilt);
    CHECK(!others.take(frame).handling.orbits);
    CHECK(!others.take(frame).handling.stiff);
    CHECK(!others.take(frame).damage_stops_healing);
    CHECK(!others.take(frame).goblin_mage_footsteps);
    CHECK(!others.take(frame).attacks_break_props);
    others.set_fixes({.orbit_camera = true,
                      .stiff_camera = true,
                      .damage_stops_healing = true,
                      .goblin_mage_footsteps = true,
                      .attacks_break_props = true});
    CHECK(others.take(frame).damage_stops_healing);
    CHECK(others.take(frame).goblin_mage_footsteps);
    CHECK(others.take(frame).attacks_break_props);
    CHECK(others.take(frame).handling.orbits);
    CHECK(others.take(frame).handling.stiff);

    settings.keys["jump"] = {"Spacebar"};
    CHECK_THROWS_WITH_AS(Controls{settings}, doctest::Contains("Spacebar"), std::runtime_error);
}

TEST_CASE("every key the importer can name is one that SDL knows") {
    for (unsigned code = 0; code < formats::first_mouse_button_code; ++code) {
        if (const auto name = importer::sdl_key_name(static_cast<std::uint8_t>(code))) {
            CAPTURE(*name);
            CHECK(SDL_GetScancodeFromName(std::string(*name).c_str()) != SDL_SCANCODE_UNKNOWN);
        }
    }
}

TEST_CASE("the mouse turns the player, or the camera round it, and the keys do so more and more") {
    Controls controls{data::Settings()};
    // The turn per mouse count: seven frame weights, each half of the one before, summed, divided by 7 and multiplied
    // by 0.8. The sensitivity gives the rest.
    constexpr float turn_per_count = 0.030003F * 0.8F * 127.0F / 64.0F / 7.0F;
    controls.handle(mouse(10.0F, -5.0F));
    controls.handle(mouse(10.0F, 0.0F));
    auto input = controls.take(frame);
    CHECK(input.steering.turn == doctest::Approx(20.0F * 50.0F * turn_per_count));
    CHECK(input.steering.turn == doctest::Approx(6.80425F));
    CHECK(input.steering.pitch == doctest::Approx(-5.0F * 25.0F * turn_per_count));
    CHECK(input.swing == 0.0F);
    CHECK(controls.take(frame).steering.turn == 0.0F);

    controls.handle(key(SDL_SCANCODE_LCTRL, true));
    controls.handle(mouse(10.0F, 0.0F));
    input = controls.take(frame);
    CHECK(input.steering.turn == 0.0F);
    CHECK(input.swing == doctest::Approx(10.0F * 50.0F * turn_per_count));
    CHECK(input.is_camera_held);
    controls.handle(key(SDL_SCANCODE_LCTRL, false));

    controls.handle(key(SDL_SCANCODE_KP_4, true));
    controls.handle(key(SDL_SCANCODE_PAGEDOWN, true));
    float turned = 0.0F;
    float pitched = 0.0F;
    for (int i = 0; i < 120; ++i) {
        input = controls.take(frame);
        turned += input.steering.turn;
        pitched += input.steering.pitch;
    }
    CHECK(turned < -300.0F);
    CHECK(turned > -384.0F);
    CHECK(pitched == doctest::Approx(-turned * 128.0F / 192.0F));
}

TEST_CASE("the options set how far the mouse turns the player, which way, and whether it looks up and down") {
    struct Turned {
        std::uint32_t sensitivity;
        float in_collectors;
        float in_steam;
    };
    // By 100 counts, in units of angle.
    constexpr std::array<Turned, 6> expected{{{0, 2.26786F, 5.83333F},
                                              {10, 6.80425F, 11.6667F},
                                              {25, 17.0106F, 29.1667F},
                                              {50, 34.0213F, 58.3333F},
                                              {100, 68.0357F, 116.667F},
                                              {4000, 68.0357F, 116.667F}}};
    for (const bool steam_version : {false, true}) {
        CAPTURE(steam_version);
        Controls controls{data::Settings(), steam_version};
        for (const auto& [sensitivity, in_collectors, in_steam] : expected) {
            CAPTURE(sensitivity);
            const float turned = steam_version ? in_steam : in_collectors;
            formats::GameOptions options;
            options.mouse_x_sensitivity = sensitivity;
            controls.set_options(options);
            controls.handle(mouse(100.0F, 0.0F));
            CHECK(controls.take(frame).steering.turn == doctest::Approx(turned));
            options = {};
            options.mouse_y_sensitivity = sensitivity;
            controls.set_options(options);
            controls.handle(mouse(0.0F, 100.0F));
            CHECK(controls.take(frame).steering.pitch == doctest::Approx(turned));
        }

        formats::GameOptions options;
        options.mouse_y_sensitivity = 50;
        const auto moved = [&] {
            controls.set_options(options);
            controls.handle(mouse(1.0F, 1.0F));
            return controls.take(frame);
        };
        const float turned = moved().steering.turn;
        CHECK(moved().steering.pitch == turned);
        options.mouse_x_inverted = true;
        CHECK(moved().steering.turn == -turned);
        CHECK(moved().steering.pitch == turned);
        options.mouse_x_inverted = false;
        options.mouse_y_inverted = true;
        CHECK(moved().steering.turn == turned);
        CHECK(moved().steering.pitch == -turned);

        // Only the Collector's Edition has the lock, and it does not hold while the camera is swung.
        options.mouse_y_locked = true;
        CHECK(moved().steering.turn == turned);
        CHECK(moved().steering.pitch == (steam_version ? -turned : 0.0F));
        controls.handle(key(SDL_SCANCODE_LCTRL, true));
        CHECK(moved().steering.pitch == -turned);
        CHECK(moved().swing == turned);
        controls.handle(key(SDL_SCANCODE_LCTRL, false));

        // The rules of the movement are about the keys alone.
        controls.set_steam_key_turning(!steam_version);
        CHECK(moved().steering.turn == turned);

        options.camera_smoothing = 80;
        CHECK(moved().handling.smoothing == (steam_version ? 50 : 80));
    }
}

TEST_CASE("each event of the mouse gives the pointer to a page once") {
    using Button = Pointer::Button;
    Pointer at_rest;
    const auto after = [&](const SDL_Event& event, bool is_over_plain_window = false) {
        const auto pointer = pointer_after(at_rest, event, is_over_plain_window);
        at_rest = pointer.value_or(at_rest).at_rest();
        return pointer;
    };
    const auto button = [](std::uint8_t which, bool down, float x, float y) {
        SDL_Event event{};
        event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.button = which;
        event.button.x = x;
        event.button.y = y;
        return event;
    };
    const auto moved_to = [](float x, float y) {
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.x = x;
        event.motion.y = y;
        return event;
    };
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.integer_y = -2;
    wheel.wheel.mouse_x = 7.0F;
    SDL_Event focus_lost{};
    focus_lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;

    // A drag, and a click within one frame.
    CHECK(after(button(SDL_BUTTON_LEFT, true, 10.0F, 20.0F))->pressed == Button::Left);
    const auto dragged = after(moved_to(30.0F, 40.0F));
    CHECK(dragged->held);
    CHECK(!dragged->pressed);
    CHECK(dragged->x == 30.0F);
    CHECK(dragged->y == 40.0F);
    const auto let_go = after(button(SDL_BUTTON_LEFT, false, 31.0F, 40.0F));
    CHECK(let_go->released == Button::Left);
    CHECK(!let_go->held);
    CHECK(let_go->x == 31.0F);
    CHECK(after(button(SDL_BUTTON_RIGHT, true, 0.0F, 0.0F))->pressed == Button::Right);
    CHECK(after(button(SDL_BUTTON_RIGHT, false, 0.0F, 0.0F))->released == Button::Right);

    const auto scrolled = after(wheel);
    CHECK(scrolled->wheel == -2);
    CHECK(scrolled->x == 7.0F);
    CHECK(after(moved_to(8.0F, 0.0F))->wheel == 0);

    // The release that comes after the focus is lost is that of no press.
    after(button(SDL_BUTTON_LEFT, true, 0.0F, 0.0F));
    CHECK(!after(focus_lost)->held);
    CHECK(!after(button(SDL_BUTTON_LEFT, false, 0.0F, 0.0F))->released);

    // Over a window of Dear ImGui a press and the wheel are for that window, and a drag goes on.
    CHECK(!after(button(SDL_BUTTON_LEFT, true, 0.0F, 0.0F), true));
    CHECK(!after(wheel, true));
    CHECK(!after(moved_to(0.0F, 0.0F), true)->held);
    after(button(SDL_BUTTON_LEFT, true, 0.0F, 0.0F));
    CHECK(after(moved_to(1.0F, 0.0F), true)->held);
    CHECK(after(button(SDL_BUTTON_LEFT, false, 1.0F, 0.0F), true)->released == Button::Left);

    CHECK(!after(button(SDL_BUTTON_MIDDLE, true, 0.0F, 0.0F)));
    CHECK(!after(key(SDL_SCANCODE_W, true)));
}

TEST_CASE("each kind of line of a description has its style in the frame") {
    using Kind = rules::DescriptionLine::Kind;
    using Style = ui::FrameLine::Style;
    constexpr std::array styles{Style::Title,       Style::GreyTitle, Style::GreenTitle, Style::BlueTitle,
                                Style::PurpleTitle, Style::Plain,     Style::Gold,       Style::Green,
                                Style::Red};
    std::vector<rules::DescriptionLine> lines;
    for (std::size_t kind = 0; kind < styles.size(); ++kind) {
        lines.push_back({"line " + std::to_string(kind), static_cast<Kind>(kind)});
    }
    const auto shown = frame_lines(lines);
    REQUIRE(shown.size() == lines.size());
    for (std::size_t i = 0; i < shown.size(); ++i) {
        CHECK(shown[i].text == lines[i].text);
        CHECK(shown[i].style == styles[i]);
        CHECK(!shown[i].is_verbatim);
    }
}

TEST_CASE("the head of Steam's windows of the character has the name, and the level, the race and the first class") {
    const std::map<std::uint32_t, std::string> strings{{1302, "GNOME"}, {1404, "THIEF"}, {5194, "lvl"}};
    data::Character character;
    character.name = "alma d'orn";
    character.race = 2;
    character.classes = {4, 7};
    character.level = 12;
    const auto lines = steam_heading(character, strings);
    CHECK(lines[0] == "Alma D'orn");
    CHECK(lines[1] == "Lvl 12 - Gnome Thief");
}

TEST_CASE("each kind of notice has its line, with its name and its numbers") {
    using Kind = simulation::Notice::Kind;
    const std::map<std::uint32_t, std::string> strings{
        {5000, "no key"},         {5001, "turns %s"},       {5005, "xp %d"},     {5006, "%s lost"},
        {5007, "%d coins (%d)"},  {5008, "%s found"},       {5009, "no room"},   {5192, "%s has coins"},
        {5222, "level %d"},       {5223, "%d bonus"},       {5224, "%d skill"},  {5245, "learned %s"},
        {5068, "to %s"},          {5069, "not known"},      {5070, "shut"},      {8907, "the pier"}};
    const auto line = [&](Kind kind) { return text_of({.kind = kind, .amount = 7}, "a thing", 90, strings); };
    CHECK(line(Kind::Item) == "a thing found");
    CHECK(line(Kind::Gold) == "7 coins (90)");
    CHECK(line(Kind::PackFull) == "no room");
    CHECK(line(Kind::Discarded) == "a thing lost");
    CHECK(line(Kind::Experience) == "xp 7");
    CHECK(line(Kind::Stolen) == "A THING HAS COINS");
    CHECK(line(Kind::KeyMissing) == "no key");
    CHECK(line(Kind::KeyUsed) == "turns a thing");
    CHECK(line(Kind::Level) == "level 7");
    CHECK(line(Kind::BonusPoints) == "7 bonus");
    CHECK(line(Kind::SkillPoints) == "7 skill");
    CHECK(line(Kind::NewSpell) == "learned a thing");
    CHECK(line(Kind::MoonBridgeDestination) == "to the pier");
    CHECK(line(Kind::MoonBridgeUnknown) == "not known");
    CHECK(line(Kind::MoonBridgeBlocked) == "shut");
}

TEST_CASE("each kind of line of a conversation has its text, with the name of its item or its number") {
    using Line = simulation::NpcScript::Line;
    const std::map<std::uint32_t, std::string> strings{
        {5086, " received"}, {5087, " gone"}, {5088, "%d coins in"}, {5089, "%d coins out"}, {5191, "xp %d"},
        {5096, "%s %d up"},   {5097, "%s %d down"}, {5098, "%s won"},     {1105, "Renown"},       {2407, "A Crest"}};
    const auto text = [&](Line::Kind kind) {
        return text_of(Line{.text = "said", .kind = kind, .number = 7}, "A thing", strings);
    };
    CHECK(text(Line::Kind::Npc) == "said");
    CHECK(text(Line::Kind::Player) == "said");
    CHECK(text(Line::Kind::ItemGiven) == "A thing received");
    CHECK(text(Line::Kind::ItemTaken) == "A thing gone");
    CHECK(text(Line::Kind::GoldGiven) == "7 coins in");
    CHECK(text(Line::Kind::GoldTaken) == "7 coins out");
    CHECK(text(Line::Kind::Experience) == "xp 7");
    CHECK(text(Line::Kind::Cleared).empty());
    // An attribute by its number from 0, with what it has come to, and a heraldry by its number.
    CHECK(text_of(Line{.kind = Line::Kind::AttributeGained, .number = 5, .value = 12}, {}, strings) == "Renown 12 up");
    CHECK(text_of(Line{.kind = Line::Kind::AttributeLost, .number = 5, .value = 11}, {}, strings) == "Renown 11 down");
    CHECK(text(Line::Kind::HeraldryGained) == "A Crest won");
}

TEST_CASE("the menu of the Collector's Edition has the hours of a saved game from 12 to 11, before and after noon") {
    const std::map<std::uint32_t, std::string> strings{{1004, "May"},
                                                       {3004, "%s%2d %4d 12:%02d night"},
                                                       {3005, "%s%2d %4d %2d:%02d noon"},
                                                       {3006, "%s%2d %4d %2d:%02d after"},
                                                       {3007, "%s%2d %4d %2d:%02d before"}};
    const auto at = [&](int hour) {
        SDL_DateTime time{};
        time.year = 2027;
        time.month = 5;
        time.day = 3;
        time.hour = hour;
        time.minute = 4;
        return date_of(time, strings);
    };
    CHECK(at(0) == "May 3 2027 12:04 night");
    CHECK(at(9) == "May 3 2027  9:04 before");
    CHECK(at(12) == "May 3 2027 12:04 noon");
    CHECK(at(23) == "May 3 2027 11:04 after");
}

TEST_CASE("the menu of Steam names a saved game by its number and its tag, with the hour, the hero, the place and the "
          "party") {
    const std::map<std::uint32_t, std::string> strings{
        {1707, "OLD MILL"},          {3040, "am"},          {3041, "pm"},
        {3044, "Day %d at %d:%02d%s"}, {3045, "Game %d - %s - %s - L %d"}, {3046, "%s (%d)"},
        {3047, "Next %d"},           {3048, "Next %d %s"}, {3049, "Game %d %s - %s - %s - L %d"},
        {3050, "(BY ITSELF)"},       {4059, "FAST ONE"}};
    data::SaveSummary save{.slot = {"", data::SaveSlot::Kind::Numbered, 12},
                           .name = {},
                           .saved_at = {},
                           .day = 3,
                           .hour = 21.25F,
                           .segment = 7,
                           .players = {{"Mira", 4}, {"Odo", 2}}};
    auto row = row_of(save, strings);
    CHECK(row.name == "Game 12");
    CHECK(row.time == "Day 3 at 9:15pm");
    CHECK(row.hero == "Mira - L 4");
    auto preview = preview_of(save, false, strings);
    CHECK(preview.name == "Game 12");
    CHECK(preview.time == row.time);
    CHECK(preview.place == "Old Mill");
    CHECK(preview.party == std::vector<std::string>{"Mira (4)", "Odo (2)"});
    CHECK(preview_of(save, true, strings).name == "Next 12");

    save.name = "gate";
    save.hour = 0.5F;
    row = row_of(save, strings);
    CHECK(row.name == "Game 12 gate");
    CHECK(row.time == "Day 3 at 12:30am");
    CHECK(preview_of(save, true, strings).name == "Next 12 gate");
    save.slot.kind = data::SaveSlot::Kind::Quick;
    CHECK(row_of(save, strings).name == "Fast One");
    save.slot.kind = data::SaveSlot::Kind::Autosave;
    CHECK(row_of(save, strings).name == "(BY ITSELF)");
}

TEST_CASE("the message box names the file that does not load, and not one of another version") {
    const std::map<std::uint32_t, std::string> strings{{3001, "No way in~%s"}, {3002, "Too new"}};
    const std::filesystem::path file = "saves/abc/quick.json";
    CHECK(text_of(formats::FormatError("damaged"), file, strings) == "No way in~quick.json");
    CHECK(text_of(data::SaveVersionError("version 9"), file, strings) == "Too new");
}

RELEASE_TEST_CASE("game data: the play scene has the player go about with the camera behind it") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        for (const auto& level : {std::optional<std::string>("Inn21"), std::optional<std::string>()}) {
            CAPTURE(level.value_or("the overworld"));
            Start start = quiet();
            start.level = level;
            start.blocked_doors_try_again = false;
            const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, start);
            const auto drawn = [&] {
                return target.render(
                    [&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                    play->clear_colour()).rgba;
            };
            const auto placed = play->player().movement.feet();
            play->advance(frame, {});
            CHECK(!play->player().movement.is_airborne());
            CHECK(length(play->player().movement.feet() - placed) < 40.0F);
            const auto from = play->player().movement.feet();
            const auto behind = [&] {
                const auto offset = play->player().movement.feet() - play->camera().position();
                const float heading = play->player().movement.heading() * 6.2831853F / 1024.0F;
                return offset.x * std::sin(heading) + offset.z * std::cos(heading);
            };
            CHECK(behind() > 500.0F);
            CHECK(behind() < 2500.0F);
            const auto before = drawn();

            Controls::Input input;
            input.steering.forward = true;
            for (int i = 0; i < 45; ++i) {
                play->advance(frame, input);
            }
            CHECK(length(play->player().movement.feet() - from) > 1000.0F);
            CHECK(behind() > 500.0F);
            CHECK(behind() < 2600.0F);
            CHECK(drawn() != before);

            const auto* playing = play->player().playing().find(model::Playback::Role::Base);
            REQUIRE(playing != nullptr);
            CHECK(playing->number != 0);

            const auto saved = play->save();
            const auto feet = play->player().movement.feet();
            const float faced = play->player().movement.heading();
            CHECK(saved.level == (level ? play->level()->place->number : 0));
            const auto json = saved.serialize();
            play->load(data::Save::parse(std::as_bytes(std::span(json))));
            CHECK(length(play->player().movement.feet() - feet) < 40.0F);
            CHECK(play->player().movement.heading() == faced);
            CHECK(play->save().flags == saved.flags);
            auto elsewhere = saved;
            elsewhere.steam_version = !saved.steam_version;
            CHECK_THROWS_AS(play->load(elsewhere), data::SaveVersionError);
            elsewhere = saved;
            elsewhere.segment = 63;
            elsewhere.level = 1;
            CHECK_THROWS_AS(play->load(elsewhere), std::runtime_error);
            CHECK(play->save().players == saved.players);

            play->move_doors();
            play->advance(frame, {});
            CHECK(std::as_const(*play).simulation().doors().are_open() == level.has_value());
            // Using the inn's exit runs an event that sends the player to the overworld. The player backs towards it
            // until the use key finds it.
            if (level) {
                const float heading = play->player().movement.heading();
                REQUIRE(play->level() != nullptr);
                const auto inn = play->level()->place;
                const auto walk_to_door = [&](const Controls::Input& walking) {
                    CHECK(!play->interaction_target().prop);
                    for (int i = 0; i < 300 && !play->interaction_target().prop; ++i) {
                        play->advance(frame, walking);
                    }
                    REQUIRE(play->interaction_target().prop);
                };
                Controls::Input backwards;
                backwards.steering.back = true;
                walk_to_door(backwards);
                play->use_interaction_target();
                play->advance(frame, {});
                CHECK(play->level() == nullptr);
                CHECK(play->player().movement.heading() == heading);
                play->advance(frame, {});
                CHECK(!play->player().movement.is_airborne());
                CHECK(drawn() != before);
                // It faces the inn out there as it did the room, and the door takes it back in.
                walk_to_door(input);
                play->use_interaction_target();
                play->advance(frame, {});
                REQUIRE(play->level() != nullptr);
                CHECK(play->level()->place == inn);
                play->advance(frame, {});
                CHECK(!play->player().movement.is_airborne());
            } else {
                // On the overworld nothing is in the camera's way here.
                input = {};
                input.zoom = -100.0F;
                play->advance(frame, input);
                input.zoom = 0.0F;
                for (int i = 0; i < 180; ++i) {
                    play->advance(frame, input);
                }
                CHECK(behind() > 5000.0F);
            }
            CHECK(graphics->validation_messages() == 0);
        }
    }
}

RELEASE_TEST_CASE("game data: in the play scene the goblin by Fargrove's gate comes out of the bush that he waits in") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        // The first place that his script sends him to, and the player beside it.
        const formats::Vec3 place{10258.0F * 102.4F, 0.0F, 13418.0F * 102.4F};
        auto save = play->save();
        save.players.front().position = {place.x - 1200.0F, 0.0F, place.z - 1200.0F};
        save.flags.push_back({0, 6, 1});
        play->load(save);
        const auto actors = std::as_const(*play).simulation().actors();
        const auto goblin = std::ranges::find(actors, 330U, [](const auto& actor) { return actor.creature.object; });
        REQUIRE(goblin != actors.end());
        const auto away = [&] {
            const auto at = goblin->life.position();
            return std::hypot(at.x - place.x, at.z - place.z);
        };
        float nearest = away();
        CHECK(nearest > 3000.0F);
        for (int i = 0; i < 12 * 30; ++i) {
            play->advance(1.0F / 30.0F, {});
            nearest = std::min(nearest, away());
        }
        CHECK(nearest < 1024.0F);
    }
}

RELEASE_TEST_CASE("game data: the play scene starts with a player character, and another can take its place") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        const bool steam = game.install.is_steam_version();
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto first = play->character();
        CHECK(first.name == "Adventurer");
        CHECK(first.race == 0);
        CHECK(!first.is_female);
        CHECK(first.classes == std::array<std::int8_t, 5>{1, 0, 0, 0, 0});
        CHECK(first.heraldries == 1);
        CHECK(first.attributes == std::array<std::int16_t, 6>{15, 12, 13, 12, 14, 10});
        CHECK(first.hit_points == 48);
        CHECK(first.points == (steam ? 0 : 10000));
        CHECK((first.attribute_points >= 6) == steam);
        CHECK(first.skills.empty() == !steam);
        CHECK(first.quests[82] == (steam ? 1 : 0));
        CHECK(play->player().body_type() == 30);
        CHECK(first.id.empty());
        auto saved = play->save();
        const auto id = play->character().id;
        CHECK(data::is_character_id(id));
        CHECK(play->save() == saved);

        auto elf = first;
        elf.name = "Elwen";
        elf.race = 1;
        elf.is_female = true;
        elf.carried = {{120, 1, false}};
        elf.quests[83] = 1;
        elf.dialogue_states[37].flags = 2;
        const auto feet = play->player().movement.feet();
        play->begin_game(rules::Choice{"Brom", 2, false, 4, 3, {1, 2, 3}, true});
        CHECK(play->character().look == data::Look{1, 2, 3});
        CHECK(play->character().is_right_handed);
        CHECK(play->character().name == "Brom");
        CHECK(play->character().id.empty());
        CHECK(play->character().classes.front() == 4);
        CHECK(play->character().heraldries == 8);
        CHECK(play->player().body_type() == 49);
        CHECK_THROWS_AS(play->begin_game(rules::Choice{"Nobody", 8}), std::out_of_range);
        CHECK(play->character().name == "Brom");
        play->play_as(elf);
        CHECK(play->character() == elf);
        CHECK(play->player().body_type() == 66);
        CHECK(length(play->player().movement.feet() - feet) < 40.0F);
        const auto json = play->save().serialize();
        elf.id = play->character().id;
        CHECK(data::is_character_id(elf.id));
        CHECK(elf.id != id);
        saved.day = 3;
        play->load(saved);
        CHECK(play->save().day == 3);
        CHECK(play->character() == saved.players.front().character);
        CHECK(play->character().id == id);
        play->load(data::Save::parse(std::as_bytes(std::span(json))));
        CHECK(play->character() == elf);
        CHECK(play->player().body_type() == 66);

        // Only the Steam version tells the player of a level.
        auto grown = first;
        grown.experience = play->growth().experience_of_level(3).shown;
        play->play_as(grown);
        play->take_notices();
        play->advance(frame, {});
        play->open_character_page();
        CHECK(play->character().level == 3);
        using Notice = simulation::Notice;
        auto told = play->take_notices();
        CHECK(std::ranges::count(told, Notice::Kind::NewSpell, &Notice::kind) ==
              std::ranges::count(told, Notice::Kind::Item, &Notice::kind));
        std::erase_if(told, [](const Notice& notice) {
            return notice.kind == Notice::Kind::NewSpell || notice.kind == Notice::Kind::Item;
        });
        const std::vector<Notice> level_notices{
            {.kind = Notice::Kind::Level, .amount = 2},       {.kind = Notice::Kind::BonusPoints, .amount = 3},
            {.kind = Notice::Kind::SkillPoints, .amount = 3}, {.kind = Notice::Kind::Level, .amount = 3},
            {.kind = Notice::Kind::BonusPoints, .amount = 3}, {.kind = Notice::Kind::SkillPoints, .amount = 3}};
        CHECK(told == (steam ? level_notices : std::vector<Notice>{}));

        // A saved game without a character, as older saves have.
        saved.players.front().character.reset();
        play->load(saved);
        CHECK(play->character().name == "Adventurer");
        CHECK(play->player().body_type() == 30);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a new game begins as the first one did, whatever the one before came "
                  "to") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        Start start = quiet();
        start.hour = 9.0F;
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, start);
        const auto feet = play->player().movement.feet();
        const auto heading = play->player().movement.heading();
        const auto camera = play->camera().position();
        const auto at_start = play->save();

        const rules::Choice mage{.name = "Brom", .first_class = 2};
        const auto check_start = [&] {
            CHECK(play->day() == 1);
            CHECK(play->hour() == 9.0F);
            CHECK(play->level() == nullptr);
            CHECK(play->player().movement.feet() == feet);
            CHECK(play->player().movement.heading() == heading);
            CHECK(length(play->camera().position() - camera) < 1.0F);
            CHECK(!play->is_over());
            CHECK(!play->player().dead());
            CHECK(play->talk() == nullptr);
            CHECK(play->said().empty());
            CHECK(play->spoken_lines().overhead() == nullptr);
            CHECK(play->searched() == nullptr);
            CHECK(play->lock() == nullptr);
            CHECK(!play->has_ready_spell());
            CHECK(!play->player().to_target().foe);
            CHECK(play->take_notices().empty());
            CHECK(play->take_hit_reports().empty());
            CHECK(play->take_sounds().empty());
            CHECK(!play->take_shown_quest());
            CHECK(!play->take_shown_text());
            CHECK(play->cast_again() == rules::Refusal::None);
            CHECK(!play->player().casting().progress());
            const auto now = play->save();
            CHECK(now.flags == at_start.flags);
            CHECK(now.segments == at_start.segments);
            CHECK(now.players.front().character->name == "Brom");
        };
        play->begin_game(mage);
        check_start();

        // On the overworld, by the goblins that attack, and once the player has died of them.
        auto later = play->save();
        later.day = 3;
        later.hour = 20.0F;
        later.flags.push_back({0, 7, 1});
        later.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        play->load(later);
        const auto spells = play->spells();
        REQUIRE(!spells.empty());
        play->cast(spells.front().place);
        Controls::Input input;
        input.zoom = 5.0F;
        for (int i = 0; i < 60 * 60 && !play->player().dead(); ++i) {
            play->advance(frame, input);
        }
        REQUIRE(play->player().dead());
        play->begin_game(mage);
        check_start();

        // The difficulty of the monsters is that of the settings as the game begins.
        constexpr int hard = 3;
        play->set_encounters(start.random_encounters, hard);
        CHECK(play->save().segments == at_start.segments);
        play->begin_game(mage);
        CHECK(play->save().segments != at_start.segments);
        play->set_encounters(start.random_encounters, start.monster_difficulty);

        // In a level of another segment, whose event ends the game.
        constexpr std::size_t last_segment = 14;
        constexpr std::int32_t farewell = 6;
        const auto level = game.levels.load(assets::LevelPlace{last_segment, 1});
        later.segment = last_segment;
        later.level = 1;
        later.flags.push_back({last_segment, farewell, 1});
        later.players.front().position =
            level.navigation.nodes.front().position * level::world_units_per_level_unit;
        play->load(later);
        CHECK(play->level() != nullptr);
        for (int i = 0; i < 180 && !play->is_over(); ++i) {
            play->advance(frame, {});
        }
        REQUIRE(play->is_over());
        play->begin_game(mage);
        check_start();
        play->advance(frame, {});
        CHECK(!play->is_over());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene the quest log ends a quest as it opens, and in Steam it lists it a last "
                  "time") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        using Quests = std::vector<std::uint8_t>;
        auto character = play->character();
        character.quests = {};
        character.quests[4] = 1;
        character.quests[66] = 1;
        character.quests[68] = 2;
        play->play_as(character);
        CHECK(play->open_quest_log() == (game.install.is_steam_version() ? Quests{4, 66, 68} : Quests{66, 68}));
        CHECK(play->character().quests[4] == 2);
        CHECK(play->open_quest_log() == Quests{66, 68});

        auto save = play->save();
        save.flags.push_back({0, 3, 1});
        play->load(save);
        CHECK(play->open_quest_log() == Quests{66});
    }
}

RELEASE_TEST_CASE("game data: in the play scene the messenger gives the letter once, and with it the guard of "
                  "Fargrove sends the player away") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        const bool steam = game.install.is_steam_version();
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        std::vector<std::string> heard;
        const auto wait = [&] {
            for (int i = 0; i < 3; ++i) {
                play->advance(frame, {});
                for (const auto& [speaker, file] : play->spoken_lines().started()) {
                    heard.push_back(formats::lower(file.filename().string()));
                }
            }
        };
        const auto go_near = [&](const formats::Vec3& place) {
            auto save = play->save();
            save.players.front().position = place;
            play->load(save);
            wait();
        };
        const auto speak_to = [&](std::int32_t script) {
            stand_before(*play, script);
            wait();
            play->use_interaction_target();
            wait();
        };
        const auto sent_away = [&] {
            const auto flags = play->save().flags;
            return std::ranges::find(flags, data::Save::Flag{0, 6, 1}) != flags.end();
        };
        const formats::Vec3 start = play->player().movement.feet();
        // Beside the place where the goblin first shows himself.
        const formats::Vec3 by_gate{10258.0F * 102.4F - 1200.0F, 0.0F, 13418.0F * 102.4F - 1200.0F};

        // Without the letter the guard has nothing to say.
        go_near(by_gate);
        speak_to(87);
        CHECK(play->talk() == nullptr);
        play->end_talk();
        wait();
        CHECK(!sent_away());

        go_near(start);
        speak_to(37);
        REQUIRE(play->talk() != nullptr);
        CHECK(play->said().size() == 1);
        // In Steam those go about whom the player has not spoken to.
        CHECK(is_anybody_moving(*play) == steam);
        CHECK(std::ranges::find(heard, "ec000200_037.wav") != heard.end());
        using Topic = simulation::NpcScript::Topic;
        // The last that he spoke of comes first.
        CHECK(play->talk()->topics == std::vector<Topic>{{"Temple Of The Circene", Topic::Kind::New},
                                                         {"Celestial Order", Topic::Kind::New},
                                                         {"Letter", Topic::Kind::New}});
        CHECK(!play->character().carries(120));
        auto with_letter = play->character().carried;
        with_letter.push_back(
            {.item = 120, .slot = steam ? std::optional<std::uint16_t>(data::PackSlot::Keys) : std::nullopt});
        const auto earlier_sound_count = heard.size();
        play->ask("Letter");
        wait();
        // The answer cuts off the greeting.
        CHECK(heard.size() == earlier_sound_count + 1);
        // The topic that the player asked about, the letter, and the answer.
        const auto kinds = [&] {
            std::vector<simulation::NpcScript::Line::Kind> said;
            std::ranges::transform(play->said(), std::back_inserter(said), &simulation::NpcScript::Line::kind);
            return said;
        };
        using enum simulation::NpcScript::Line::Kind;
        CHECK(kinds() == std::vector{Npc, Player, ItemGiven, Npc});
        CHECK(play->said()[2].number == 120);
        CHECK(play->character().quests[82] == (steam ? 2 : 0));
        CHECK(play->character().quests[83] == (steam ? 1 : 0));
        CHECK(play->take_shown_quest() == (steam ? std::optional(83) : std::nullopt));
        play->ask("Letter");
        wait();
        CHECK(kinds() == std::vector{Npc, Player, ItemGiven, Npc, Player, Npc});
        CHECK(play->character().carried == with_letter);
        play->end_talk();
        wait();
        CHECK(play->talk() == nullptr);
        CHECK(!play->overhead_texts().empty());

        // He does not give a second letter to a player who comes back, also in a saved game.
        speak_to(37);
        REQUIRE(play->talk() != nullptr);
        play->ask("Letter");
        wait();
        CHECK(play->character().carried == with_letter);

        go_near(by_gate);
        speak_to(87);
        REQUIRE(play->talk() != nullptr);
        CHECK(play->said().size() == 1);
        CHECK(!sent_away());
        const auto guard_sound_count = heard.size();
        play->end_talk();
        wait();
        CHECK(play->talk() == nullptr);
        CHECK(sent_away());
        // "Be off with you!" does not wait for what he was saying.
        CHECK(heard.size() == guard_sound_count + 1);

        // What the scripts of NPCs remember for the world is in a saved game, and its timers run on in play.
        auto remembering = play->save();
        remembering.script_state.npc_bits[26] = 8;
        remembering.script_state.global_flags[1] = 1;
        remembering.script_state.timers[31] = 30.0F;
        play->load(remembering);
        wait();
        const auto remembered = play->save().script_state;
        CHECK(remembered.npc_bits[26] == 8);
        CHECK(remembered.global_flags[1] == 1);
        CHECK(remembered.timers[31] < 30.0F);
        CHECK(remembered.timers[31] > 29.0F);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene the gate of the sewer goes up when the goblins attack, and the lever "
                  "behind it takes the player down there") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto there = [&]() -> const simulation::Simulation& { return std::as_const(*play).simulation(); };
        // Places the player at `place`, facing from the gate into the hall.
        const auto go_near = [&](const formats::Vec3& place, bool with_attack) {
            auto save = play->save();
            save.players.front().position = place;
            save.players.front().heading = 512.0F;
            if (with_attack) {
                save.flags.push_back({0, 7, 1});
            }
            play->load(save);
            play->advance(frame, {});
        };
        const auto wait = [&] {
            for (int i = 0; i < 90; ++i) {
                play->advance(frame, {});
            }
        };
        // Prop 331, and prop 25 on a wall of the hall behind it.
        const formats::Vec3 gate{1074438.0F, 0.0F, 1352257.0F};
        const formats::Vec3 lever{1070453.0F, 0.0F, 1332444.0F};
        const formats::Vec3 outside = gate + formats::Vec3{0.0F, 0.0F, 3000.0F};
        const auto in_gateway = [&] {
            const auto& player = play->player().movement;
            const auto all = there().obstacles().around(0, player.body(), {gate.x, player.feet().y, gate.z},
                                                        simulation::Walk::max_step_height, 0.0F);
            return std::ranges::count(all, false, &simulation::Obstacle::alive);
        };

        go_near(outside, false);
        wait();
        CHECK(there().prop_offset(331) == formats::Vec3{});
        CHECK(in_gateway() > 0);

        // Whether something was heard within 100 units of `place` on the map since the last call.
        const auto heard_at = [&](const formats::Vec3& place) {
            return std::ranges::any_of(play->take_sounds(), [&](const auto& sound) {
                return sound.from && std::hypot(sound.from->x - place.x, sound.from->z - place.z) < 100.0F;
            });
        };
        CHECK(!heard_at(gate));
        go_near(outside, true);
        wait();
        CHECK(there().prop_offset(331) == formats::Vec3{0.0F, 2048.0F, 0.0F});
        CHECK(heard_at(gate));
        CHECK(in_gateway() == 0);

        // A saved game keeps the player on the floor of the hall, which is a prop, far over the ground.
        const formats::Vec3 by_lever = lever + formats::Vec3{0.0F, 0.0F, 1500.0F};
        const auto roof = there().obstacles().surface_at(by_lever.x, by_lever.z, 0.0F);
        REQUIRE(roof);
        const auto floor = there().obstacles().surface_at(by_lever.x, by_lever.z, *roof - 1.0F);
        REQUIRE(floor);
        go_near({by_lever.x, *floor, by_lever.z}, false);
        CHECK(play->player().movement.feet().y == doctest::Approx(*floor));
        go_near(play->player().movement.feet(), false);
        CHECK(play->player().movement.feet().y == doctest::Approx(*floor));
        CHECK(play->level() == nullptr);

        play->use_interaction_target();
        // The event of the lever sets its switch back off at once, so that the lever is not seen to move.
        play->advance(frame, {});
        play->advance(frame, {});
        CHECK(heard_at(lever));
        const auto props = there().props();
        const auto pulled = std::ranges::find(props, 25U, [](const auto& prop) { return prop.prop().object; });
        REQUIRE(pulled != props.end());
        CHECK(!pulled->on());
        CHECK(pulled->playing() == nullptr);
        CHECK(play->level() == nullptr);
        wait();
        REQUIRE(play->level() != nullptr);
        CHECK(play->level()->place == assets::LevelPlace{44, 1});
    }
}

RELEASE_TEST_CASE("game data: the opening of the play scene goes from the messenger to the attack of the goblins "
                  "with nothing but running and talking") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto there = [&]() -> const simulation::Simulation& { return std::as_const(*play).simulation(); };
        const auto with_object = [&](std::uint32_t object) {
            const auto actors = there().actors();
            const auto found = std::ranges::find(actors, object, [](const auto& actor) { return actor.creature.object; });
            REQUIRE(found != actors.end());
            return found;
        };
        const auto with_script = [&](std::int32_t script) {
            const auto actors = there().actors();
            const auto found = std::ranges::find_if(actors, [&](const auto& actor) {
                return actor.life.script() != nullptr && actor.life.script()->number() == script;
            });
            REQUIRE(found != actors.end());
            return found;
        };
        const auto flag_is_set = [&](std::int32_t number) {
            const auto flags = play->save().flags;
            return std::ranges::find(flags, data::Save::Flag{0, number, 1}) != flags.end();
        };
        const auto away_from = [&](const formats::Vec3& place) {
            const auto feet = play->player().movement.feet();
            return std::hypot(place.x - feet.x, place.z - feet.z);
        };
        const auto wait = [&](float seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60.0F); ++i) {
                play->advance(frame, {});
            }
        };
        const auto run_towards = [&](const formats::Vec3& place) {
            const auto feet = play->player().movement.feet();
            const float wanted = std::atan2(place.x - feet.x, place.z - feet.z) * 1024.0F / 6.2831853F;
            const float turn = std::remainder(wanted - play->player().movement.heading(), 1024.0F);
            Controls::Input input;
            input.steering.turn = std::clamp(turn, -24.0F, 24.0F);
            input.steering.forward = std::abs(turn) < 96.0F;
            input.steering.runs = true;
            play->advance(frame, input);
        };
        const auto run_to = [&](const formats::Vec3& place, float near, float seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60.0F) && away_from(place) > near; ++i) {
                run_towards(place);
            }
            return away_from(place) <= near;
        };

        REQUIRE(run_to(with_script(37)->life.position(), 1000.0F, 20.0F));
        play->use_interaction_target();
        wait(0.1F);
        REQUIRE(play->talk() != nullptr);
        play->ask("Letter");
        wait(0.1F);
        play->ask("Letter");
        wait(0.1F);
        const bool steam = game.install.is_steam_version();
        if (steam) {
            for (int i = 0; i < 1200 && play->talk() != nullptr; ++i) {
                run_towards(with_script(87)->life.position());
            }
            const float away = away_from(with_script(37)->life.position());
            CHECK(play->talk() == nullptr);
            CHECK(away > 4096.0F);
            CHECK(away < 5120.0F);
        } else {
            play->end_talk();
        }
        CHECK(play->character().carries(120));

        // The guard stands behind the gate of the town, and speaks through it.
        REQUIRE(run_to(with_script(87)->life.position(), 2200.0F, 60.0F));
        play->use_interaction_target();
        wait(0.1F);
        for (int i = 0; i < 10 && play->talk() != nullptr; ++i) {
            play->end_talk();
            wait(0.1F);
        }
        wait(0.5F);
        REQUIRE(flag_is_set(6));

        // Saving and loading on the way changes nothing that follows.
        const auto json = play->save().serialize();
        play->load(data::Save::parse(std::as_bytes(std::span(json))));
        CHECK(play->character().carries(120));

        // The goblin waits for the player at each place that he leads it to. At the last one he calls the others, for
        // whom the gate of the sewer goes up.
        const auto goblin = with_object(330);
        const auto gate_is_up = [&] { return there().prop_offset(331) == formats::Vec3{0.0F, 2048.0F, 0.0F}; };
        for (int i = 0; i < 60 * 60 && there().prop_offset(331) == formats::Vec3{}; ++i) {
            if (away_from(goblin->life.position()) > 1200.0F) {
                run_towards(goblin->life.position());
            } else {
                play->advance(frame, {});
            }
        }
        CHECK(flag_is_set(7));
        wait(1.5F);
        CHECK(gate_is_up());
        const auto gate_at = 1352257.0F;
        const auto is_any_out = [&] {
            return std::ranges::any_of(std::array{333U, 334U, 335U, 336U}, [&](std::uint32_t object) {
                return with_object(object)->life.position().z > gate_at + 1024.0F;
            });
        };
        CHECK(!is_any_out());
        for (int i = 0; i < 10 && !is_any_out(); ++i) {
            wait(1.0F);
        }
        CHECK(is_any_out());
    }
}

RELEASE_TEST_CASE("game data: in the play scene the goblins of the opening strike a player that waits for them dead, "
                  "and nobody else strikes it") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const int full_health = play->max_hit_points();
        CHECK(full_health > 20);
        CHECK(play->character().hit_points == full_health);
        const auto wait = [&](float seconds, const Controls::Input& input = {}) {
            for (int i = 0; i < static_cast<int>(seconds * 60.0F); ++i) {
                play->advance(frame, input);
            }
        };
        // Beside the messenger, where a new game begins.
        wait(10.0F);
        CHECK(play->character().hit_points == full_health);

        // In front of the sewer gate, prop 331, with the state set that makes the goblins attack.
        auto before_gate = play->save();
        before_gate.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        before_gate.flags.push_back({0, 7, 1});
        play->load(before_gate);
        int losses = 0;
        for (float waited = 0.0F; !play->player().dead(); waited += 0.5F) {
            REQUIRE(waited < 120.0F);
            const int before = play->character().hit_points;
            wait(0.5F);
            losses += play->character().hit_points < before ? 1 : 0;
        }
        CHECK(play->character().hit_points == 0);
        CHECK(losses > 3);

        // After the knockback of the last hit, a dead player does not move and saves no game, and loading a saved game
        // brings it back.
        wait(1.5F);
        const auto fell_at = play->player().movement.feet();
        Controls::Input forward;
        forward.steering.forward = true;
        wait(2.0F, forward);
        CHECK(play->player().movement.feet().x == fell_at.x);
        CHECK(play->player().movement.feet().z == fell_at.z);
        CHECK_THROWS(play->save());
        play->load(before_gate);
        CHECK(!play->player().dead());
        CHECK(play->character().hit_points == full_health);
    }
}

RELEASE_TEST_CASE(
    "game data: in the play scene a new character holds the shield of its kit up, and goes on behind it") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto plays_after = [&](float seconds, const Controls::Input& input) {
            for (int i = 0; i < static_cast<int>(seconds * 60.0F); ++i) {
                play->advance(frame, input);
            }
            const auto* base = play->player().playing().find(model::Playback::Role::Base);
            REQUIRE(base != nullptr);
            return static_cast<int>(base->number);
        };
        CHECK(rules::CombatRules(game.install.is_steam_version())
                  .player_fighter(play->character(), game.tables.items)
                  .shield > 0);
        // Each step presses block anew, as the guard of the Collector's Edition drops after a second or two.
        const auto behind_new_guard = [&](Controls::Input input) {
            plays_after(0.05F, {});
            input.steering.blocks = true;
            return plays_after(0.6F, input);
        };
        Controls::Input going;
        CHECK(behind_new_guard(going) == 21);
        CHECK(play->player().guards());
        going.steering.forward = true;
        CHECK(behind_new_guard(going) == 45);
        going = {};
        going.steering.right = true;
        CHECK(behind_new_guard(going) == 28);
        going = {};
        going.steering.back = true;
        CHECK(behind_new_guard(going) == 29);
        // There is no enemy beside the messenger, so a player without a raised guard stands at ease.
        const bool stays_up = game.install.is_steam_version();
        Controls::Input held;
        held.steering.blocks = true;
        CHECK(plays_after(1.6F, held) == (stays_up ? 21 : 0));
        CHECK(play->player().guards() == stays_up);
        CHECK(plays_after(0.3F, {}) == 0);
        CHECK(!play->player().guards());
    }
}

RELEASE_TEST_CASE(
    "game data: in the play scene a goblin's attack at the raised shield of a new character throws sparks, "
    "and costs no hit points") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        auto save = play->save();
        save.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        save.players.front().character->hit_points = 30000;
        save.flags.push_back({0, 7, 1});
        play->load(save);
        const auto& simulation = std::as_const(*play).simulation();
        const auto is_shield_effect = [](const auto& effect) { return effect.shield.has_value(); };
        const auto nearest_foe = [&] {
            const auto feet = play->player().movement.feet();
            const simulation::Actor* nearest = nullptr;
            for (const auto& actor : simulation.actors()) {
                if (actor.life.fights() && (nearest == nullptr || length(actor.life.position() - feet) <
                                                                      length(nearest->life.position() - feet))) {
                    nearest = &actor;
                }
            }
            return nearest;
        };
        bool sparked = false;
        for (float waited = 0.0F; !sparked; waited += frame) {
            REQUIRE(waited < 60.0F);
            const auto& player = play->player();
            Controls::Input input;
            // After the guard drops by itself, raising it takes a new press.
            input.steering.blocks = player.guards() || std::fmod(waited, 0.1F) < 0.05F;
            if (const auto* foe = nearest_foe()) {
                input.steering.turn =
                    std::remainder(simulation::heading_towards(player.movement.feet(), foe->life.position()) -
                                       player.movement.heading(),
                                   1024.0F);
            }
            const auto before = play->character().hit_points;
            const auto emitting = play->effects()->emitting();
            play->advance(frame, input);
            const auto effects = simulation.effect_launches();
            sparked = std::ranges::any_of(effects, is_shield_effect);
            if (sparked && effects.size() == 1) {
                CHECK(play->character().hit_points == before);
                CHECK(play->effects()->emitting() > emitting);
            }
        }
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene the messenger and the guard of Fargrove take no damage from a player's "
                  "attacks, and only tell them off") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const formats::Vec3 by_gate{10258.0F * 102.4F - 1200.0F, 0.0F, 13418.0F * 102.4F - 1200.0F};
        const auto struck = [&](std::int32_t script, std::string_view answer) {
            CAPTURE(script);
            stand_before(*play, script);
            const auto actors = std::as_const(*play).simulation().actors();
            const auto whom = std::ranges::find_if(actors, [&](const auto& actor) {
                return actor.life.script() != nullptr && actor.life.script()->number() == script;
            });
            REQUIRE(whom != actors.end());
            bool answered = false;
            for (float fought = 0.0F; fought < 4.0F; fought += frame) {
                Controls::Input input;
                input.steering.strikes = true;
                play->advance(frame, input);
                const auto texts = play->overhead_texts();
                answered = answered || std::ranges::find(texts, answer, &Play::OverheadText::text) != texts.end();
            }
            CHECK(!whom->life.behaviour().provoked);
            CHECK(!whom->life.fights());
            CHECK(!whom->life.dead());
            return answered;
        };
        CHECK(struck(37, "I mean you no harm!"));
        auto save = play->save();
        save.players.front().position = by_gate;
        play->load(save);
        play->advance(frame, {});
        CHECK(struck(87, "Do not raise your sword against me, knave!"));
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a new character strikes the goblins of the opening dead with the "
                  "weapon of its kit, which bleed, stagger and are knocked down, and earns what they are worth") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        // The starting fighter wears its kit and holds the kit's weapon in one hand.
        const auto worn = std::ranges::count_if(play->character().carried, [](const auto& each) { return each.worn; });
        CHECK(worn >= 5);
        CHECK(worn < std::ssize(play->character().carried));
        const auto* held = rules::weapon_in_hand(play->character(), game.tables.items);
        REQUIRE(held != nullptr);
        CHECK(held->reach > 0);
        CHECK(play->player().style() == 1);
        // The worn kit items give it armour.
        const rules::CombatRules combat_rules(game.install.is_steam_version());
        CHECK(combat_rules.player_fighter(play->character(), game.tables.items).armour > 0);
        // In front of the sewer gate with the state that makes the goblins attack, and with enough hit points to
        // outlast them.
        auto before_gate = play->save();
        before_gate.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        before_gate.players.front().character->hit_points = 30000;
        before_gate.flags.push_back({0, 7, 1});
        play->load(before_gate);
        const auto actors = std::as_const(*play).simulation().actors();
        const auto dead = [&] {
            return std::ranges::count_if(actors, [](const auto& actor) { return actor.life.dead(); });
        };
        REQUIRE(dead() == 0);
        constexpr std::size_t goblin = 20;
        // A goblin approaches with a full-body animation, with nothing held on its upper body.
        const auto& combat_walks = game.tables.actions.plays(level::creature_action::combat_walk, goblin);
        REQUIRE(combat_walks.size() == 1);
        CHECK(combat_walks.front().mode == data::ActionTable::PlaybackMode::Loop);
        CHECK(combat_walks.front().animation == std::optional<std::uint8_t>(46));
        // The animations seen of the player's three-swing combo and of a goblin's two chops.
        std::set<int> swung;
        std::set<int> chopped;
        using Role = model::Playback::Role;
        const auto layer_of = [](const model::Playback* playback, Role role) {
            return playback != nullptr ? playback->find(role) : nullptr;
        };
        const auto over = [&](const model::Playback* playback) {
            const auto* layer = layer_of(playback, Role::Overlay);
            return layer != nullptr ? int{layer->number} : -1;
        };
        // The goblins' full-body animations, when each was knocked down, and who has bled.
        std::set<int> done;
        std::vector<std::optional<double>> fell(actors.size());
        std::set<std::uint32_t> bled;
        bool shows_kill = false;
        float fought = 0.0F;
        for (; dead() < 3; fought += frame) {
            REQUIRE(fought < 240.0F);
            strike_at_nearest(*play, goblin);
            shows_kill = shows_kill || std::ranges::any_of(play->take_hit_reports(), [](const auto& report) {
                return report.by == level::player_number && report.amount > 0 && report.left == 0;
            });
            swung.insert(over(&play->player().playing()));
            for (std::size_t i = 0; i < actors.size(); ++i) {
                const auto& actor = actors[i];
                if (actor.creature.body_type != goblin) {
                    continue;
                }
                chopped.insert(over(actor.playing()));
                // No goblin has a `OverlayLoop` layer in any frame.
                CHECK(layer_of(actor.playing(), Role::OverlayLoop) == nullptr);
                const auto* base = layer_of(actor.playing(), Role::Base);
                if (base == nullptr) {
                    continue;
                }
                done.insert(base->number);
                if (actor.life.dead() && actor.is_seen()) {
                    CHECK((base->number == 50 || base->number == 51 || base->number == 55 || base->number == 56));
                }
                constexpr int on_back = 41;
                if (base->number == on_back) {
                    fell[i] = base->started;
                }
                // A goblin that was knocked down starts no chop for 1.75 seconds.
                const auto* chop = layer_of(actor.playing(), Role::Overlay);
                if (fell[i] && chop != nullptr && chop->started > *fell[i]) {
                    CHECK(chop->started - *fell[i] >= 1.75 - 2.0 * double{frame});
                }
            }
            REQUIRE(play->effects() != nullptr);
            for (const auto& effect : play->effects()->launched()) {
                const bool is_blood = std::ranges::find(simulation::kinds_of_blood, effect.kind.number) !=
                                      simulation::kinds_of_blood.end();
                if (is_blood && effect.bound.target) {
                    bled.insert(*effect.bound.target);
                }
            }
        }
        // A light hit also plays on the `Overlay` layer.
        constexpr int light_staggers = 42;
        swung.erase(-1);
        swung.erase(light_staggers);
        chopped.erase(-1);
        CHECK(swung == std::set<int>{175, 176, 177});
        CHECK(shows_kill);
        // The second chop follows only if the first has not knocked the player out of reach.
        CHECK(chopped.contains(121));
        chopped.erase(121);
        chopped.erase(122);
        CHECK(chopped.empty());
        // The goblins take hits, are knocked down, and die with one of two animations.
        constexpr int takes_hit = 40;
        constexpr int falls = 41;
        CHECK(done.contains(takes_hit));
        CHECK(done.contains(falls));
        CHECK((done.contains(50) || done.contains(51)));
        CHECK(std::ranges::any_of(fell, [](const auto& when) { return when.has_value(); }));
        // The player bleeds as well as the goblins that died.
        CHECK(bled.contains(level::player_number));
        CHECK(std::ranges::count_if(actors, [&](const auto& actor) {
                  return actor.life.dead() && bled.contains(actor.creature.number);
              }) == dead());
        CHECK(play->character().experience > 0);
        CHECK(play->character().points - before_gate.players.front().character->points ==
              (game.install.is_steam_version() ? 0 : play->character().experience));
    }
}

RELEASE_TEST_CASE(
    "game data: in the play scene a goblin that was struck dead stays dead, and the gate that rose for it "
    "up, in a saved game and once the player has been in the sewer and the town") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto there = [&]() -> const simulation::Simulation& { return std::as_const(*play).simulation(); };
        const auto wait = [&] {
            for (int i = 0; i < 90; ++i) {
                play->advance(frame, {});
            }
        };
        const auto dead_actor = [&] {
            std::set<std::uint32_t> dead;
            for (const auto& actor : there().actors()) {
                if (actor.life.dead()) {
                    dead.insert(actor.creature.object);
                }
            }
            return dead;
        };
        // Places the player 1500 units from `place`, facing it, and has it use what is there.
        const auto use = [&](data::Save save, const formats::Vec3& place, float heading) {
            const float faces = heading * 6.2831853F / 1024.0F;
            save.players.front().position = place - formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 1500.0F;
            save.players.front().heading = heading;
            play->load(save);
            play->advance(frame, {});
            play->use_interaction_target();
            wait();
        };
        const formats::Vec3 gate_is_up{0.0F, 2048.0F, 0.0F};

        auto before_gate = play->save();
        before_gate.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        before_gate.players.front().character->hit_points = 30000;
        before_gate.flags.push_back({0, 7, 1});
        play->load(before_gate);
        for (float fought = 0.0F; dead_actor().empty(); fought += frame) {
            REQUIRE(fought < 120.0F);
            strike_at_nearest(*play, 20);
        }
        const auto dead = dead_actor();
        REQUIRE(there().prop_offset(331) == gate_is_up);
        const auto saved = play->save();
        const auto json = saved.serialize();
        const auto read = data::Save::parse(std::as_bytes(std::span(json)));
        CHECK(read == saved);

        play->load(read);
        CHECK(dead_actor() == dead);
        CHECK(there().prop_offset(331) == gate_is_up);
        const auto lives_at = [&](const data::Save& save) {
            std::vector<formats::Vec3> places;
            for (const auto& creature : save.segments.front().levels.front().creatures) {
                places.push_back(creature.position);
            }
            return places;
        };
        CHECK(lives_at(play->save()) == lives_at(saved));
        wait();
        CHECK(dead_actor().contains(*dead.begin()));
        CHECK(there().prop_offset(331) == gate_is_up);

        // Prop 25 leads down to the sewer, and the way out of the town is its prop 7.
        const formats::Vec3 lever{1070453.0F, 0.0F, 1332444.0F};
        const auto roof = there().obstacles().surface_at(lever.x, lever.z + 1500.0F, 0.0F);
        REQUIRE(roof);
        const auto floor = there().obstacles().surface_at(lever.x, lever.z + 1500.0F, *roof - 1.0F);
        REQUIRE(floor);
        use(play->save(), {lever.x, *floor, lever.z}, 512.0F);
        REQUIRE(play->level() != nullptr);
        CHECK(play->level()->place == assets::LevelPlace{44, 1});
        auto in_town = play->save();
        in_town.segment = 36;
        in_town.level = 1;
        in_town.players.front().position = {-45056.0F, 1024.0F, 4736.0F};
        play->load(in_town);
        const auto& props = play->level()->props.props;
        const auto exit_prop = std::ranges::find(props, 7U, &level::PlacedProp::object);
        REQUIRE(exit_prop != props.end());
        const auto place = exit_prop->position;
        const formats::Vec3 arrival{-45056.0F, 1024.0F, 4736.0F};
        const auto try_to_leave = [&](data::Save save) {
            use(std::move(save), {place.x, arrival.y, place.z}, simulation::heading_towards(arrival, place));
        };
        std::optional<data::Save> on_leaving;
        play->set_on_segment_exit([&] {
            on_leaving = play->save();
            target.render([&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                          play->clear_colour());
        });
        // Nobody leaves that way before a townsman has set this flag.
        try_to_leave(in_town);
        CHECK(play->level() != nullptr);
        CHECK(!on_leaving);
        in_town.flags.push_back({36, 8, 1});
        try_to_leave(in_town);
        REQUIRE(play->level() == nullptr);
        REQUIRE(on_leaving);
        CHECK(on_leaving->segment == 36);
        const auto left_from = on_leaving->players.front().position;
        CHECK(std::hypot(left_from.x - place.x, left_from.z - place.z) < 4096.0F);
        CHECK(dead_actor().contains(*dead.begin()));
        CHECK(there().prop_offset(331) == gate_is_up);

        // Playing as a new character resets the world.
        auto anew = play->save().players.front().character;
        play->play_as(*anew);
        CHECK(dead_actor().empty());

        // The game saved on leaving does not lead out of the town again by itself.
        play->load(*on_leaving);
        wait();
        CHECK(play->level() != nullptr);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player breaks one crate as it strikes at it and another as it uses "
                  "it, and both stay in pieces") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        Start start = quiet();
        start.level = "INTERIOR_AGUSTUS08";
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, start);
        constexpr std::uint32_t struck = 39;
        constexpr std::uint32_t used = 40;
        const auto broken = [&] { return std::as_const(*play).simulation().state().broken; };
        const auto stand_before = [&](std::uint32_t object, float heading) {
            const auto& props = play->level()->props.props;
            const auto prop = std::ranges::find(props, object, &level::PlacedProp::object);
            REQUIRE(prop != props.end());
            const float faces = heading * 6.2831853F / 1024.0F;
            auto save = play->save();
            save.players.front().position =
                prop->position - formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 1500.0F;
            save.players.front().heading = heading;
            const auto json = save.serialize();
            play->load(data::Save::parse(std::as_bytes(std::span(json))));
            play->advance(frame, {});
            REQUIRE(!play->player().movement.is_airborne());
            REQUIRE(length(play->player().movement.feet() - save.players.front().position) < 100.0F);
        };
        // Returns how often the dust of something breaking was seen.
        Controls::Input idle;
        const auto wait = [&] {
            int dust = 0;
            for (int i = 0; i < 60; ++i) {
                play->advance(frame, idle);
                dust += static_cast<int>(std::ranges::count(std::as_const(*play).simulation().effect_launches(), 113,
                                                            &simulation::Simulation::EffectLaunch::kind));
            }
            return dust;
        };
        Controls::Input strikes;
        strikes.steering.strikes = true;
        const auto untouched = play->save();

        stand_before(struck, 0.0F);
        // An item at its feet comes before the crate, so the attack leaves the crate alone.
        REQUIRE(play->drop(0, 1));
        REQUIRE(play->interaction_target().item);
        play->advance(frame, strikes);
        CHECK(wait() == 0);
        play->use_interaction_target();
        REQUIRE(play->interaction_target() == simulation::Simulation::Interactable{.prop = struck});
        CHECK(broken().empty());
        play->advance(frame, strikes);
        CHECK(broken().empty());
        CHECK(play->player().playing().find(model::Playback::Role::Overlay) != nullptr);
        CHECK(wait() == 1);
        CHECK(broken() == std::vector{struck});

        // Nothing is left to break or to restore.
        play->advance(frame, strikes);
        CHECK(wait() == 0);
        play->use_interaction_target();
        CHECK(wait() == 0);
        CHECK(broken() == std::vector{struck});

        stand_before(used, 0.0F);
        CHECK(broken() == std::vector{struck});
        play->use_interaction_target();
        CHECK(broken() == std::vector{struck});
        CHECK(wait() == 1);
        CHECK(broken() == std::vector{struck, used});

        // With the fix, the swing breaks the crate although the item at the feet comes first.
        play->load(untouched);
        stand_before(struck, 0.0F);
        REQUIRE(play->drop(0, 1));
        REQUIRE(play->interaction_target().item);
        idle.attacks_break_props = strikes.attacks_break_props = true;
        play->advance(frame, strikes);
        CHECK(wait() == 1);
        CHECK(broken() == std::vector{struck});
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a game loaded on the map it was saved on is as one started from it") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto drawn = [&](Play& play) {
            return target
                .render([&](VkCommandBuffer commands, VkExtent2D extent) { play.draw(commands, extent); },
                        play.clear_colour())
                .rgba;
        };
        for (const auto& level : {std::optional<std::string>("INTERIOR_AGUSTUS08"), std::optional<std::string>()}) {
            CAPTURE(level.value_or("the overworld"));
            Start start = quiet();
            start.level = level;
            const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, start);
            if (level) {
                constexpr std::uint32_t crate = 40;
                const auto& props = play->level()->props.props;
                auto point_in_front = play->save();
                point_in_front.players.front().position =
                    std::ranges::find(props, crate, &level::PlacedProp::object)->position -
                    formats::Vec3{0.0F, 0.0F, 1500.0F};
                point_in_front.players.front().heading = 0.0F;
                play->load(point_in_front);
            }
            const auto* map = level ? static_cast<const void*>(play->level()) : nullptr;
            const auto saved = play->save();

            play->use_interaction_target();
            Controls::Input onward;
            onward.steering.forward = onward.steering.runs = onward.steering.strikes = true;
            for (int i = 0; i < 120; ++i) {
                play->advance(frame, onward);
            }
            CHECK(play->save() != saved);
            CHECK(std::as_const(*play).simulation().state().broken.empty() == !level);

            play->load(saved);
            CHECK((level ? static_cast<const void*>(play->level()) : nullptr) == map);
            start.save = saved;
            const auto fresh = std::make_unique<Play>(*graphics, target.render_pass(), game, start);
            CHECK(play->save() == fresh->save());
            const auto restarted_image = drawn(*play);
            const auto fresh_image = drawn(*fresh);
            std::size_t other_pixels = 0;
            for (std::size_t i = 0; i < fresh_image.size(); i += 4) {
                const auto differs = [&](std::size_t channel) {
                    return std::abs(std::to_integer<int>(restarted_image[i + channel]) -
                                    std::to_integer<int>(fresh_image[i + channel])) > 8;
                };
                other_pixels += differs(0) || differs(1) || differs(2) ? 1 : 0;
            }
            // The wind in the grass and the flames do not start again.
            CHECK(other_pixels < fresh_image.size() / 4 / (level ? 50 : 5));
            CHECK(graphics->validation_messages() == 0);
        }
    }
}

RELEASE_TEST_CASE("game data: a play goes by the rules of the version that the player asks for, at once") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        using data::RuleGroup;
        LoadedGame game(root);
        const bool steam = game.install.is_steam_version();
        const auto other = steam ? data::GameVersion::Collectors : data::GameVersion::Steam;
        const render::OffscreenTarget target(*graphics, {320, 180});
        Start start = quiet();
        for (const auto group : {RuleGroup::Movement, RuleGroup::Survival, RuleGroup::Healing, RuleGroup::Encounters,
                                 RuleGroup::Locks, RuleGroup::Loot}) {
            start.rules[group] = other;
        }
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, start);
        const auto moves_by_steam = [&] { return play->player().movement.is_steam_version(); };
        CHECK(moves_by_steam() != steam);
        const auto other_breath = play->max_breath();
        // Steam heals a point within a second, and the Collector's Edition takes 5 at the least for one.
        const auto heals_soon = [&] {
            auto save = play->save();
            save.players.front().character.value().hit_points = 1;
            play->load(save);
            for (float left = 2.0F; left > 0.0F; left -= frame) {
                play->advance(frame, {});
            }
            return play->character().hit_points > 1;
        };
        CHECK(heals_soon() != steam);
        play->set_rules({});
        CHECK(heals_soon() == steam);
        play->set_rules(start.rules);
        // Without the folder of the Collector's Edition a game of Steam keeps its own encounters.
        CHECK(play->is_steam_ruled(RuleGroup::Encounters));

        const auto to_chest = [&] {
            constexpr std::int32_t chest = 562;
            const auto placements = assets::overworld_files(game.install).placements();
            const auto placed = std::ranges::find(placements, chest, &formats::TerrainPlacement::id);
            REQUIRE(placed != placements.end());
            const float heading = std::fmod(placed->angles.y + 512.0F, 1024.0F);
            const float faces = heading * 6.2831853F / 1024.0F;
            auto save = play->save();
            save.players.front().position =
                placed->position - formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 1500.0F;
            save.players.front().heading = heading;
            play->load(save);
            play->advance(frame, {});
            play->use_interaction_target();
            REQUIRE(play->lock() != nullptr);
        };
        // The rules are kept when a saved game is loaded.
        to_chest();
        CHECK(!is_anybody_moving(*play));
        play->leave_lock();
        CHECK(is_anybody_moving(*play));
        play->set_behind_page(true);
        CHECK(!is_anybody_moving(*play));
        const auto paused_at = play->player().movement.feet();
        Controls::Input walks;
        walks.steering.back = true;
        const auto walk = [&] {
            for (int i = 0; i < 30; ++i) {
                play->advance(frame, walks);
            }
            return play->player().movement.feet();
        };
        CHECK(walk() == paused_at);
        play->set_behind_page(false);
        CHECK(walk() != paused_at);
        to_chest();
        play->leave_lock();
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        CHECK(moves_by_steam() != steam);
        CHECK(play->lock()->attempt.is_steam_version() != steam);
        // The player stays at the trap for as long as the rules of the locks are the same.
        auto rules = start.rules;
        rules.erase(RuleGroup::Movement);
        play->set_rules(rules);
        CHECK(moves_by_steam() == steam);
        CHECK(play->lock() != nullptr);
        play->set_rules({});
        CHECK(play->max_breath() == other_breath + (steam ? 10 : -10));
        CHECK(play->lock() == nullptr);
        play->advance(frame, {});
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        CHECK(play->lock()->attempt.is_steam_version() == steam);

        for (const auto& folder : steam ? install_dirs<CollectorsEdition>() : install_dirs<SteamEdition>()) {
            game.other_version.emplace(folder, imported_from(folder), assets::Install::Report{});
            play->set_rules(start.rules);
            CHECK(play->is_steam_ruled(RuleGroup::Encounters) != steam);
            play->advance(frame, {});
        }
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player with the Moonstone learns the Moon Bridge of Arindale, the "
                  "runes of Fargrove take it to the bridge there, and a set flag blocks the way back") {
    using simulation::Notice;
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto& bridges = game.tables.scene_rules.moon_bridges;
        REQUIRE(bridges.size() == 6);
        const auto& fargrove = bridges[0];
        const auto& arindale = bridges[1];
        const auto placements = assets::overworld_files(game.install).placements();
        const auto prop = std::ranges::find(placements, static_cast<std::int32_t>(arindale.prop.value),
                                            &formats::TerrainPlacement::id);
        REQUIRE(prop != placements.end());
        const auto told = [&](Notice::Kind kind) {
            const auto notices = play->take_notices();
            return std::ranges::count(notices, kind, &Notice::kind);
        };
        const auto use_bridge = [&] {
            play->advance(frame, {});
            REQUIRE(play->interaction_target().prop);
            play->use_interaction_target();
            play->advance(frame, {});
        };
        // The sounds of a departure in their order, and whether its effect was launched. Each counts only within 8192
        // units of the player.
        struct Departure {
            std::vector<std::int32_t> heard;
            bool is_effect_shown = false;

            bool operator==(const Departure&) const = default;
        };
        // Picks the runes of a bridge and waits for the departure to end.
        const auto depart_to = [&](const data::MoonBridge& bridge) {
            for (const auto rune : bridge.runes) {
                play->pick_rune(rune);
            }
            const auto feet = play->player().movement.feet();
            const auto is_near = [&](const formats::Vec3& place) { return length(place - feet) < 8192.0F; };
            play->activate_moon_bridge();
            REQUIRE(play->moon_bridge() != nullptr);
            CHECK(play->moon_bridge()->is_departing());
            Departure departure;
            for (int i = 0; i < 120 && play->moon_bridge() != nullptr; ++i) {
                play->advance(1.0F / 30.0F, {});
                for (const auto& sound : play->take_sounds()) {
                    if ((sound.number == 60 || sound.number == 63) && sound.from && is_near(*sound.from)) {
                        departure.heard.push_back(sound.number);
                    }
                }
                departure.is_effect_shown =
                    departure.is_effect_shown ||
                    (play->effects() != nullptr &&
                     std::ranges::any_of(play->effects()->launched(), [&](const effects::Effect& effect) {
                         return effect.kind.number == 121 && is_near(effect.position);
                     }));
            }
            CHECK(play->moon_bridge() == nullptr);
            return departure;
        };

        // On the bridge of Arindale, facing its middle. The player knows the bridge of Fargrove.
        auto save = play->save();
        auto& stands = save.players.front();
        REQUIRE(stands.character);
        stands.position = prop->position - formats::Vec3{0.0F, 0.0F, 1500.0F};
        stands.heading = 0.0F;
        stands.character->quests[rules::MoonBridgeChoice::known_bridges_quest] = 0b1;
        play->load(save);
        use_bridge();
        CHECK(play->moon_bridge() == nullptr);
        CHECK(told(Notice::Kind::KeyMissing) == 1);

        stands.character->carried.push_back({.item = 118});
        play->load(save);
        use_bridge();
        REQUIRE(play->moon_bridge() != nullptr);
        CHECK(play->moon_bridge()->at() == 1);
        CHECK(play->character().quests[rules::MoonBridgeChoice::known_bridges_quest] == 0b11);
        CHECK(depart_to(fargrove) == Departure{{63, 60}, true});
        CHECK(told(Notice::Kind::MoonBridgeDestination) == 1);
        REQUIRE(play->level() != nullptr);
        CHECK(play->level()->place ==
              assets::LevelPlace{fargrove.segment, static_cast<std::size_t>(fargrove.level)});
        const auto feet = play->player().movement.feet();
        CHECK(std::hypot(feet.x - fargrove.arrival.x, feet.z - fargrove.arrival.z) < 1.0F);

        // A departure in a level has its effect and its sounds at the bridge too.
        auto blocked = play->save();
        blocked.flags.push_back({0, arindale.blocking_flag, 1});
        play->load(blocked);
        use_bridge();
        REQUIRE(play->moon_bridge() != nullptr);
        CHECK(play->moon_bridge()->at() == 0);
        CHECK(depart_to(arindale) == Departure{{63, 60}, true});
        CHECK(told(Notice::Kind::MoonBridgeBlocked) == 1);
        CHECK(play->level() != nullptr);
    }
}

RELEASE_TEST_CASE("game data: the page of the Moon Bridge of the Collector's Edition closes at Escape and at its "
                  "cross, turns to the bridges that a player knows, and the third rune pressed takes the player to "
                  "Fargrove") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const std::unique_ptr<SDL_Window, void (*)(SDL_Window*)> window(
            SDL_CreateWindow("", 800, 600, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
        REQUIRE(window != nullptr);
        const LoadedGame game(root);
        // As large as the layout of the page, whose frame of 313 by 242 pixels has its corner at 244, 179.
        render::OffscreenTarget target(*graphics, {800, 600}, VK_FORMAT_B8G8R8A8_UNORM);
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        Ui ui(game, *graphics, target.render_pass(),
              {.skin = {}, .parts = {{data::UiRole::MoonBridge, data::UiSkin::Collectors}}}, VK_FORMAT_B8G8R8A8_UNORM);
        const auto drawn = [&] {
            overlay.begin_frame();
            ui.show(*play);
            ImGui::Render();
            CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
            return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                                 {0.0F, 0.0F, 0.0F, 1.0F});
        };
        // At a place of the frame, from its corner.
        const auto pressed_at = [&](float x, float y) {
            for (const bool is_down : {true, false}) {
                SDL_Event event{};
                event.type = is_down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                event.button.windowID = SDL_GetWindowID(window.get());
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = is_down;
                event.button.x = 244.0F + x;
                event.button.y = 179.0F + y;
                overlay.handle(event);
                ui.handle(event, *play);
            }
        };
        const auto frame_light = [&] { return light_of(drawn(), 244, 179, 313, 242); };
        // The place of a rune on the dial, from the corner of the frame.
        const auto across = [](std::uint8_t rune) { return 19 + 40 * (rune % 3); };
        const auto down = [](std::uint8_t rune) { return 86 + 40 * (rune / 3); };
        const auto rune_light = [&](std::uint8_t rune) {
            return light_of(drawn(), static_cast<std::size_t>(244 + across(rune)),
                            static_cast<std::size_t>(179 + down(rune)), 35, 35);
        };
        const auto press_rune = [&](std::uint8_t rune) {
            pressed_at(static_cast<float>(across(rune) + 17), static_cast<float>(down(rune) + 17));
        };
        const auto use_bridge = [&] {
            play->advance(frame, {});
            REQUIRE(play->interaction_target().prop);
            play->use_interaction_target();
            play->advance(frame, {});
            REQUIRE(play->moon_bridge() != nullptr);
        };

        play->load(on_arindale_bridge(game, play->save()));
        const auto& fargrove = game.tables.scene_rules.moon_bridges[0];
        play->advance(frame, {});
        const int without_page = frame_light();
        CHECK(!ui.is_open());

        use_bridge();
        CHECK(frame_light() > without_page + 100000);
        CHECK(ui.is_open());
        const auto place = ui.cursor_place(*play, target.extent());
        REQUIRE(place);
        CHECK(place->x == 500.0F);
        CHECK(place->y == 300.0F);
        CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        CHECK(play->moon_bridge() == nullptr);
        CHECK(frame_light() < without_page + 1000);
        CHECK(!ui.is_open());

        use_bridge();
        drawn();
        pressed_at(278.0F, 29.0F);
        CHECK(play->moon_bridge() == nullptr);

        // The arrows at the two sides of the listed name.
        use_bridge();
        drawn();
        pressed_at(161.0F, 148.0F);
        CHECK(play->moon_bridge()->shown() == 0);
        pressed_at(283.0F, 148.0F);
        pressed_at(283.0F, 148.0F);
        CHECK(play->moon_bridge()->shown() == 2);

        const int dark = rune_light(fargrove.runes[0]);
        press_rune(fargrove.runes[0]);
        CHECK(rune_light(fargrove.runes[0]) != dark);
        press_rune(fargrove.runes[0]);
        press_rune(fargrove.runes[1]);
        CHECK(std::ranges::equal(play->moon_bridge()->picked(), std::span(fargrove.runes).first(2)));
        CHECK(!play->moon_bridge()->is_departing());
        press_rune(fargrove.runes[2]);
        REQUIRE(play->moon_bridge() != nullptr);
        CHECK(play->moon_bridge()->is_departing());

        // Nothing answers during the departure.
        drawn();
        pressed_at(278.0F, 29.0F);
        CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        REQUIRE(play->moon_bridge() != nullptr);
        for (int i = 0; i < 120 && play->moon_bridge() != nullptr; ++i) {
            play->advance(1.0F / 30.0F, {});
        }
        CHECK(play->moon_bridge() == nullptr);
        REQUIRE(play->level() != nullptr);
        CHECK(play->level()->place ==
              assets::LevelPlace{fargrove.segment, static_cast<std::size_t>(fargrove.level)});
        drawn();
        CHECK(!ui.is_open());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the page of the Moon Bridge of Steam closes at Escape, at its cross and at LEAVE, "
                  "turns to the bridges that a player knows, takes the picks back at CLEAR, and ACTIVATE takes the "
                  "player to Fargrove") {
    // A game of the Collector's Edition has the page when the player has given Steam's folder and asks for it.
    const auto steam_dirs = install_dirs<SteamEdition>();
    if (steam_dirs.empty()) {
        return;
    }
    const bool is_steam_version = std::is_same_v<Release, SteamEdition>;
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const std::unique_ptr<SDL_Window, void (*)(SDL_Window*)> window(
            SDL_CreateWindow("", 1280, 1024, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
        REQUIRE(window != nullptr);
        const LoadedGame game(root, is_steam_version ? std::filesystem::path() : steam_dirs.front());
        // As large as Steam's layout, where the panel of 380 by 433 pixels has its corner at 450, 296.
        render::OffscreenTarget target(*graphics, {1280, 1024}, VK_FORMAT_B8G8R8A8_UNORM);
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        data::UiChoice skins;
        if (!is_steam_version) {
            skins.parts = {{data::UiRole::MoonBridge, data::UiSkin::Steam}};
        }
        Ui ui(game, *graphics, target.render_pass(), skins, VK_FORMAT_B8G8R8A8_UNORM);
        const auto drawn = [&] {
            overlay.begin_frame();
            ui.show(*play);
            ImGui::Render();
            CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
            return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                                 {0.0F, 0.0F, 0.0F, 1.0F});
        };
        // At a place of the panel, from its corner.
        const auto pressed_at = [&](float x, float y) {
            for (const bool is_down : {true, false}) {
                SDL_Event event{};
                event.type = is_down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                event.button.windowID = SDL_GetWindowID(window.get());
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = is_down;
                event.button.x = 450.0F + x;
                event.button.y = 296.0F + y;
                overlay.handle(event);
                ui.handle(event, *play);
            }
        };
        const auto light_at = [&](std::size_t x, std::size_t y, std::size_t width, std::size_t height) {
            return light_of(drawn(), 450 + x, 296 + y, width, height);
        };
        // The first of the three frames over the dial, which has the first picked rune.
        const auto frame_light = [&] { return light_at(107, 179, 56, 56); };
        // The buttons are 112 by 26, at 225 across and every 26 down from 288: ACTIVATE, CLEAR and LEAVE.
        const auto clear_light = [&] { return light_at(225, 314, 112, 26); };
        // A rune is 38 by 38 on the dial, every 54 from 51, 251.
        const auto press_rune = [&](std::uint8_t rune) {
            pressed_at(static_cast<float>(70 + 54 * (rune % 3)), static_cast<float>(270 + 54 * (rune / 3)));
        };
        const auto use_bridge = [&] {
            play->advance(frame, {});
            REQUIRE(play->interaction_target().prop);
            play->use_interaction_target();
            play->advance(frame, {});
            REQUIRE(play->moon_bridge() != nullptr);
            drawn();
        };

        play->load(on_arindale_bridge(game, play->save()));
        const auto& fargrove = game.tables.scene_rules.moon_bridges[0];
        use_bridge();
        CHECK(ui.is_open());
        const auto place = ui.cursor_place(*play, target.extent());
        REQUIRE(place);
        CHECK(place->x == 790.0F);
        CHECK(place->y == 512.0F);
        // The key that jumps is a key of the page of the Collector's Edition alone.
        CHECK(press_in(ui, SDL_SCANCODE_SPACE, *play));
        REQUIRE(play->moon_bridge() != nullptr);
        CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        CHECK(play->moon_bridge() == nullptr);
        // The cross.
        use_bridge();
        pressed_at(332.0F, 40.0F);
        CHECK(play->moon_bridge() == nullptr);
        drawn();
        CHECK(!ui.is_open());

        use_bridge();
        pressed_at(281.0F, 353.0F);
        CHECK(play->moon_bridge() == nullptr);

        // The arrows at the two sides of the listed name.
        use_bridge();
        pressed_at(82.0F, 150.0F);
        CHECK(play->moon_bridge()->shown() == 0);
        pressed_at(295.0F, 150.0F);
        pressed_at(295.0F, 150.0F);
        CHECK(play->moon_bridge()->shown() == 2);

        // ACTIVATE waits for three runes. CLEAR is lit under the pointer.
        const int empty_frame = frame_light();
        press_rune(fargrove.runes[0]);
        CHECK(frame_light() != empty_frame);
        press_rune(fargrove.runes[0]);
        pressed_at(281.0F, 301.0F);
        CHECK(std::ranges::equal(play->moon_bridge()->picked(), std::span(fargrove.runes).first(1)));
        CHECK(!play->moon_bridge()->is_departing());
        const int unlit_clear = clear_light();
        pressed_at(281.0F, 327.0F);
        CHECK(play->moon_bridge()->picked().empty());
        CHECK(frame_light() == empty_frame);
        CHECK(clear_light() != unlit_clear);

        for (const auto rune : fargrove.runes) {
            press_rune(rune);
        }
        CHECK(std::ranges::equal(play->moon_bridge()->picked(), fargrove.runes));
        CHECK(!play->moon_bridge()->is_departing());
        pressed_at(281.0F, 301.0F);
        REQUIRE(play->moon_bridge() != nullptr);
        CHECK(play->moon_bridge()->is_departing());

        // Nothing answers during the departure.
        drawn();
        pressed_at(332.0F, 40.0F);
        pressed_at(281.0F, 353.0F);
        CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        REQUIRE(play->moon_bridge() != nullptr);
        for (int i = 0; i < 120 && play->moon_bridge() != nullptr; ++i) {
            play->advance(1.0F / 30.0F, {});
        }
        CHECK(play->moon_bridge() == nullptr);
        REQUIRE(play->level() != nullptr);
        CHECK(play->level()->place ==
              assets::LevelPlace{fargrove.segment, static_cast<std::size_t>(fargrove.level)});
        drawn();
        CHECK(!ui.is_open());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player opens a chest on the overworld and picks up what it held") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        Start start = quiet();
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, start);
        const auto there = [&]() -> const simulation::Simulation& { return std::as_const(*play).simulation(); };
        const auto dropped = [&] {
            std::vector<simulation::GroundItems::Item> items;
            std::ranges::copy_if(there().items().all(), std::back_inserter(items),
                                 [](const auto& item) { return item.ground_item.object == 0; });
            return items;
        };
        const auto wait = [&](int frames) {
            for (int i = 0; i < frames; ++i) {
                play->advance(frame, {});
                target.render([&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                              play->clear_colour());
            }
        };
        const auto stand_before = [&](const formats::Vec3& place, float heading, float away) {
            const float faces = heading * 6.2831853F / 1024.0F;
            auto save = play->save();
            save.players.front().position = place - formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * away;
            save.players.front().heading = heading;
            const auto json = save.serialize();
            play->load(data::Save::parse(std::as_bytes(std::span(json))));
            wait(1);
        };

        // Its treasure is gold and an item, both for certain.
        constexpr std::int32_t chest = 562;
        const auto lid_is_up = [&] {
            const auto props = there().props();
            const auto found = std::ranges::find(props, 562U, [](const auto& prop) { return prop.prop().object; });
            REQUIRE(found != props.end());
            return found->on() && found->playing() != nullptr;
        };
        const auto placements = assets::overworld_files(game.install).placements();
        const auto placed = std::ranges::find(placements, chest, &formats::TerrainPlacement::id);
        REQUIRE(placed != placements.end());
        const float heading_to_target = std::fmod(placed->angles.y + 512.0F, 1024.0F);
        stand_before(placed->position, heading_to_target, 1500.0F);
        CHECK(dropped().empty());
        CHECK(!lid_is_up());

        // The chest is trapped. While the player is at the trap, and after it left, the lid stays down. The player
        // bends over the chest for as long as it is at the trap.
        const auto plays = [&] {
            const auto* base = play->player().playing().find(model::Playback::Role::Base);
            return base != nullptr ? static_cast<int>(base->number) : -1;
        };
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        const auto effect = play->lock()->at.effect;
        CHECK(effect != 0);
        wait(30);
        CHECK(play->lock() != nullptr);
        CHECK(play->player().is_working_at_prop());
        CHECK(plays() == 115);
        play->leave_lock();
        wait(30);
        CHECK(!play->player().is_working_at_prop());
        CHECK(plays() != 115);
        CHECK(!lid_is_up());
        CHECK(dropped().empty());

        // A player that is turned to stone is at the trap no longer in a game of Steam, whose screen shuts then.
        // The screen of the Collector's Edition stays.
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        play->player().character->status_effects.stone = true;
        wait(1);
        CHECK((play->lock() == nullptr) == game.install.is_steam_version());
        play->player().character->status_effects.stone = false;
        play->leave_lock();
        wait(30);
        CHECK(!lid_is_up());

        // The trap is the same at the next use, and the player disarms it by picking each symbol to find as the
        // pointer comes to it.
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        CHECK(play->lock()->at.effect == effect);
        play->start_lock();
        for (int frames = 0; play->lock() != nullptr && frames < 3000; ++frames) {
            const auto& attempt = play->lock()->attempt;
            const auto under = attempt.ring()[std::min(static_cast<std::size_t>(attempt.position()), std::size_t{6})];
            const auto wanted_symbols = attempt.wanted_symbols();
            const auto wanted = std::ranges::find(wanted_symbols, under, &rules::LockAttempt::WantedSymbol::symbol);
            if (attempt.running() && wanted != wanted_symbols.end() && !wanted->found) {
                play->pick_symbol(static_cast<std::size_t>(wanted - wanted_symbols.begin()));
            } else {
                wait(1);
            }
        }
        CHECK(play->lock() == nullptr);
        wait(120);
        CHECK(lid_is_up());
        const auto held = dropped();
        REQUIRE(held.size() == 2);

        // Each is picked up separately, and after a load the other still lies there.
        const auto gold = play->character().gold;
        const auto carried = play->character().carried.size();
        stand_before(held.front().ground_item.position, heading_to_target, 0.0F);
        const auto both = dropped();
        REQUIRE(both.size() == 2);
        // They can lie so close together that the player stands nearer to the second one.
        const auto away = [&](const simulation::GroundItems::Item& item) {
            const auto offset = item.ground_item.position - play->player().movement.feet();
            return std::hypot(offset.x, offset.z);
        };
        const auto& farther = away(both[0]) <= away(both[1]) ? both[1] : both[0];
        play->use_interaction_target();
        play->take_notices();
        play->advance(frame, {});
        CHECK(play->take_notices().size() == 1);
        REQUIRE(dropped().size() == 1);
        CHECK(dropped().front().ground_item.item == farther.ground_item.item);
        stand_before(farther.ground_item.position, heading_to_target, 0.0F);
        REQUIRE(dropped().size() == 1);
        play->use_interaction_target();
        CHECK(dropped().empty());
        CHECK(play->character().gold > gold);
        CHECK(play->character().carried.size() == carried + 1);

        // The chest is empty, and a saved game has left its lid up.
        stand_before(placed->position, heading_to_target, 1500.0F);
        CHECK(lid_is_up());
        play->use_interaction_target();
        wait(120);
        CHECK(dropped().empty());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player breaks a crate on the overworld, which stays in pieces also "
                  "while the player is far from it") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto there = [&]() -> const simulation::Simulation& { return std::as_const(*play).simulation(); };
        const auto wait = [&](int frames) {
            for (int i = 0; i < frames; ++i) {
                play->advance(frame, {});
                target.render([&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                              play->clear_colour());
            }
        };
        const auto stand_before = [&](const formats::Vec3& place, float heading) {
            const float faces = heading * 6.2831853F / 1024.0F;
            auto save = play->save();
            save.players.front().position = place - formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 1500.0F;
            save.players.front().heading = heading;
            const auto json = save.serialize();
            play->load(data::Save::parse(std::as_bytes(std::span(json))));
            wait(1);
        };
        constexpr std::uint32_t crate = 716;
        const auto placements = assets::overworld_files(game.install).placements();
        const auto placed = std::ranges::find(placements, static_cast<std::int32_t>(crate),
                                              &formats::TerrainPlacement::id);
        REQUIRE(placed != placements.end());
        // Null while the block of the crate is not loaded.
        const auto shown = [&]() -> const simulation::ActiveProp* {
            const auto props = there().props();
            const auto found = std::ranges::find(props, crate, [](const auto& prop) { return prop.prop().object; });
            return found != props.end() ? &*found : nullptr;
        };
        const float heading_to_target = std::fmod(placed->angles.y + 512.0F, 1024.0F);

        stand_before(placed->position, heading_to_target);
        REQUIRE(shown() != nullptr);
        CHECK(!shown()->has_second_model());
        CHECK(there().state().broken.empty());
        play->use_interaction_target();
        wait(60);
        CHECK(shown()->has_second_model());
        CHECK(there().state().broken == std::vector{crate});

        // A load keeps the blocks that are loaded, so that only the second one starts without the block of the crate.
        const auto far_away = placed->position + formats::Vec3{300000.0F, 0.0F, 0.0F};
        stand_before(far_away, heading_to_target);
        stand_before(far_away, heading_to_target);
        CHECK(shown() == nullptr);
        CHECK(there().state().broken == std::vector{crate});

        stand_before(placed->position, heading_to_target);
        REQUIRE(shown() != nullptr);
        CHECK(shown()->has_second_model());
        CHECK(there().state().broken == std::vector{crate});
        wait(30);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player at the bottom of the sea sends up bubbles until it drowns") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        Start start = quiet();
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, start);
        auto save = play->save();
        save.players.front().position = {1998848.0F, 0.0F, 1712128.0F};
        // A player with little breath.
        save.players.front().character->attributes[data::Vitality] = 0;
        save.players.front().character->hit_points = 1;
        play->load(save);
        const auto wait = [&](float seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60.0F); ++i) {
                play->advance(frame, {});
            }
        };
        const auto bubbles = [&] {
            return std::ranges::count_if(play->effects()->launched(), [](const effects::Effect& effect) {
                return effect.kind.number == 43 && effect.bound.source == level::player_number;
            });
        };
        const auto max_breath = static_cast<float>(play->max_breath());
        CHECK(max_breath >= 10.0F);
        wait(3.5F);
        CHECK(bubbles() == 0);
        wait(1.0F);
        CHECK(bubbles() == 1);
        CHECK(play->player().breath_spent() == 4);
        target.render([&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                      play->clear_colour());

        const auto shown_with = [&](data::UiChoice skins) {
            Ui ui(game, *graphics, target.render_pass(), std::move(skins));
            ui.advance(0.2F, *play);
            return target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                {0.0F, 0.0F, 0.0F, 1.0F});
        };
        if (game.install.is_steam_version()) {
            // Steam's meter is on its player frame: blue rises over the place of the portrait, two rows of a screen
            // that is 180 pixels high for 4 seconds of 20.
            const auto blue_over_portrait = [&](data::UiChoice skins) {
                const auto shown = shown_with(std::move(skins));
                return std::to_integer<int>(shown.rgba[(17 * shown.width + 10) * 4 + 2]);
            };
            CHECK(blue_over_portrait({}) > 100);
            CHECK(blue_over_portrait({.skin = {}, .parts = {{data::UiRole::Breath, data::UiSkin::Plain}}}) == 0);
        }
        // The custom breath meter is at the top of the screen, in its middle, for who asks for it.
        const auto brightest_at_top = [&](data::UiChoice skins) {
            const auto shown = shown_with(std::move(skins));
            int brightest = 0;
            for (std::size_t y = 2; y < 10; ++y) {
                for (std::size_t x = 150; x < 170; ++x) {
                    brightest = std::max(brightest, std::to_integer<int>(shown.rgba[(y * shown.width + x) * 4 + 2]));
                }
            }
            return brightest;
        };
        CHECK(brightest_at_top({}) == 0);
        CHECK(brightest_at_top({.skin = {}, .parts = {{data::UiRole::Breath, data::UiSkin::Custom}}}) > 40);

        // Loading gives no breath back, and leaves the player where it swam.
        auto up_in_water = play->save();
        up_in_water.players.front().position.y += 5000.0F;
        const auto json = up_in_water.serialize();
        play->load(data::Save::parse(std::as_bytes(std::span(json))));
        CHECK(play->player().movement.feet().y == up_in_water.players.front().position.y);
        CHECK(play->breath() == play->max_breath() - 4);

        wait(max_breath - 5.5F);
        CHECK(!play->player().dead());
        wait(5.0F);
        CHECK(play->player().dead());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene the props, the water and the ambience around a player are heard") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        const assets::SoundLibrary library(game.install);
        render::OffscreenTarget target(*graphics, {320, 180});
        audio::Mixer mixer(audio::Output::Null);
        SurroundingSounds sounds;
        std::set<std::int32_t> asked;
        // The numbers of what plays while the player does nothing.
        const auto heard = [&](Play& play, int frames) {
            asked.clear();
            for (int i = 0; i < frames; ++i) {
                play.advance(frame, {});
                mixer.set_listener({play.camera().position(), play.camera().ahead()});
                const auto find = [&](std::int32_t number) {
                    asked.insert(number);
                    return library.find(number);
                };
                sounds.advance(frame, play, find, mixer);
            }
            return asked;
        };
        const auto loudest = [&] {
            std::vector<float> stereo(9600);
            mixer.mix(stereo);
            return std::ranges::max(stereo);
        };

        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        auto save = play->save();
        save.players.front().character->hit_points = 30000;
        const auto placed = play->prop_sounds();
        const auto fire = std::ranges::find_if(placed, [](const auto& sound) { return sound.object < 0x80000000U; });
        REQUIRE(fire != placed.end());
        save.players.front().position = fire->position + formats::Vec3{fire->range + 200.0F, 0, 0};
        play->load(save);
        play->advance(frame, {});
        const auto is_fire = [&](const StatedLoop& loop) {
            return loop.number == fire->number && loop.place.position.x == fire->position.x;
        };
        CHECK(std::ranges::none_of(nearby_loops(*play), is_fire));
        save.players.front().position = fire->position + formats::Vec3{fire->range / 2.0F, 0, 0};
        play->load(save);
        play->advance(frame, {});
        CHECK(std::ranges::count_if(nearby_loops(*play), is_fire) == 1);
        // It is noon.
        const auto by_fire = heard(*play, 2);
        CHECK(by_fire.contains(fire->number));
        CHECK((by_fire.contains(504) || by_fire.contains(506)));
        CHECK(loudest() > 0.0F);

        const formats::Vec3 sea{1998848.0F, 0.0F, 1712128.0F};
        save.players.front().position = sea;
        play->load(save);
        CHECK(heard(*play, 5) == std::set<std::int32_t>{684});
        CHECK(loudest() > 0.0F);
        // The surface, from below.
        const auto& paths = std::as_const(*play).simulation().paths();
        auto surface = play->player().movement.feet();
        while (paths.liquid_at(surface) == simulation::Liquid::Water) {
            surface.y += 10.0F;
        }
        save.players.front().position = surface - formats::Vec3{0, play->player().movement.body().height * 0.8F, 0};
        play->load(save);
        const auto at_surface = heard(*play, 2);
        CHECK(at_surface.contains(683));
        CHECK(at_surface.contains(662));

        Start inside = quiet();
        inside.level = "Inn21";
        const auto inn = std::make_unique<Play>(*graphics, target.render_pass(), game, inside);
        REQUIRE(!inn->prop_sounds().empty());
        auto by_hearth = inn->save();
        by_hearth.players.front().position = inn->prop_sounds().front().position + formats::Vec3{0, 0, 600};
        inn->load(by_hearth);
        inn->advance(frame, {});
        CHECK(!nearby_loops(*inn).empty());
    }
}

RELEASE_TEST_CASE("game data: in the play scene creatures come at a player who waits east of the start, and a "
                  "saved game has them") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, Start{});
        const auto made = [&] {
            std::vector<const simulation::Actor*> actors;
            for (const auto& actor : std::as_const(*play).simulation().actors()) {
                if (actor.creature.number >= level::first_spawned_creature && !actor.life.gone()) {
                    actors.push_back(&actor);
                }
            }
            return actors;
        };
        const auto wait = [&](float seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60.0F) && made().empty(); ++i) {
                play->advance(frame, {});
            }
        };
        // Around the start is a box where no encounter starts.
        wait(20.0F);
        CHECK(made().empty());
        auto save = play->save();
        save.players.front().position.x += 40.0F * 1024.0F;
        play->load(save);
        wait(62.0F);
        // Another thread loads their models, and one that cannot be drawn leaves.
        const auto all_are_drawn = [&] {
            return std::ranges::all_of(made(), [](const simulation::Actor* actor) { return actor->is_started(); });
        };
        for (int i = 0; i < 5000 && !all_are_drawn(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            play->advance(0.0F, {});
        }
        REQUIRE(!made().empty());
        CHECK(all_are_drawn());
        // A player of level 1 meets two at the most, or three rats.
        CHECK(made().size() <= 3);
        const auto feet = play->player().movement.feet();
        for (const auto* actor : made()) {
            CAPTURE(actor->creature.kind);
            CHECK(actor->life.behaviour().has_target);
            const float away = length(actor->creature.position - feet);
            CHECK(away > 5000.0F);
            CHECK(away < 45000.0F);
        }
        std::set<std::uint32_t> numbers;
        for (const auto* actor : made()) {
            numbers.insert(actor->creature.number);
        }
        for (int i = 0; i < 30; ++i) {
            play->advance(frame, {});
        }
        target.render([&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                      play->clear_colour());

        const auto json = play->save().serialize();
        play->load(data::Save::parse(std::as_bytes(std::span(json))));
        play->advance(frame, {});
        // More may have come: the wait for the next ones starts anew with the scene.
        for (const auto* actor : made()) {
            numbers.erase(actor->creature.number);
        }
        CHECK(numbers.empty());
        target.render([&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                      play->clear_colour());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene creatures come at a player who waits in a manor, and a saved game "
                  "has them") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        Start start;
        start.level = "DLTOWNMANORB08";
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, start);
        const auto made = [&] {
            std::vector<const simulation::Actor*> actors;
            for (const auto& actor : std::as_const(*play).simulation().actors()) {
                if (actor.creature.number >= level::first_spawned_creature && !actor.life.gone()) {
                    actors.push_back(&actor);
                }
            }
            return actors;
        };
        for (int i = 0; i < 45 * 60 && made().empty(); ++i) {
            play->advance(frame, {});
        }
        // Another thread loads their models, and one that cannot be drawn leaves.
        const auto all_are_drawn = [&] {
            return std::ranges::all_of(made(), [](const simulation::Actor* actor) { return actor->is_started(); });
        };
        for (int i = 0; i < 5000 && !all_are_drawn(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            play->advance(0.0F, {});
        }
        REQUIRE(!made().empty());
        CHECK(all_are_drawn());
        const auto feet = play->player().movement.feet();
        std::set<std::uint32_t> numbers;
        for (const auto* actor : made()) {
            CAPTURE(actor->creature.kind);
            CHECK(actor->life.behaviour().has_target);
            CHECK(length(actor->creature.position - feet) > 2048.0F);
            numbers.insert(actor->creature.number);
        }
        target.render([&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                      play->clear_colour());

        const auto json = play->save().serialize();
        play->load(data::Save::parse(std::as_bytes(std::span(json))));
        play->advance(frame, {});
        // More may have come: the wait for the next ones starts anew with the scene.
        for (const auto* actor : made()) {
            numbers.erase(actor->creature.number);
        }
        CHECK(numbers.empty());
        target.render([&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                      play->clear_colour());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene an event of the overworld makes the creatures that it asks for") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        // Trigger 67 of the overworld makes seven creatures there once state 11 is set, the first of monster 594.
        const formats::Vec3 spot{1255424.0F, 0.0F, 977920.0F};
        auto save = play->save();
        save.players.front().position.x = spot.x - 8000.0F;
        save.players.front().position.z = spot.z;
        play->load(save);
        const auto made = [&] {
            std::vector<const simulation::Actor*> actors;
            for (const auto& actor : std::as_const(*play).simulation().actors()) {
                if (actor.creature.number >= level::first_spawned_creature && !actor.life.gone()) {
                    actors.push_back(&actor);
                }
            }
            return actors;
        };
        play->advance(frame, {});
        CHECK(made().empty());
        save = play->save();
        save.flags.push_back({0, 11, 1});
        play->load(save);
        play->advance(frame, {});
        const auto all_are_drawn = [&] {
            return std::ranges::all_of(made(), [](const simulation::Actor* actor) { return actor->is_started(); });
        };
        for (int i = 0; i < 5000 && !all_are_drawn(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            play->advance(0.0F, {});
        }
        REQUIRE(made().size() == 7);
        CHECK(made().front()->creature.kind == 594);
        for (const auto* actor : made()) {
            CAPTURE(actor->creature.kind);
            const auto from_spot = actor->creature.position - spot;
            CHECK(std::hypot(from_spot.x, from_spot.z) < 8000.0F);
            CHECK(actor->life.behaviour().has_target);
        }
        target.render([&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                      play->clear_colour());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE(
    "game data: in the play scene the monster of a quest waits for the player who has the quest, once, and "
    "its death settles it") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        // Area 44 of the overworld asks for quest 24 and makes monster 647 in its middle, which sets flag 70.
        constexpr std::size_t quest = 24;
        const formats::Vec3 spot{942080.0F, 0.0F, 1789952.0F};
        const auto made = [&] {
            std::vector<const simulation::Actor*> actors;
            for (const auto& actor : std::as_const(*play).simulation().actors()) {
                if (actor.creature.kind == 647 && !actor.life.gone() && !actor.life.dead()) {
                    actors.push_back(&actor);
                }
            }
            return actors;
        };
        const auto flag = [&] {
            const auto flags = play->save().flags;
            return std::ranges::any_of(flags, [](const auto& set) { return set.segment == 0 && set.number == 70; });
        };
        auto save = play->save();
        save.players.front().position.x = spot.x - 12000.0F;
        save.players.front().position.z = spot.z;
        play->load(save);
        play->advance(frame, {});
        CHECK(made().empty());

        save.players.front().character->quests[quest] = 1;
        play->load(save);
        play->advance(frame, {});
        play->advance(frame, {});
        REQUIRE(made().size() == 1);
        CHECK(flag());

        // It is there once also in a saved game, where one hit of a strong player is enough for it.
        save = play->save();
        save.players.front().character->hit_points = 30000;
        save.players.front().character->attributes.fill(200);
        for (auto& level : save.segments.front().levels) {
            for (auto& creature : level.spawned) {
                creature.state.hit_points = 1;
                save.players.front().position = creature.state.position - formats::Vec3{0.0F, 0.0F, 2000.0F};
            }
        }
        play->load(save);
        play->advance(frame, {});
        REQUIRE(made().size() == 1);
        const auto body_type = made().front()->creature.body_type;
        for (float fought = 0.0F; !made().empty(); fought += frame) {
            REQUIRE(fought < 120.0F);
            strike_at_nearest(*play, body_type);
        }
        // Every creature that the area made has 1 hit point, and they fight each other. When one of them and not
        // the player kills the monster, the simulation sees to the death a frame later.
        play->advance(frame, {});
        CHECK(play->character().quests[quest] == 2);
        CHECK(!flag());
        play->load(play->save());
        play->advance(frame, {});
        CHECK(made().empty());
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player that jumps at the shut gate of the sewer, or under the "
                  "vault behind it, stays where a body can be") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        // Prop 331 is in a wall along x, and a passage 1,500 wide leads from it along z.
        const formats::Vec3 gate{1074438.0F, 0.0F, 1352257.0F};
        // Returns where the player ends up, relative to the gate.
        const auto runs_and_jumps = [&](const formats::Vec3& from, float heading, float seconds, float frame_time) {
            auto save = play->save();
            save.players.front().position = gate + from;
            save.players.front().heading = heading;
            play->load(save);
            const float ground = play->player().movement.feet().y;
            for (int i = 0; i < static_cast<int>(seconds / frame_time); ++i) {
                Controls::Input input;
                input.steering.forward = true;
                input.steering.jumps = i % 7 == 3;
                play->advance(frame_time, input);
            }
            const auto feet = play->player().movement.feet();
            CHECK(feet.y > ground - 1024.0F);
            return feet - gate;
        };
        const float towards_gate = 512.0F;
        for (const float aside : {0.0F, 600.0F, -600.0F, 1200.0F, -1200.0F}) {
            CAPTURE(aside);
            const auto outside = runs_and_jumps({aside, 0.0F, 2500.0F}, towards_gate, 5.0F, frame);
            CHECK(outside.z > 0.0F);
            CHECK(std::abs(outside.x) < 2048.0F);
        }
        const auto down_passage = runs_and_jumps({250.0F, 0.0F, -1500.0F}, towards_gate, 2.0F, frame);
        CHECK(down_passage.z < -3000.0F);
        CHECK(down_passage.z > -8500.0F);
        CHECK(std::abs(down_passage.x) < 1024.0F);
        for (const float frame_time : {frame, 1.0F / 30.0F, 1.0F / 144.0F}) {
            CAPTURE(frame_time);
            const auto inside = runs_and_jumps({250.0F, 0.0F, -1500.0F}, 0.0F, 5.0F, frame_time);
            CHECK(inside.z < 0.0F);
            CHECK(inside.z > -1500.0F);
            CHECK(std::abs(inside.x) < 1024.0F);
        }
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player climbs every ladder of the game up and down with the key that uses "
                  "things") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto& simulation = [&]() -> const auto& { return std::as_const(*play).simulation(); };
        const auto feet = [&] { return play->player().movement.feet(); };
        const auto away_from = [&](const formats::Vec3& place) {
            return std::hypot(place.x - feet().x, place.z - feet().z);
        };
        const auto climb_to = [&](const formats::Vec3& to) {
            Controls::Input input;
            const auto towards = simulation::heading_towards(feet(), to);
            input.steering.turn = std::remainder(towards - play->player().movement.heading(), 1024.0F);
            play->advance(frame, input);
            play->use_interaction_target();
            REQUIRE(play->player().movement.is_on_ladder());
            for (float seconds = 0.0F; play->player().movement.is_on_ladder() && seconds < 6.0F; seconds += frame) {
                play->advance(frame, {});
            }
            CHECK(!play->player().movement.is_on_ladder());
            CHECK(!play->player().movement.is_airborne());
            CHECK(away_from(to) < 32.0F);
        };
        constexpr float under_ground = -50000.0F;
        const auto at_start = play->save();
        for (const auto& ladder : game.tables.scene_rules.ladders) {
            const auto prop = ladder.props.front();
            CAPTURE(int{ladder.segment});
            CAPTURE(prop.value);
            auto save = at_start;
            save.segment = ladder.segment;
            save.level = prop.level();
            save.players.front().position = ladder.bottom;
            play->load(save);
            save = play->save();
            for (auto& segment : save.segments) {
                for (auto& level : segment.levels) {
                    for (auto& creature : level.creatures) {
                        creature.corpse_seconds = 0.0F;
                    }
                }
            }
            play->load(save);
            // On the overworld the heights of a ladder count from its prop, which can be on any floor of a building.
            for (float below = 100000.0F; save.level == 0;) {
                const auto floor = simulation().obstacles().surface_at(ladder.bottom.x, ladder.bottom.z, below);
                save.players.front().position.y = floor.value_or(under_ground);
                play->load(save);
                if (!floor || simulation().can_use(prop.record())) {
                    break;
                }
                below = *floor - 1.0F;
            }
            const float low = feet().y;
            climb_to(ladder.top_exit);
            CHECK(feet().y > low + (ladder.top.y - ladder.bottom.y) * 0.9F);
            climb_to(ladder.bottom);
            CHECK(std::abs(feet().y - low) < 128.0F);
        }
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player changes its weapons and drinks a potion, on the overworld and "
                  "in a level") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto& items = game.tables.items;
        // Skills that the Steam release asks for.
        constexpr int two_hand = 7;
        constexpr int bows = 10;
        const auto first = [&](const auto& is_wanted) {
            std::size_t number = 1;
            while (!is_wanted(items.item(number))) {
                ++number;
            }
            return static_cast<std::int32_t>(number);
        };
        const auto bow = first([](const data::ItemRecord& item) {
            return item.category == data::ItemRecord::Weapon && item.kind == 2;
        });
        const auto claymore = first([](const data::ItemRecord& item) {
            return item.category == data::ItemRecord::Weapon && item.kind == 0 && item.stance != 1 &&
                   item.has(data::ItemRecord::TwoHanded);
        });
        const auto potion = first([](const data::ItemRecord& item) {
            return item.category == data::ItemRecord::Potion && item.use_effect == data::ItemRecord::RestoreHealth;
        });
        for (const auto& level : {std::optional<std::string>(), std::optional<std::string>("Inn21")}) {
            Start start = quiet();
            start.level = level;
            const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, start);
            auto equipped = play->save();
            auto& character = *equipped.players.front().character;
            const auto claymore_skill = items.item(static_cast<std::size_t>(claymore)).skill;
            for (const int skill : {two_hand, bows, int{claymore_skill}}) {
                character.skills[static_cast<std::uint8_t>(skill)] = 1;
            }
            const auto place = character.carried.size();
            character.carried.insert(character.carried.end(),
                                     {{bow, 1, false}, {claymore, 1, false}, {potion, 2, false}});
            character.hit_points = 1;
            play->load(equipped);
            const auto run = [&](float seconds) {
                for (int i = 0; i < static_cast<int>(seconds / frame); ++i) {
                    play->advance(frame, {});
                }
            };
            const auto drawn = [&] {
                play->advance(0.0F, {});
                return target.render(
                    [&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                    play->clear_colour()).rgba;
            };
            const auto in_hand = [&] {
                const auto* held = rules::carried_in_hand(play->character(), items);
                return held != nullptr ? held->item : 0;
            };
            const auto change = [&](const auto& gear) {
                const auto before = *play->shown_dress();
                gear();
                change_from(before, *play);
            };
            run(1.0F);
            const auto sword = in_hand();
            const auto with_sword = drawn();
            CHECK(play->player().style() == 1);

            // Armour that comes off leaves the weapon stance as it is, and the body eases into standing anew.
            const auto& carried = play->character().carried;
            const auto armour = std::ranges::find_if(carried, [&](const auto& each) {
                return each.worn && items.item(static_cast<std::size_t>(each.item)).category == data::ItemRecord::Armour;
            });
            REQUIRE(armour != carried.end());
            change([&] { play->take_off(static_cast<std::size_t>(armour - carried.begin())); });
            CHECK(play->player().style() == 1);
            const auto& playing = play->player().playing().layers;
            REQUIRE(playing.size() == 1);
            REQUIRE(playing.front().in);
            CHECK(playing.front().in->to - playing.front().in->from == doctest::Approx(0.3));

            change([&] {
                play->put_on(place, rules::Inventory::Hand::Main);
                if (in_hand() != bow) {
                    play->swap_weapons();
                }
            });
            const auto with_bow = drawn();
            CHECK(in_hand() == bow);
            CHECK(with_bow != with_sword);
            // It shoots the arrow of the bow, and can do nothing else until its wait is over.
            Controls::Input strikes;
            strikes.steering.strikes = true;
            play->advance(frame, strikes);
            CHECK(!play->player().can_use_items());
            const auto& simulation = std::as_const(*play).simulation();
            run(0.7F);
            REQUIRE(simulation.missiles().size() == 1);
            CHECK(simulation.missiles().front().ground_item.item ==
                  items.item(static_cast<std::size_t>(bow)).projectile_item);
            run(3.0F);
            CHECK(play->player().can_use_items());
            play->swap_weapons();
            run(frame * 2.0F);
            CHECK(in_hand() == sword);

            change([&] { play->put_on(place + 1, rules::Inventory::Hand::Main); });
            CHECK(in_hand() == claymore);
            CHECK(drawn() != with_sword);
            CHECK(play->player().style() != 1);

            const auto potions = static_cast<std::size_t>(
                std::ranges::find(carried, potion, &data::Character::Carried::item) - carried.begin());
            const auto had = carried.at(potions).amount;
            play->use_item(potions);
            CHECK(play->character().hit_points > 1);
            CHECK(carried.at(potions).amount == had - 1);
            const auto carried_slot = carried.at(potions).slot;
            constexpr bool is_steam = std::is_same_v<Release, SteamEdition>;
            CHECK(carried_slot.has_value() == is_steam);
            CHECK(play->move_item(carried_slot.value_or(0), data::PackSlot::Junk) == is_steam);
            CHECK(!play->player().can_use_items());
            // The swap waits until it has drunk.
            play->swap_weapons();
            run(1.0F);
            CHECK(in_hand() == claymore);
            run(1.0F);
            CHECK(in_hand() == bow);
            const auto over = play->player().playing().find(model::Playback::Role::Overlay);
            CHECK(over == nullptr);

            // A saved game has all of it.
            const auto saved = play->save();
            play->load(saved);
            CHECK(play->character() == *saved.players.front().character);
            CHECK(in_hand() == bow);
        }
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene the horn that is blown beside the crystal of Galdryn calls him, once") {
    constexpr std::int32_t horn = 115;
    constexpr std::int32_t galdryn = 104;
    constexpr std::int32_t beside_crystal = 33;
    constexpr std::int32_t called = 32;
    constexpr std::uint8_t glow = 128;
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        // A corner of area 32 of the overworld, which has the crystal in its middle.
        auto save = play->save();
        save.players.front().position = {92000.0F, 3000.0F, 656000.0F};
        save.players.front().character->carried.push_back({horn, 1, false});
        play->load(save);
        play->advance(frame, {});
        CHECK(play->flags().get(0, beside_crystal) == 1);
        const auto& simulation = std::as_const(*play).simulation();
        const auto blow = [&] {
            const auto& carried = play->character().carried;
            const auto place = std::ranges::find(carried, horn, &data::Character::Carried::item);
            REQUIRE(place != carried.end());
            CHECK(play->use_or_cast(static_cast<std::size_t>(place - carried.begin())) == rules::Refusal::None);
            play->advance(frame, {});
            const auto launched = simulation.effect_launches();
            const auto flown = std::ranges::find(launched, glow, &simulation::Simulation::EffectLaunch::kind);
            REQUIRE(flown != launched.end());
            return flown->creature;
        };
        const auto npc = [&](std::int32_t script) {
            const auto actors = std::as_const(*play).simulation().actors();
            const auto found = std::ranges::find_if(actors, [&](const simulation::Actor& actor) {
                return actor.life.script() != nullptr && actor.life.script()->number() == script;
            });
            REQUIRE(found != actors.end());
            return &*found;
        };
        CHECK(npc(galdryn)->life.body().radius == 0.0F);
        CHECK(play->flags().get(0, called) == 0);
        const auto target_number = blow();
        CHECK(play->flags().get(0, called) == 1);
        CHECK(play->player().can_use_items());
        const auto actors = simulation.actors();
        const auto whom = std::ranges::find_if(actors, [&](const simulation::Actor& actor) {
            return actor.life.script() != nullptr && actor.life.script()->number() == galdryn;
        });
        REQUIRE(whom != actors.end());
        CHECK(target_number == whom->creature.number);

        CHECK(!blow());
        CHECK(!play->player().can_use_items());

        // His script makes him solid once the horn has called him.
        for (int i = 0; i < 40; ++i) {
            play->advance(frame, {});
        }
        CHECK(npc(galdryn)->life.body().radius > 0.0F);

        // Between the two of the last scene, where the script of NPC 102 has put the Rod of Divinity in his hand.
        constexpr std::uint16_t rod = 215;
        save.players.front().position = {101888.0F, 1400.0F, 661504.0F};
        play->load(save);
        play->advance(frame, {});
        const auto& bearer = npc(102)->creature;
        CHECK(bearer.weapon == rod);
        CHECK(std::ranges::find(bearer.gear, rod, &level::Attachment::item) != bearer.gear.end());
    }
}

RELEASE_TEST_CASE("game data: in the play scene a pedestal of Talendor takes Galdryn's Horn and shows it, the Visage "
                  "brings the award of the relic, and a saved game has all of it") {
    constexpr std::int32_t shrine = 12;
    constexpr std::int32_t horn = 115;
    constexpr std::uint32_t pedestal = 4;
    constexpr std::int32_t horn_placed = 3;
    constexpr std::int32_t award_due = 11;
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        auto save = play->save();
        save.segment = shrine;
        save.level = 1;
        play->load(save);
        REQUIRE(play->level() != nullptr);
        const auto& simulation = std::as_const(*play).simulation();
        {
            const auto& props = play->level()->props.props;
            const auto stand = std::ranges::find(props, pedestal, &level::PlacedProp::object);
            REQUIRE(stand != props.end());
            // Before the pedestal, where it faces.
            auto& stands = save.players.front();
            stands.heading = std::fmod(stand->angles.y + 512.0F, 1024.0F);
            const float faces = stands.heading * 6.2831853F / 1024.0F;
            stands.position = stand->position - formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 1200.0F;
            stands.character->carried.push_back({horn, 1, false});
        }
        play->load(save);
        play->advance(0.5F, {});
        const auto before = play->character();
        const auto shown_horns = [&] {
            return std::ranges::count_if(simulation.items().all(), [&](const auto& item) {
                return item.held_by == pedestal && item.ground_item.item == horn;
            });
        };
        REQUIRE(play->interaction_target().prop == pedestal);
        play->use_interaction_target();
        play->advance(frame, {});
        CHECK(play->flags().get(shrine, horn_placed) == 1);
        CHECK(!play->character().carries(horn));
        CHECK(shown_horns() == 1);

        // The script of the Visage asks for the award.
        for (int steps = 0; steps < 20 && play->character().relic_awards == 0; ++steps) {
            play->advance(0.25F, {});
        }
        // A level of Steam turns its bank into skill points.
        const auto worth = [&](const data::Character& character) {
            return game.install.is_steam_version() ? character.bank + 1000 * character.level * character.points
                                                   : character.points;
        };
        const auto& after = play->character();
        CHECK(after.relic_awards == 1);
        CHECK(play->flags().get(shrine, award_due) == 0);
        CHECK(worth(after) == worth(before) + 25000);
        CHECK(after.experience == before.experience);
        for (std::size_t attribute = 0; attribute < after.attributes.size(); ++attribute) {
            CHECK(after.attributes[attribute] == before.attributes[attribute] + 3);
        }

        const auto saved = play->save();
        play->load(saved);
        for (int steps = 0; steps < 12; ++steps) {
            play->advance(0.25F, {});
        }
        CHECK(play->flags().get(shrine, horn_placed) == 1);
        CHECK(shown_horns() == 1);
        CHECK(!play->character().carries(horn));
        CHECK(play->character().relic_awards == 1);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player drops an item, identifies one and mends one, and a saved game has "
                  "it") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto& items = game.tables.items;
        const bool steam = game.install.is_steam_version();
        const auto first = [&](const auto& is_wanted) {
            std::size_t number = 1;
            while (!is_wanted(items.item(number))) {
                ++number;
            }
            return static_cast<std::int32_t>(number);
        };
        const auto armour = first([](const data::ItemRecord& item) {
            return item.category == data::ItemRecord::Armour && item.needs_identifying() && item.durability > 60 &&
                   item.world_model != 0;
        });
        const auto potion = first([](const data::ItemRecord& item) {
            return item.category == data::ItemRecord::Potion && item.has(data::ItemRecord::Stackable);
        });
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        auto save = play->save();
        auto& character = *save.players.front().character;
        character.skills[21] = 1;
        character.skills[28] = items.item(static_cast<std::size_t>(armour)).identify_level;
        const auto place = character.carried.size();
        character.carried.push_back({.item = armour, .condition = 10, .identified = false});
        character.carried.push_back({.item = potion, .amount = 3});
        if (steam) {
            character.carried.push_back({.item = first([](const data::ItemRecord& item) {
                                             return item.category == data::ItemRecord::Tool && item.kind == 1;
                                         }),
                                         .amount = 2});
        }
        play->load(save);
        const auto& carried = play->character().carried;

        CHECK(play->identify(place) == !steam);
        CHECK(carried[place].identified == !steam);
        CHECK(play->mend(place) == !steam);
        CHECK((play->mend_with_kit(place + 2, place) != rules::Inventory::KitMend::Failed) == steam);
        CHECK(carried[place].condition > 10);
        CHECK(!play->drop(place + 1, 4));
        CHECK(play->drop(place + 1, 1));
        const auto worn_item = carried[place];
        CHECK(play->drop(place, 1));
        CHECK(!play->drop(place + 5, 1));

        const auto saved = play->save();
        play->load(saved);
        CHECK(play->character() == *saved.players.front().character);
        CHECK(std::ranges::any_of(std::as_const(*play).simulation().items().all(),
                                  [&](const auto& each) { return each.carried == worn_item; }));
    }
}

RELEASE_TEST_CASE("game data: in the play scene the portrait of the player is of its head alone, lit from the front, "
                  "on the overworld and in a level") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        // The scenes are made to draw into `frames`, and draw the portrait into another target.
        render::OffscreenTarget frames(*graphics, {320, 180});
        render::OffscreenTarget portrait_target(*graphics, {scene::portrait_size, scene::portrait_size});
        std::optional<formats::Image> first;
        for (const auto& level : {std::optional<std::string>(), std::optional<std::string>("Inn21")}) {
            Start start = quiet();
            start.level = level;
            Play play(*graphics, frames.render_pass(), game, start);
            play.advance(frame, {});
            const auto taken = portrait_target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) {
                    play.draw_portrait(commands, extent, scene::portrait_on(1280.0F, 1024.0F));
                },
                {0.0F, 0.0F, 0.0F, 1.0F});
            const auto brightest_at = [&](std::uint32_t x, std::uint32_t y) {
                const auto* pixel = &taken.rgba[(std::size_t{y} * taken.width + x) * 4];
                return std::max({std::to_integer<int>(pixel[0]), std::to_integer<int>(pixel[1]),
                                 std::to_integer<int>(pixel[2])});
            };
            // Nothing of the scene is behind the head.
            CHECK(brightest_at(2, 2) == 0);
            CHECK(brightest_at(125, 2) == 0);
            CHECK(brightest_at(125, 64) == 0);
            // The camera looks at the bone of the helm, and the face fills most of what a frame shows of the portrait.
            CHECK(brightest_at(64, 64) > 60);
            int head_count = 0;
            int lit = 0;
            for (std::uint32_t y = 46; y < 113; ++y) {
                for (std::uint32_t x = 31; x < 98; ++x) {
                    head_count += brightest_at(x, y) > 0 ? 1 : 0;
                    lit += brightest_at(x, y) > 128 ? 1 : 0;
                }
            }
            CHECK(head_count > 67 * 67 / 2);
            CHECK(lit > 67 * 67 / 8);
            if (!first) {
                first = taken;
            }
            // Of another creature in its turn, which leaves the player as it was.
            const auto actors = std::as_const(play).simulation().actors();
            const auto other = std::ranges::find_if(actors, [&](const auto& actor) {
                return actor.is_seen() && play.draws(actor.creature.number);
            });
            REQUIRE(other != actors.end());
            const auto other_portrait = portrait_target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) {
                    play.draw_portrait(commands, extent, scene::portrait_on(1280.0F, 1024.0F),
                                       other->creature.number);
                },
                {0.0F, 0.0F, 0.0F, 1.0F});
            CHECK(light_of(other_portrait, 31, 46, 67, 67) > 67 * 67 * 20);
            CHECK(other_portrait.rgba != taken.rgba);
            CHECK(!play.draws(1'000'000));
            // The same portrait wherever the player stands and whatever lights the place, but for the edges.
            std::size_t apart = 0;
            for (std::size_t i = 0; i < taken.rgba.size(); ++i) {
                apart += static_cast<std::size_t>(
                    std::abs(std::to_integer<int>(taken.rgba[i]) - std::to_integer<int>(first->rgba[i])));
            }
            CHECK(apart < taken.rgba.size());
            // And whatever the player does: left alone it looks about, stretches and turns round.
            for (int moment = 0; moment < 10; ++moment) {
                for (int i = 0; i < 8; ++i) {
                    play.advance(0.25F, {});
                }
                const auto later = portrait_target.render(
                    [&](VkCommandBuffer commands, VkExtent2D extent) {
                        play.draw_portrait(commands, extent, scene::portrait_on(1280.0F, 1024.0F));
                    },
                    {0.0F, 0.0F, 0.0F, 1.0F});
                CHECK(later.rgba == taken.rgba);
            }
        }
    }
}

RELEASE_TEST_CASE("game data: in the play scene the portrait has the head of a player of any race and sex within what "
                  "the player frame shows") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget frames(*graphics, {320, 180});
        render::OffscreenTarget portrait_target(*graphics, {scene::portrait_size, scene::portrait_size});
        Play play(*graphics, frames.render_pass(), game, quiet());
        for (std::uint8_t race = 0; race < data::CharacterRules::race_count; ++race) {
            for (const bool is_female : {false, true}) {
                if (is_female && data::player_body_type(race, true) == data::player_body_type(race, false)) {
                    continue;
                }
                CAPTURE(race);
                CAPTURE(is_female);
                rules::Choice choice;
                choice.race = race;
                choice.is_female = is_female;
                play.begin_game(choice);
                // Without the helm, which reaches past the head.
                auto bare = play.save();
                for (auto& carried : bare.players.front().character->carried) {
                    carried.worn = false;
                }
                play.load(bare);
                play.advance(frame, {});
                for (const float screen_width : {1280.0F, 3840.0F}) {
                    const auto taken = portrait_target.render(
                        [&](VkCommandBuffer commands, VkExtent2D extent) {
                            play.draw_portrait(commands, extent, scene::portrait_on(screen_width, 1024.0F));
                        },
                        {0.0F, 0.0F, 0.0F, 1.0F});
                    int head_count = 0;
                    int beside = 0;
                    for (std::uint32_t y = 0; y < taken.height; ++y) {
                        for (std::uint32_t x = 0; x < taken.width; ++x) {
                            const auto* pixel = &taken.rgba[(std::size_t{y} * taken.width + x) * 4];
                            const bool drawn = std::to_integer<int>(pixel[0]) + std::to_integer<int>(pixel[1]) +
                                                   std::to_integer<int>(pixel[2]) > 0;
                            const bool shown = x >= 31 && x < 98 && y >= 46 && y < 113;
                            head_count += drawn && shown ? 1 : 0;
                            // The shoulders are under the middle of what the frame shows.
                            beside += drawn && !shown && y < 80 ? 1 : 0;
                        }
                    }
                    CHECK(head_count > 67 * 67 * 2 / 5);
                    CHECK(beside < 67);
                }
            }
        }
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player with a bow in hand stands before the goblins as one who draws "
                  "it") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        auto before_gate = play->save();
        before_gate.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        before_gate.flags.push_back({0, 7, 1});
        auto& character = *before_gate.players.front().character;
        std::int32_t bow = 1;
        while (game.tables.items.item(static_cast<std::size_t>(bow)).category != data::ItemRecord::Weapon ||
               game.tables.items.item(static_cast<std::size_t>(bow)).kind != 2) {
            ++bow;
        }
        character.carried.push_back({bow, 1, true});
        character.ranged_in_hand = true;
        character.hit_points = 30000;
        play->load(before_gate);
        bool stood = false;
        for (float waited = 0.0F; !stood; waited += frame) {
            REQUIRE(waited < 60.0F);
            play->advance(frame, {});
            const auto* base = play->player().playing().find(model::Playback::Role::Base);
            stood = base != nullptr && base->number == simulation::creature_stance::fighting_with_bow;
        }
        CHECK(play->player().foe().has_value());
    }
}

RELEASE_TEST_CASE("game data: in the play scene an orbiting camera leaves the player alone until it moves or acts") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto off_start = [&, start = play->player().movement.heading()] {
            return std::remainder(play->player().movement.heading() - start, 1024.0F);
        };
        const auto turned_by = [](float turn) {
            Controls::Input input;
            input.handling = {.orbits = true, .stiff = true};
            input.steering.turn = turn;
            return input;
        };
        const auto view = [&] { return play->camera().ahead(); };
        // The direction that the player faces, against the direction that the camera looks over the ground.
        const auto faces_away = [&] {
            const float heading = play->player().movement.heading() * 6.2831853F / 1024.0F;
            const auto ahead = view();
            return (ahead.x * std::sin(heading) + ahead.z * std::cos(heading)) / std::hypot(ahead.x, ahead.z) > 0.999F;
        };
        play->advance(frame, turned_by(0.0F));
        const auto view_at_start = view();

        play->advance(frame, turned_by(256.0F));
        CHECK(off_start() == 0.0F);
        CHECK(!faces_away());
        CHECK(std::abs(dot(view(), view_at_start)) < 0.3F);
        const auto orbited = view();

        // A key that moves turns the player at once. The view stays.
        auto moves = turned_by(0.0F);
        moves.steering.forward = true;
        play->advance(frame, moves);
        CHECK(off_start() == doctest::Approx(256.0F));
        CHECK(faces_away());
        CHECK(dot(view(), orbited) > 0.99F);
        // Moving on, the mouse turns both.
        moves.steering.turn = 64.0F;
        play->advance(frame, moves);
        CHECK(off_start() == doctest::Approx(320.0F));
        CHECK(faces_away());

        // With the key of the camera held the player runs on as it goes.
        auto looks_round = turned_by(0.0F);
        looks_round.steering.forward = true;
        looks_round.swing = 128.0F;
        looks_round.is_camera_held = true;
        play->advance(frame, looks_round);
        CHECK(off_start() == doctest::Approx(320.0F));
        CHECK(!faces_away());

        // An attack and the key that uses things aim where the camera looks.
        auto strikes = turned_by(0.0F);
        strikes.steering.strikes = true;
        play->advance(frame, strikes);
        CHECK(off_start() == doctest::Approx(448.0F));
        CHECK(faces_away());
        play->advance(frame, turned_by(-1448.0F));
        play->use_interaction_target();
        CHECK(off_start() == doctest::Approx(24.0F));

        // Nobody turns during a jump. The player does once it lands.
        auto jumps = turned_by(0.0F);
        jumps.steering.jumps = true;
        play->advance(frame, jumps);
        moves.steering.turn = 100.0F;
        play->advance(frame, moves);
        CHECK(off_start() == doctest::Approx(24.0F));
        moves.steering.turn = 0.0F;
        for (int i = 0; i < 180; ++i) {
            play->advance(frame, moves);
        }
        CHECK(off_start() == doctest::Approx(124.0F));
        CHECK(faces_away());

        // Without the setting the mouse turns the player, whatever it does.
        auto plain = turned_by(10.0F);
        plain.handling = {};
        play->advance(frame, plain);
        CHECK(off_start() == doctest::Approx(134.0F));
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the windows over the play scene take the keys while they are open, and give them back") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        // A window that no screen shows: the frames go to a target of their own, which stores blue before red as
        // a window does.
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const std::unique_ptr<SDL_Window, void (*)(SDL_Window*)> window(
            SDL_CreateWindow("", 640, 360, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
        REQUIRE(window != nullptr);
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180}, VK_FORMAT_B8G8R8A8_UNORM);
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        Ui ui(game, *graphics, target.render_pass(), {}, VK_FORMAT_B8G8R8A8_UNORM);
        Controls controls{data::Settings()};
        // As the game program has it: a window takes an event before the game does.
        const auto taken = [&](SDL_Scancode scancode, bool down = true) {
            auto event = key(scancode, down);
            event.key.windowID = SDL_GetWindowID(window.get());
            event.key.key = SDL_GetKeyFromScancode(scancode, SDL_KMOD_NONE, false);
            overlay.handle(event);
            const bool by_window = ui.handle(event, *play, controls.action_of(event));
            if (!by_window) {
                controls.handle(event);
            }
            return by_window;
        };
        // Returns the number of visible windows.
        const auto shown_after = [&](int frames) {
            for (int i = 0; i < frames; ++i) {
                play->advance(frame, controls.take(frame));
                overlay.begin_frame();
                ui.show(*play);
                ui.prepare(*play, target.extent());
                target.render(
                    [&](VkCommandBuffer commands, VkExtent2D extent) {
                        play->draw(commands, extent);
                        ui.draw(commands, extent, *play);
                        overlay.draw(commands);
                    },
                    play->clear_colour());
            }
            return ImGui::GetIO().MetricsRenderWindows;
        };
        CHECK(!ui.is_open());
        CHECK(shown_after(1) == 0);
        // The vitals are sprites and the player has all of its breath, so no plain line is drawn.
        CHECK(ImGui::GetIO().MetricsRenderVertices == 0);
        const auto at_start = play->save();

        {
            // The one part that is sprites: the vitals, on a target of 320 by 180 pixels.
            const auto sprites_of = [&](Ui& drawn) {
                return target.render(
                    [&](VkCommandBuffer commands, VkExtent2D extent) { drawn.draw(commands, extent, *play); },
                    {0.0F, 0.0F, 0.0F, 1.0F});
            };
            // `channel` is 0 for the red of a pixel, 1 for its green and 2 for its blue.
            const auto shade = [](const auto& image, std::size_t x, std::size_t y, std::size_t channel) {
                return std::to_integer<int>(image.rgba[(y * image.width + x) * 4 + channel]);
            };
            const auto has_status_bar = [&](Ui& drawn) {
                const auto sprites = sprites_of(drawn);
                // In the bar of the hit points, where no frame of the bar has less red than 147 and the player frame of
                // Steam is dark.
                return shade(sprites, 40, 8, 0) > 100;
            };
            if (game.install.is_steam_version()) {
                // The player frame of Steam: the bar of the hit points, the bar of the mana under it, and the portrait
                // in the ring.
                const auto sprites = sprites_of(ui);
                CHECK(shade(sprites, 35, 12, 0) > 100);
                CHECK(shade(sprites, 35, 12, 2) < 60);
                CHECK(shade(sprites, 35, 15, 2) > 100);
                CHECK(shade(sprites, 35, 15, 0) < 60);
                CHECK(!has_status_bar(ui));
                // The ring spans the pixels from 4 to 17 across and from 8 to 20 down.
                const auto ring_light = [&](const auto& image) {
                    int light = 0;
                    for (std::size_t y = 10; y < 19; ++y) {
                        for (std::size_t x = 6; x < 15; ++x) {
                            light += shade(image, x, y, 0) + shade(image, x, y, 1) + shade(image, x, y, 2);
                        }
                    }
                    return light;
                };
                // Not prepared, the frame has only the edge of its ring there.
                Ui unprepared(game, *graphics, target.render_pass());
                CHECK(ring_light(sprites_of(unprepared)) < 81 * 10);
                CHECK(ring_light(sprites) > 81 * 60);
                // The portrait is of the player as the scene shows it: when the player takes what it wears off in a
                // window, the portrait is taken again once the scene has dressed the player.
                const auto worn = *play->shown_dress();
                for (std::size_t place = play->character().carried.size(); place-- > 0;) {
                    if (play->character().carried[place].worn) {
                        play->take_off(place);
                    }
                }
                ui.prepare(*play, target.extent());
                CHECK(ring_light(sprites_of(ui)) == ring_light(sprites));
                change_from(worn, *play);
                ui.prepare(*play, target.extent());
                const int light_when_bare = ring_light(sprites_of(ui));
                CHECK(light_when_bare != ring_light(sprites));
                // The head is as large in the ring on another screen.
                ui.prepare(*play, {1280, 1024});
                CHECK(std::abs(ring_light(sprites_of(ui)) - light_when_bare) < 81 * 3 * 4);
                play->load(at_start);
                ui.prepare(*play, target.extent());
                // The level is white over the small plate.
                CHECK(shade(sprites, 10, 21, 0) > 200);
                // Without a name and a class, with the experience of the next level, poisoned and afraid: the
                // plate of the name is darker, the icon of the class is gone, and the frame has the small bar,
                // the drop and the skull.
                auto affected = at_start;
                auto& character = affected.players.front().character.value();
                character.name.clear();
                character.classes = {};
                character.experience = play->growth().next_level(character).shown;
                character.status_effects.poison = 1;
                character.status_effects.conditions[static_cast<std::size_t>(data::Condition::Afraid)] = 5.0F;
                play->load(affected);
                const auto affected_sprites = sprites_of(ui);
                const auto name_light = [&](const auto& image) {
                    int light = 0;
                    for (std::size_t y = 7; y < 12; ++y) {
                        for (std::size_t x = 21; x < 51; ++x) {
                            light += shade(image, x, y, 0);
                        }
                    }
                    return light;
                };
                CHECK(name_light(sprites) > name_light(affected_sprites) + 1000);
                // The icon of the first class of a new character is a blue shield.
                CHECK(shade(sprites, 17, 19, 2) > 100);
                CHECK(shade(affected_sprites, 17, 19, 2) < 30);
                // The blue of the small bar, the green of the drop and the red of the violet skull.
                CHECK(shade(sprites, 13, 21, 2) < 60);
                CHECK(shade(affected_sprites, 13, 21, 2) > 150);
                CHECK(shade(sprites, 46, 14, 1) < 120);
                CHECK(shade(affected_sprites, 46, 14, 1) > 180);
                CHECK(shade(sprites, 43, 14, 0) < 120);
                CHECK(shade(affected_sprites, 43, 14, 0) > 180);
                play->load(at_start);
                Ui asked(game, *graphics, target.render_pass(),
                         {.skin = {}, .parts = {{data::UiRole::Vitals, data::UiSkin::Collectors}}});
                CHECK(has_status_bar(asked));
                // The skins can change in play. The frame that comes back has its portrait again.
                const int light_before = ring_light(sprites_of(ui));
                ui.set_skins(game, {.skin = {}, .parts = {{data::UiRole::Vitals, data::UiSkin::Collectors}}});
                CHECK(has_status_bar(ui));
                ui.set_skins(game, {});
                CHECK(!has_status_bar(ui));
                ui.prepare(*play, target.extent());
                CHECK(ring_light(sprites_of(ui)) == light_before);
            } else {
                CHECK(has_status_bar(ui));
                ui.set_skins(game, {.skin = data::UiSkin::Plain, .parts = {}});
                CHECK(!has_status_bar(ui));
                ui.set_skins(game, {});
                CHECK(has_status_bar(ui));
            }
        }

        CHECK(!ui.is_page_open());
        ui.set_skins(game, {.skin = data::UiSkin::Plain, .parts = {}});
        ui.create_character();
        CHECK(ui.is_open());
        CHECK(ui.is_page_open());
        CHECK(shown_after(2) > 0);
        CHECK(taken(SDL_SCANCODE_W));
        CHECK(!controls.take(frame).steering.forward);
        CHECK(taken(SDL_SCANCODE_L));
        CHECK(taken(SDL_SCANCODE_ESCAPE));
        CHECK(ui.is_in_menu());
        ui.close_window();
        CHECK(!ui.is_open());
        CHECK(shown_after(1) == 0);
        CHECK(!taken(SDL_SCANCODE_W));
        CHECK(controls.take(frame).steering.forward);
        CHECK(!taken(SDL_SCANCODE_W, false));

        auto with_goal_reached = play->character();
        with_goal_reached.quests[4] = 1;
        with_goal_reached.quests[66] = 1;
        play->play_as(with_goal_reached);
        shown_after(1);
        CHECK(play->character().quests[4] == 1);
        for (const auto opens : {SDL_SCANCODE_L, SDL_SCANCODE_I, SDL_SCANCODE_B, SDL_SCANCODE_C}) {
            CAPTURE(opens);
            CHECK(taken(opens));
            CHECK(ui.is_open());
            CHECK(ui.is_page_open() != game.install.is_steam_version());
            CHECK(shown_after(2) > 0);
            CHECK(play->character().quests[4] == 2);
            CHECK(taken(opens));
            CHECK(!ui.is_open());
            CHECK(shown_after(1) == 0);
        }
        // The key of the menu closes a window too, and Escape does even as the key of another action.
        data::Settings other_keys;
        other_keys.bind("jump", 0, "Escape");
        other_keys.bind("menu", 0, "M");
        controls.set_keys(other_keys);
        for (const auto closes : {SDL_SCANCODE_ESCAPE, SDL_SCANCODE_M}) {
            CHECK(taken(SDL_SCANCODE_L));
            CHECK(taken(closes));
            CHECK(!ui.is_open());
        }
        controls.set_keys(data::Settings());
        // The window that V opens is one of Steam's own part alone.
        CHECK(!taken(SDL_SCANCODE_V));
        CHECK(!ui.is_open());
        for (const auto page_key : {Controls::Action::MousePage, Controls::Action::Help}) {
            CHECK(ui.press_page_key(page_key) != game.install.is_steam_version());
            CHECK(taken(SDL_SCANCODE_ESCAPE) != game.install.is_steam_version());
        }
        ui.set_skins(game, {});

        // The window of the settings takes the mouse, and the keys still control the player. Escape shuts it.
        const auto settings_shown = [&] {
            overlay.begin_frame();
            const auto changed = ui.show_settings(data::Settings(), window.get());
            ImGui::Render();
            CHECK(!changed);
            return ImGui::GetIO().MetricsRenderWindows;
        };
        CHECK(settings_shown() == 0);
        CHECK(taken(SDL_SCANCODE_PAUSE));
        CHECK(ui.is_open());
        settings_shown();
        CHECK(settings_shown() > 0);
        CHECK(!taken(SDL_SCANCODE_W));
        CHECK(!taken(SDL_SCANCODE_W, false));
        CHECK(taken(SDL_SCANCODE_ESCAPE));
        CHECK(!ui.is_open());
        CHECK(settings_shown() == 0);

        // A click on a saved game is reported once. The window stays until that game is loaded.
        const TemporaryDirectory folder;
        const auto brom = data::new_character_id();
        data::Save saved;
        saved.players.front().character.emplace().id = brom;
        data::write_save(folder.path, {brom}, saved, std::nullopt);
        ui.keep_saves_in(folder.path, [](const std::string& message) { FAIL_CHECK(message); });
        ui.set_skins(game, {.skin = data::UiSkin::Plain, .parts = {}});
        ui.choose_save();
        CHECK(shown_after(2) > 0);
        CHECK(!ui.take_chosen_save());
        auto& io = ImGui::GetIO();
        const float below_title = ImGui::GetFrameHeight() / 2.0F;
        io.AddMousePosEvent(io.DisplaySize.x / 2.0F, io.DisplaySize.y / 2.0F + below_title);
        for (const bool down : {true, false}) {
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, down);
            shown_after(1);
        }
        CHECK(ui.take_chosen_save() == data::save_file(folder.path, {brom}));
        CHECK(ui.sounds().take().size() == (game.install.is_steam_version() ? 0 : 1));
        CHECK(!ui.take_chosen_save());
        CHECK(ui.is_open());
        ui.close_window();
        CHECK(!ui.is_open());
        ui.set_skins(game, {});

        // A conversation opens its window by itself, in either version by the rules of either.
        const auto speak = [&] {
            stand_before(*play, 37);
            shown_after(3);
            play->use_interaction_target();
            shown_after(3);
            REQUIRE(play->talk() != nullptr);
            CHECK(ui.is_open());
            return ImGui::GetIO().MetricsRenderWindows;
        };
        const auto topics_light = [&] {
            const auto image = target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                {0.0F, 0.0F, 0.0F, 1.0F});
            return light_of(image, 215, 108, 50, 50);
        };
        for (const auto rules : {data::GameVersion::Collectors, data::GameVersion::Steam}) {
            const bool stands = rules == data::GameVersion::Collectors;
            CAPTURE(stands);
            play->set_rules({{data::RuleGroup::Conversation, rules}});
            CHECK(topics_light() == 0);
            CHECK(speak() == 0);
            CHECK(topics_light() > 0);
            // By the rules of Steam, to use the same NPC again ends the conversation and begins no other.
            play->use_interaction_target();
            shown_after(4);
            CHECK((play->talk() != nullptr) == stands);

            speak();
            if (stands) {
                CHECK(taken(SDL_SCANCODE_B));
                CHECK(shown_after(1) == 0);
            }
            // The keys still control the player, or go to the window: Space closes that of the Collector's Edition.
            CHECK(taken(SDL_SCANCODE_SPACE) == stands);
            CHECK(taken(SDL_SCANCODE_SPACE, false) == stands);
            shown_after(4);
            CHECK(play->player().movement.is_airborne() != stands);
            if (!stands) {
                // To open a window ends the conversation, and the window does not open.
                REQUIRE(play->talk() != nullptr);
                CHECK(taken(SDL_SCANCODE_B));
                CHECK(shown_after(4) == 0);
            }
            CHECK((play->talk() == nullptr) == (!stands || !game.install.is_steam_version()));
            play->end_talk();
            shown_after(4);

            // A press of the mouse asks about the first topic, and one on the cross ends the conversation.
            using Topic = simulation::NpcScript::Topic;
            const auto press_at = [&](float x, float y) {
                SDL_Event event{};
                event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = true;
                event.button.x = x;
                event.button.y = y;
                ui.handle(event, *play);
                shown_after(4);
            };
            speak();
            REQUIRE(!play->talk()->topics.empty());
            const auto asked = play->talk()->topics.front();
            REQUIRE(asked.kind != Topic::Kind::Asked);
            const bool below_gap = asked.kind == Topic::Kind::New;
            const bool in_steam = game.install.is_steam_version();
            press_at(240.0F, in_steam ? (below_gap ? 117.5F : 114.5F) : (below_gap ? 119.5F : 116.0F));
            REQUIRE(play->talk() != nullptr);
            CHECK(std::ranges::any_of(play->talk()->topics, [&](const Topic& topic) {
                return topic.text == asked.text && topic.kind == Topic::Kind::Asked;
            }));
            press_at(in_steam ? 267.5F : 310.0F, in_steam ? 108.0F : 100.0F);
            CHECK(play->talk() == nullptr);
        }

        // The plain window, and Escape, which ends the conversation.
        ui.set_skins(game, {.skin = {}, .parts = {{data::UiRole::Conversation, data::UiSkin::Plain}}});
        CHECK(speak() > 0);
        CHECK(taken(SDL_SCANCODE_ESCAPE));
        CHECK(shown_after(4) == 0);
        CHECK(play->talk() == nullptr);
        CHECK(!ui.is_open());

        // What the messenger says to that is in a box at the top middle of the screen.
        const auto box_light = [&] {
            const auto image = target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                {0.0F, 0.0F, 0.0F, 1.0F});
            int light = 0;
            for (std::size_t y = 22; y < 34; ++y) {
                for (std::size_t x = 140; x < 180; ++x) {
                    light += std::to_integer<int>(image.rgba[(y * image.width + x) * 4]);
                }
            }
            return light;
        };
        CHECK(box_light() > 1000);
        ui.set_skins(game, {.skin = {}, .parts = {{data::UiRole::OverheadTexts, data::UiSkin::Plain}}});
        CHECK(box_light() == 0);
        ui.set_skins(game, {});
        play->set_rules({});

        // The plain window of a corpse takes the mouse, and the keys still control the player.
        ui.set_skins(game, {.skin = {}, .parts = {{data::UiRole::Loot, data::UiSkin::Plain}}});
        auto with_body = at_start;
        auto& body = with_body.segments.front().levels.front().creatures.front();
        const auto& player = with_body.players.front();
        const float faces = player.heading * 6.2831853F / 1024.0F;
        body.position = player.position + formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 800.0F;
        body.corpse_seconds = 60.0F;
        body.holds = {228, 256};
        play->load(with_body);
        shown_after(2);
        CHECK(!ui.is_open());
        play->use_interaction_target();
        CHECK(shown_after(3) > 0);
        REQUIRE(play->searched() != nullptr);
        CHECK(play->searched()->holds.size() == 2);
        CHECK(ui.is_open());
        CHECK(!taken(SDL_SCANCODE_W));
        CHECK(!taken(SDL_SCANCODE_W, false));
        CHECK(taken(SDL_SCANCODE_ESCAPE));
        shown_after(2);
        CHECK(!ui.is_open());
        play->use_interaction_target();
        CHECK(shown_after(2) > 0);
        play->use_interaction_target();
        play->advance(frame, {});
        CHECK(play->take_notices().size() == 2);
        shown_after(2);
        CHECK(play->searched() == nullptr);
        CHECK(!ui.is_open());

        // The plain window of a trap opens when the player uses a trapped chest of the overworld, and takes the
        // keys. Escape leaves the trap.
        const auto before_chest = before_trapped_chest(game, at_start);
        play->load(before_chest);
        ui.set_skins(game, {.skin = {}, .parts = {{data::UiRole::Lock, data::UiSkin::Plain}}});
        shown_after(2);
        CHECK(!ui.is_open());
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        CHECK(shown_after(2) > 0);
        CHECK(ui.is_open());
        CHECK(taken(SDL_SCANCODE_W));
        CHECK(taken(SDL_SCANCODE_W, false));
        CHECK(taken(SDL_SCANCODE_ESCAPE));
        CHECK(play->lock() == nullptr);
        CHECK(shown_after(2) == 0);
        CHECK(!ui.is_open());

        // The screen of the Collector's Edition, which a game of Steam has for who asks, is sprites. Its frame is
        // 350 by 221 pixels of a screen 600 high, in the middle across and 32 above the lower edge.
        // Its button INVENTORY opens the plain window of the pack.
        ui.set_skins(game, {.skin = {}, .parts = {{data::UiRole::Lock, data::UiSkin::Collectors},
                                                  {data::UiRole::Inventory, data::UiSkin::Plain}}});
        // The pixels of the target to a pixel of the screen's layout, and the top left corner of its frame in pixels
        // of the target.
        float across = 180.0F / 600.0F;
        float down = across;
        float frame_left = (533.0F - 175.0F) * across;
        float frame_top = (600.0F - 221.0F - 32.0F) * down;
        // Of what `ui` draws inside a rectangle of the layout, from the top left corner of the frame.
        const auto light_between = [&](float left, float top, float right, float bottom) {
            const auto sprites = target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                {0.0F, 0.0F, 0.0F, 1.0F});
            int light = 0;
            for (auto y = static_cast<std::size_t>(frame_top + top * down) + 1;
                 y < static_cast<std::size_t>(frame_top + bottom * down); ++y) {
                for (auto x = static_cast<std::size_t>(frame_left + left * across) + 1;
                     x < static_cast<std::size_t>(frame_left + right * across); ++x) {
                    light += std::to_integer<int>(sprites.rgba[(y * sprites.width + x) * 4]);
                }
            }
            return light;
        };
        // Above the action bar of Steam.
        const auto frame_light = [&] { return light_between(0.0F, 0.0F, 350.0F, 200.0F); };
        // A press and a release of the left mouse button at `x`, `y` from the top left corner of the frame.
        const auto pressed_at = [&](float x, float y) {
            bool by_window = true;
            for (const bool is_down : {true, false}) {
                SDL_Event event{};
                event.type = is_down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                event.button.windowID = SDL_GetWindowID(window.get());
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = is_down;
                event.button.x = frame_left + x * across;
                event.button.y = frame_top + y * down;
                overlay.handle(event);
                by_window = ui.handle(event, *play) && by_window;
            }
            return by_window;
        };
        // Presses the frame of each symbol to find while the pointer is at that symbol of the ring, until the attempt
        // ends. The middle of the first frame is at `x`, `y`, and each next one is `step` further across. At the
        // best chance the pointer of Steam takes 17 seconds for its ring, after the 3 of the countdown.
        const auto pick_symbols = [&](float x, float y, float step) {
            for (int frames = 0; play->lock() != nullptr && frames < 1500; ++frames) {
                const auto& attempt = play->lock()->attempt;
                const auto place = std::min(static_cast<std::size_t>(attempt.position()), std::size_t{6});
                const auto wanted_symbols = attempt.wanted_symbols();
                const auto under = attempt.ring()[place];
                const auto wanted = std::ranges::find(wanted_symbols, under, &rules::LockAttempt::WantedSymbol::symbol);
                if (attempt.running() && wanted != wanted_symbols.end() && !wanted->found) {
                    pressed_at(x + step * static_cast<float>(wanted - wanted_symbols.begin()), y);
                } else {
                    play->advance(frame, {});
                }
            }
        };
        CHECK(frame_light() == 0);
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        CHECK(shown_after(2) == 0);
        CHECK(ui.is_open());
        CHECK(taken(SDL_SCANCODE_W));
        CHECK(taken(SDL_SCANCODE_W, false));
        CHECK(frame_light() > 10000);
        // Its buttons are 81 by 23, at 247 across and every 24 down from 106. The last is LEAVE.
        CHECK(pressed_at(287, 189));
        CHECK(play->lock() == nullptr);
        CHECK(shown_after(2) == 0);
        CHECK(!ui.is_open());
        CHECK(frame_light() == 0);

        // The first button starts the three seconds before the pointer runs. A press on the frame of a symbol to
        // find, 37 by 37 at 164 down and every 42 across from 32, picks the symbol.
        play->use_interaction_target();
        shown_after(1);
        CHECK(pressed_at(287, 117));
        REQUIRE(play->lock() != nullptr);
        CHECK(play->lock()->attempt.countdown() > 0.0F);
        pick_symbols(50.0F, 182.0F, 42.0F);
        CHECK(play->lock() == nullptr);
        // The trap is disarmed: the chest has none at its next use.
        play->use_interaction_target();
        CHECK(play->lock() == nullptr);
        CHECK(shown_after(2) == 0);
        CHECK(!ui.is_open());

        // A player with the skill has a better chance with a lockpick, item 198, which it chooses until the pointer
        // runs. The third button, INVENTORY, opens the window of what it carries over the screen.
        auto with_lockpick = before_chest;
        auto& skilled = with_lockpick.players.front().character.value();
        const auto disarm_trap = rules::LockAttempt::skills(game.install.is_steam_version()).disarm_trap;
        skilled.skills[static_cast<std::uint8_t>(disarm_trap)] = 6;
        skilled.carried.push_back({.item = 198});
        play->load(with_lockpick);
        shown_after(1);
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        const int chance = play->lock()->attempt.chance();
        CHECK(play->lock()->helper == 0);
        // The lockpick has its icon over the buttons at 254, 69: 66 by 33 in a game of the Collector's Edition, and
        // 52 by 52 from the pages of Steam's icons in a game of Steam.
        const auto icon_light = [&] { return light_between(254.0F, 69.0F, 320.0F, 102.0F); };
        const int without_icon = icon_light();
        play->choose_for_lock(play->character().carried.size() - 1);
        CHECK(play->lock()->helper == 198);
        CHECK(play->lock()->attempt.chance() > chance);
        CHECK(icon_light() != without_icon);
        play->choose_for_lock({});
        CHECK(play->lock()->helper == 0);
        CHECK(play->lock()->attempt.chance() == chance);
        CHECK(icon_light() == without_icon);
        // An item that is no lockpick cannot be chosen.
        REQUIRE(play->character().carried.front().item != 198);
        play->choose_for_lock(0);
        CHECK(play->lock()->helper == 0);
        CHECK(play->lock()->attempt.chance() == chance);
        CHECK(icon_light() == without_icon);
        ui.set_skins(game, {.skin = {}, .parts = {{data::UiRole::Lock, data::UiSkin::Collectors},
                                                  {data::UiRole::Inventory, data::UiSkin::Plain}}});
        shown_after(1);
        CHECK(pressed_at(287, 165));
        CHECK(shown_after(2) > 0);
        CHECK(taken(SDL_SCANCODE_ESCAPE));
        CHECK(shown_after(2) == 0);
        REQUIRE(play->lock() != nullptr);
        // Once the player has started, the choice stays as it is.
        play->start_lock();
        for (int frames = 0; frames < 200 && !play->lock()->attempt.running(); ++frames) {
            play->advance(frame, {});
        }
        REQUIRE(play->lock() != nullptr);
        play->choose_for_lock(play->character().carried.size() - 1);
        CHECK(play->lock()->helper == 0);
        CHECK(play->lock()->attempt.chance() == chance);
        CHECK(taken(SDL_SCANCODE_ESCAPE));
        CHECK(play->lock() == nullptr);

        // A lockpick that helped is used up: the player has one, which is gone once its attempt has come to an end.
        play->load(with_lockpick);
        shown_after(1);
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        play->choose_for_lock(play->character().carried.size() - 1);
        CHECK(play->character().carries(198));
        shown_after(1);
        CHECK(pressed_at(287, 117));
        pick_symbols(50.0F, 182.0F, 42.0F);
        CHECK(play->lock() == nullptr);
        CHECK(!play->character().carries(198));

        if (game.install.is_steam_version()) {
            // Unasked, a game of Steam has the screen of Steam, which is sprites. Its layout is 1280 by 1024 over the
            // middle of the screen, as wide as four thirds of the height: 240 of the 320 pixels here. Its panel is
            // 380 by 433 at 760, 296.
            ui.set_skins(game, {});
            across = 240.0F / 1280.0F;
            down = 180.0F / 1024.0F;
            frame_left = 40.0F + 760.0F * across;
            frame_top = 296.0F * down;
            const auto panel_light = [&] { return light_between(0.0F, 0.0F, 380.0F, 433.0F); };
            const auto moved_to = [&](float x, float y) {
                SDL_Event event{};
                event.type = SDL_EVENT_MOUSE_MOTION;
                event.motion.windowID = SDL_GetWindowID(window.get());
                event.motion.x = frame_left + x * across;
                event.motion.y = frame_top + y * down;
                ui.handle(event, *play);
            };
            skilled.skills[static_cast<std::uint8_t>(rules::LockAttempt::skills(true).bash)] = 6;
            play->load(with_lockpick);
            shown_after(1);
            CHECK(panel_light() == 0);
            play->use_interaction_target();
            REQUIRE(play->lock() != nullptr);
            CHECK(shown_after(2) == 0);
            CHECK(ui.is_open());
            CHECK(taken(SDL_SCANCODE_W));
            CHECK(taken(SDL_SCANCODE_W, false));
            CHECK(panel_light() > 10000);
            // Its buttons are 112 by 27, at 225 across and every 26 down from 335: the attempt, BASH and LEAVE. The
            // button under the mouse is lit.
            const auto light_of_leave = [&] { return light_between(225.0F, 387.0F, 337.0F, 414.0F); };
            moved_to(180.0F, 20.0F);
            const int unlit = light_of_leave();
            moved_to(281.0F, 400.0F);
            CHECK(light_of_leave() > unlit);
            // The lockpicks that the player carries are in three places of 56 by 56, every 54 across from 44, 352:
            // items 198, 615 and 230. A press on one chooses it, and a press on the chosen one puts it back.
            const int unaided = play->lock()->attempt.chance();
            CHECK(pressed_at(72.0F, 380.0F));
            CHECK(play->lock()->helper == 198);
            CHECK(play->lock()->attempt.chance() > unaided);
            pressed_at(126.0F, 380.0F);
            CHECK(play->lock()->helper == 198);
            pressed_at(72.0F, 380.0F);
            CHECK(play->lock()->helper == 0);
            CHECK(play->lock()->attempt.chance() == unaided);
            // The cross in the corner of the panel, 17 by 17 at 324, 32, leaves.
            CHECK(pressed_at(332.0F, 40.0F));
            CHECK(play->lock() == nullptr);
            CHECK(shown_after(2) == 0);
            CHECK(!ui.is_open());
            CHECK(panel_light() == 0);

            // BASH breaks at the trap, which fills the bar or ends the attempt.
            play->use_interaction_target();
            shown_after(1);
            REQUIRE(play->lock() != nullptr);
            const auto bashed_at = [&] {
                const auto* lock = play->lock();
                return lock == nullptr || lock->attempt.bash_progress() > 0 || lock->attempt.jammed();
            };
            for (int presses = 0; presses < 20 && !bashed_at(); ++presses) {
                pressed_at(281.0F, 374.0F);
                CHECK(ui.sounds().take().size() == 2);
            }
            CHECK(bashed_at());
            pressed_at(281.0F, 400.0F);
            CHECK(play->lock() == nullptr);

            // The first button starts the three seconds before the pointer runs. A press on the frame of a symbol to
            // find, 56 by 56 at 259 down and every 54 across from 52, picks the symbol.
            play->load(with_lockpick);
            shown_after(1);
            play->use_interaction_target();
            shown_after(1);
            CHECK(pressed_at(281.0F, 348.0F));
            REQUIRE(play->lock() != nullptr);
            CHECK(play->lock()->attempt.countdown() > 0.0F);
            pick_symbols(80.0F, 287.0F, 54.0F);
            CHECK(play->lock() == nullptr);
            play->use_interaction_target();
            CHECK(play->lock() == nullptr);
            CHECK(shown_after(2) == 0);
            CHECK(!ui.is_open());
        }
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: the keys of the Collector's Edition open the page of the mouse and the help, which a new game "
          "begins with") {
    for (const auto& root : install_dirs<CollectorsEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const std::unique_ptr<SDL_Window, void (*)(SDL_Window*)> window(
            SDL_CreateWindow("", 800, 600, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
        REQUIRE(window != nullptr);
        const LoadedGame game(root);
        // As large as the layout of the pages.
        render::OffscreenTarget target(*graphics, {800, 600}, VK_FORMAT_B8G8R8A8_UNORM);
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        // No skin changes these pages.
        Ui ui(game, *graphics, target.render_pass(), {.skin = data::UiSkin::Plain, .parts = {}},
              VK_FORMAT_B8G8R8A8_UNORM);
        data::Settings settings;
        const Controls controls{settings};
        const auto drawn = [&] {
            overlay.begin_frame();
            ui.advance(frame, *play);
            ui.show(*play);
            ImGui::Render();
            return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                                 {0.0F, 0.0F, 0.0F, 1.0F});
        };
        // As the game program has it.
        const auto takes_key = [&](SDL_Scancode scancode) {
            const auto event = key(scancode, true);
            const auto action = controls.action_of(event);
            return ui.press_page_key(action) || ui.handle(event, *play, action);
        };
        const auto press_at = [&](float x, float y, std::uint8_t button = SDL_BUTTON_LEFT) {
            for (const bool is_down : {true, false}) {
                SDL_Event event{};
                event.type = is_down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                event.button.windowID = SDL_GetWindowID(window.get());
                event.button.button = button;
                event.button.down = is_down;
                event.button.x = x;
                event.button.y = y;
                ui.handle(event, *play);
            }
        };
        // Has the settings as the player leaves them, and returns whether that changes them.
        const auto changes = [&] {
            const auto changed = ui.show_settings(settings, window.get());
            if (changed) {
                settings = *changed;
                ui.set_options(settings.options);
            }
            return changed.has_value();
        };
        const auto shows_page = [&] { return light_of(drawn(), 281, 264, 280, 12) > 1000; };
        drawn();

        CHECK(!takes_key(SDL_SCANCODE_W));
        CHECK(takes_key(SDL_SCANCODE_V));
        CHECK(ui.is_page_open());
        const auto place = ui.cursor_place(*play, target.extent());
        REQUIRE(place);
        CHECK(place->x == 500.0F);
        CHECK(place->y == 300.0F);
        CHECK(shows_page());
        // The right arrow of X, and the two lines.
        press_at(532, 285);
        press_at(270, 358);
        press_at(270, 376);
        CHECK(!changes());
        CHECK(takes_key(SDL_SCANCODE_V));
        CHECK(!ui.is_open());
        auto expected = settings.options;
        expected.mouse_x_sensitivity = 51;
        expected.mouse_y_locked = true;
        expected.mouse_y_inverted = true;
        CHECK(changes());
        CHECK(settings.options == expected);
        CHECK(!changes());
        CHECK(!shows_page());

        // Z locks the axis without the page and on it, where the change waits as any other.
        CHECK(takes_key(SDL_SCANCODE_Z));
        CHECK(changes());
        CHECK(!settings.options.mouse_y_locked);
        CHECK(takes_key(SDL_SCANCODE_V));
        CHECK(takes_key(SDL_SCANCODE_Z));
        CHECK(!changes());
        press_at(550, 220);
        CHECK(!ui.is_open());
        CHECK(changes());
        CHECK(settings.options.mouse_y_locked);
        CHECK(takes_key(SDL_SCANCODE_V));
        CHECK(takes_key(SDL_SCANCODE_SPACE));
        CHECK(!ui.is_open());
        CHECK(!changes());

        CHECK(!ui.hides_cursor(*play));
        CHECK(takes_key(SDL_SCANCODE_SLASH));
        CHECK(ui.is_page_open());
        CHECK(ui.hides_cursor(*play));
        const auto first = drawn();
        CHECK(light_of(first, 100, 80, 400, 200) > 10000);
        press_at(700, 500);
        CHECK(drawn() == first);
        press_at(700, 500, SDL_BUTTON_RIGHT);
        const auto second = drawn();
        CHECK(second != first);
        CHECK(takes_key(SDL_SCANCODE_S));
        CHECK(drawn() != second);
        press_at(700, 500);
        CHECK(takes_key(SDL_SCANCODE_W));
        CHECK(drawn() == first);
        CHECK(takes_key(SDL_SCANCODE_V));
        CHECK(drawn() == first);
        CHECK(takes_key(SDL_SCANCODE_SLASH));
        CHECK(!ui.is_open());

        ui.create_character();
        drawn();
        CHECK(takes_key(SDL_SCANCODE_SLASH));
        CHECK(!ui.hides_cursor(*play));
        drawn();
        auto* new_character = ImGui::FindWindowByName("A new character");
        REQUIRE(new_character != nullptr);
        ImGui::ActivateItemByID(new_character->GetID("Play"));
        drawn();
        drawn();
        CHECK(drawn() == first);
        CHECK(takes_key(SDL_SCANCODE_ESCAPE));
        drawn();
        CHECK(!ui.is_open());
        // A saved game is loaded in place of the new one.
        ui.create_character();
        drawn();
        ui.close_window();
        drawn();
        CHECK(!ui.is_open());
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: a press on the character page of the Collector's Edition raises an attribute and a skill, and "
          "its cross closes it") {
    for (const auto& root : install_dirs<CollectorsEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const std::unique_ptr<SDL_Window, void (*)(SDL_Window*)> window(
            SDL_CreateWindow("", 800, 600, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
        REQUIRE(window != nullptr);
        const LoadedGame game(root);
        // As large as the layout of the page.
        render::OffscreenTarget target(*graphics, {800, 600}, VK_FORMAT_B8G8R8A8_UNORM);
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        Ui ui(game, *graphics, target.render_pass(), {}, VK_FORMAT_B8G8R8A8_UNORM);
        const auto drawn = [&] {
            overlay.begin_frame();
            ui.show(*play);
            ImGui::Render();
            CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
            return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                                 {0.0F, 0.0F, 0.0F, 1.0F});
        };
        const auto pressed_at = [&](float x, float y) {
            for (const bool is_down : {true, false}) {
                SDL_Event event{};
                event.type = is_down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                event.button.windowID = SDL_GetWindowID(window.get());
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = is_down;
                event.button.x = x;
                event.button.y = y;
                overlay.handle(event);
                ui.handle(event, *play);
            }
        };
        // The places of the two halves of the page, below the status bar and the compass.
        const auto left_light = [&] { return light_of(drawn(), 8, 68, 183, 455); };
        const auto right_light = [&] { return light_of(drawn(), 393, 68, 399, 410); };
        auto saved = play->save();
        auto& saved_character = saved.players.front().character.value();
        saved_character.points = 100000;
        saved_character.skills.clear();
        play->load(saved);
        const auto& character = play->character();
        CHECK(left_light() < 1000);
        CHECK(right_light() < 1000);

        CHECK(press_in(ui, SDL_SCANCODE_C, *play));
        CHECK(ui.is_open());
        CHECK(left_light() > 100000);
        CHECK(right_light() > 100000);

        const int strength = character.attributes[data::Strength];
        const int price = play->growth().price(character, data::Strength);
        pressed_at(100.0F, 120.0F);
        CHECK(character.attributes[data::Strength] == strength + 1);
        CHECK(character.points == 100000 - price);
        const std::vector<std::int32_t> rising_sounds{27};
        CHECK(ui.sounds().take() == rising_sounds);

        // The first skill of the first group, which the page lists because a Fighter may start it.
        const auto& rules = game.tables.character_rules;
        const auto first = std::ranges::find_if(rules.skill_order, [&](std::uint8_t skill) {
            return rules.skills[skill].group == data::SkillGroup::Weapons && play->growth().may_have(character, skill);
        });
        REQUIRE(first != rules.skill_order.end());
        const int points = character.points;
        const auto price_of_skill = play->growth().price_of_skill(character, *first);
        REQUIRE(price_of_skill);
        const auto without_level = light_of(drawn(), 413, 146, 35, 35);
        pressed_at(430.0F, 160.0F);
        CHECK(character.skills.at(*first) == 1);
        CHECK(character.points == points - *price_of_skill);
        CHECK(ui.sounds().take() == rising_sounds);
        // The icon has its colours now, a level and sparks.
        CHECK(light_of(drawn(), 413, 146, 35, 35) != without_level);

        // Nothing is there.
        pressed_at(300.0F, 560.0F);
        CHECK(ui.is_open());
        pressed_at(775.0F, 35.0F);
        CHECK(!ui.is_open());
        CHECK(left_light() < 1000);
        CHECK(right_light() < 1000);

        // A dead player raises nothing.
        saved.players.front().character->hit_points = 0;
        play->load(saved);
        CHECK(press_in(ui, SDL_SCANCODE_C, *play));
        drawn();
        pressed_at(100.0F, 120.0F);
        CHECK(character.points == 100000);
        CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        CHECK(!ui.is_open());
        CHECK(ui.sounds().take().empty());

        // The page is where a player finds that it has risen a level.
        saved_character.hit_points = 10;
        saved_character.experience = play->growth().next_level(character).asked;
        play->load(saved);
        const int level = character.level;
        CHECK(press_in(ui, SDL_SCANCODE_C, *play));
        CHECK(character.level > level);
        CHECK(ui.sounds().take() == rising_sounds);
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: in the Collector's Edition the player puts on, takes off, drops, identifies, mends, mixes, uses "
          "and keeps what is in its pack by presses, and chooses a lockpick from it") {
    using data::ItemRecord;
    using rules::PackTab;
    for (const auto& root : install_dirs<CollectorsEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        const auto& items = game.tables.items;
        // As large as the layout of the page, whose left edge is then at 445.
        render::OffscreenTarget target(*graphics, {800, 600});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        IMGUI_CHECKVERSION();
        const std::unique_ptr<ImGuiContext, void (*)(ImGuiContext*)> gui(ImGui::CreateContext(), ImGui::DestroyContext);
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().DisplaySize = {800.0F, 600.0F};
        ImGui::GetIO().Fonts->Build();
        Ui ui(game, *graphics, target.render_pass());
        const auto show = [&] {
            ImGui::NewFrame();
            ui.show(*play);
            ImGui::Render();
            CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
            return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                                 {0.0F, 0.0F, 0.0F, 1.0F});
        };
        const auto pressed_at = [&](float x, float y, std::uint8_t button = SDL_BUTTON_LEFT) {
            for (const bool is_down : {true, false}) {
                SDL_Event event{};
                event.type = is_down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                event.button.button = button;
                event.button.down = is_down;
                event.button.x = x;
                event.button.y = y;
                ui.handle(event, *play);
            }
            show();
        };
        const auto open_tab = [&](PackTab tab) {
            pressed_at(460.0F, 100.0F + 27.0F * static_cast<float>(tab));
        };
        // Presses the item where `tab`, which is open, lists it.
        const auto press_on = [&](PackTab tab, std::int32_t item, std::uint8_t button = SDL_BUTTON_LEFT) {
            const auto places = rules::listed_in(tab, play->character(), items);
            const auto place = std::ranges::find(places, item, [&](std::size_t each) {
                return play->character().carried[each].item;
            });
            REQUIRE(place != places.end());
            const auto index = place - places.begin();
            REQUIRE(index < 15);
            pressed_at(560.0F + 71.0F * static_cast<float>(index % 3), 100.0F + 71.0F * static_cast<float>(index / 3),
                       button);
        };
        const auto first = [&](const auto& is_wanted) {
            std::size_t number = 1;
            while (!is_wanted(items.item(number))) {
                ++number;
            }
            return static_cast<std::int32_t>(number);
        };
        const auto carried_of = [&](std::int32_t item) {
            const auto& carried = play->character().carried;
            const auto found = std::ranges::find(carried, item, &data::Character::Carried::item);
            return found != carried.end() ? *found : data::Character::Carried{.item = 0, .amount = 0};
        };
        constexpr std::int32_t lockpick = 198;
        const auto shield = first([](const ItemRecord& item) {
            return item.category == ItemRecord::Shield && item.has(ItemRecord::ShownOnCharacter);
        });
        const auto weapon = first([](const ItemRecord& item) { return item.category == ItemRecord::Weapon; });
        const auto armour = first([](const ItemRecord& item) {
            return item.category == ItemRecord::Armour && item.needs_identifying() && item.durability > 60 &&
                   item.world_model != 0;
        });
        const auto potion = first([](const ItemRecord& item) {
            return item.category == ItemRecord::Potion && item.use_effect == ItemRecord::RestoreHealth &&
                   item.has(ItemRecord::Stackable) && item.world_model != 0;
        });
        const auto letter = first([](const ItemRecord& item) { return item.pickup_text != 0; });
        const auto& recipe = game.tables.spells.reagents.front();
        const auto reagent_of = [&](int kind) {
            return first([&](const ItemRecord& item) {
                return item.category == ItemRecord::Reagent && item.kind == kind;
            });
        };

        auto saved = play->save();
        auto& saved_character = saved.players.front().character.value();
        saved_character.hit_points = 1;
        saved_character.skills[21] = 1;
        saved_character.skills[28] = items.item(static_cast<std::size_t>(armour)).identify_level;
        saved_character.carried = {{shield, 1},
                                   {.item = armour, .condition = 10, .identified = false},
                                   {potion, 5},
                                   {.item = weapon, .duplicate = true},
                                   {.item = letter}};
        std::vector<std::int32_t> reagents;
        for (const auto& part : recipe.parts) {
            const auto reagent = reagent_of(part.kind);
            if (std::ranges::find(reagents, reagent) == reagents.end()) {
                reagents.push_back(reagent);
                saved_character.carried.push_back({reagent, 90});
            }
        }
        play->load(saved);
        const auto& character = play->character();

        const auto closed = show().rgba;
        CHECK(press_in(ui, SDL_SCANCODE_I, *play));
        CHECK(ui.is_open());
        CHECK(show().rgba != closed);

        // The player shows through the hole of the page of the gear, dressed as the scene shows it. The numbers are at
        // the lower edge of the page.
        const auto player_light = [&] {
            ui.prepare(*play, {800, 600});
            return light_of(show(), 106, 200, 109, 235);
        };
        const auto numbers_light = [&] { return light_of(show(), 38, 474, 239, 60); };
        CHECK(light_of(show(), 106, 200, 109, 235) < 1000);
        const auto without_shield = player_light();
        CHECK(without_shield > 100000);
        CHECK(numbers_light() > 10000);
        const auto bare = *play->shown_dress();
        press_on(PackTab::Equip, shield);
        CHECK(carried_of(shield).worn);
        CHECK(ui.is_open());
        change_from(bare, *play);
        const auto with_shield = player_light();
        CHECK(with_shield != without_shield);

        // Neither the page of the gear nor what is on it is there while the quantity box is open.
        press_on(PackTab::Equip, armour, SDL_BUTTON_RIGHT);
        CHECK(numbers_light() == 0);
        pressed_at(285.0F, 296.0F);
        CHECK(carried_of(shield).worn);
        // The cross of the box.
        pressed_at(289.0F, 201.0F);
        const auto dressed = *play->shown_dress();
        pressed_at(285.0F, 296.0F);
        CHECK(!carried_of(shield).worn);
        CHECK(ui.is_open());
        change_from(dressed, *play);
        CHECK(player_light() == without_shield);

        // The quantity box, whose upper button is at 242, 236 and the lower one, DROP, at 242, 269.
        press_on(PackTab::Equip, armour, SDL_BUTTON_RIGHT);
        pressed_at(250.0F, 240.0F);
        CHECK(carried_of(armour).identified);
        press_on(PackTab::Equip, armour, SDL_BUTTON_RIGHT);
        pressed_at(250.0F, 240.0F);
        CHECK(carried_of(armour).condition == 20);
        open_tab(PackTab::Potion);
        press_on(PackTab::Potion, potion, SDL_BUTTON_RIGHT);
        // Its right arrow, twice. Under the box neither the tabs nor the cross answer, nor does Escape.
        pressed_at(225.0F, 265.0F);
        pressed_at(225.0F, 265.0F);
        open_tab(PackTab::Equip);
        pressed_at(445.0F + 320.0F, 60.0F);
        CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        CHECK(ui.is_open());
        pressed_at(250.0F, 275.0F);
        CHECK(carried_of(potion).amount == 2);

        // The key 3 puts what is under the pointer on the panel, whose third icon is at 706, 514.
        const auto key_sounds = [&] {
            ui.sounds().take();
            ui.press_quick_slot(2, *play);
            return ui.sounds().take();
        };
        const auto third_icon_light = [&] { return light_of(show(), 706, 514, 25, 25); };
        const auto without_item = third_icon_light();
        CHECK(key_sounds() == std::vector<std::int32_t>{22});
        SDL_Event onto_item{};
        onto_item.type = SDL_EVENT_MOUSE_MOTION;
        onto_item.motion.x = 560.0F;
        onto_item.motion.y = 100.0F;
        ui.handle(onto_item, *play);
        CHECK(key_sounds() == std::vector<std::int32_t>{25});
        CHECK(character.quick_slots[2] == potion);
        CHECK(third_icon_light() != without_item);
        open_tab(PackTab::All);
        ui.handle(onto_item, *play);
        CHECK(key_sounds() == std::vector<std::int32_t>{22});
        open_tab(PackTab::Equip);
        CHECK(key_sounds().empty());
        pressed_at(715.0F, 520.0F);
        CHECK(ui.is_open());
        open_tab(PackTab::Junk);
        pressed_at(715.0F, 520.0F);
        CHECK(character.hit_points > 1);
        CHECK(!ui.is_open());

        CHECK(press_in(ui, SDL_SCANCODE_I, *play));
        open_tab(PackTab::Junk);
        press_on(PackTab::Junk, weapon);
        CHECK(rules::listed_in(PackTab::Junk, character, items).empty());

        // A letter closes the pack and opens its text.
        open_tab(PackTab::Letters);
        press_on(PackTab::Letters, letter);
        CHECK(ui.is_open());
        CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        CHECK(!ui.is_open());
        CHECK(carried_of(letter).amount == 1);
        CHECK(press_in(ui, SDL_SCANCODE_I, *play));

        // The reagents that are in the mixture leave the list, and the first that is left moves up.
        open_tab(PackTab::Nether);
        const auto listed = rules::listed_in(PackTab::Nether, character, items);
        CHECK(listed.size() == reagents.size());
        for (std::size_t i = 0; i < listed.size(); ++i) {
            pressed_at(560.0F, 100.0F);
        }
        CHECK(carried_of(recipe.item).amount == 0);
        pressed_at(250.0F, 430.0F);
        CHECK(carried_of(recipe.item).amount == 1);
        // Without the reagents MIX makes nothing.
        pressed_at(250.0F, 430.0F);
        CHECK(carried_of(recipe.item).amount == 1);
        pressed_at(445.0F + 320.0F, 60.0F);
        CHECK(!ui.is_open());

        // The button INVENTORY of the screen of a trap opens the pack with the lockpicks alone.
        saved_character.carried.push_back({lockpick, 2});
        play->load(before_trapped_chest(game, saved));
        play->advance(frame, {});
        show();
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        show();
        pressed_at(225.0F + 287.0F, 347.0F + 165.0F);
        open_tab(PackTab::Equip);
        pressed_at(560.0F, 100.0F);
        CHECK(play->lock()->helper == lockpick);
        // Closed without a press on a lockpick, it puts that one back.
        pressed_at(225.0F + 287.0F, 347.0F + 165.0F);
        pressed_at(445.0F + 320.0F, 60.0F);
        REQUIRE(play->lock() != nullptr);
        CHECK(play->lock()->helper == 0);
        CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        CHECK(play->lock() == nullptr);
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: in a game of Steam the player moves, drops, learns, mends, uses, casts and reads what is in its "
          "bags by presses on their slots") {
    using Button = Pointer::Button;
    using data::ItemRecord;
    using data::PackSlot;
    using ui::SteamBags;
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root);
        const auto& play = screen.play;
        auto& ui = screen.ui;
        const auto& items = screen.game.tables.items;

        const auto armour = screen.first_item([](const ItemRecord& item) {
            return item.category == ItemRecord::Armour && item.durability > 60 && item.invoke == 0;
        });
        const auto potion = screen.first_item([](const ItemRecord& item) {
            return item.category == ItemRecord::Potion && item.use_effect == ItemRecord::RestoreHealth &&
                   item.has(ItemRecord::Stackable) && item.world_model != 0;
        });
        const auto kit = screen.first_item(
            [](const ItemRecord& item) { return item.category == ItemRecord::Tool && item.kind == 1; });
        const auto letter = screen.first_item([](const ItemRecord& item) {
            return item.category == ItemRecord::Letter && item.pickup_text != 0 && item.invoke == 0;
        });
        const auto scroll =
            screen.first_item([](const ItemRecord& item) { return item.category == ItemRecord::Scroll; });
        auto save = play->save();
        auto& character = *save.players.front().character;
        // Without Scribe, which can spare a scroll.
        for (std::uint8_t skill = 0; skill < 26; ++skill) {
            character.skills[skill] = 5;
        }
        const auto page = screen.first_item([&](const ItemRecord& item) {
            const auto number = static_cast<std::int32_t>(&item - items.items.data()) + 1;
            return item.category == ItemRecord::ArcaneSpell && play->spell_book().can_learn(character, number);
        });
        character.hit_points = 1;
        std::erase_if(character.carried, [](const auto& carried) { return !carried.worn; });
        constexpr std::uint16_t first_potion = PackSlot::Potions;
        character.carried.push_back({.item = armour, .condition = 10, .slot = PackSlot::Armour});
        character.carried.push_back({.item = potion, .amount = 3, .slot = first_potion});
        character.carried.push_back({.item = kit, .amount = 20, .slot = first_potion + 1});
        character.carried.push_back({.item = page, .slot = first_potion + 2});
        character.carried.push_back({.item = scroll, .amount = 2, .slot = first_potion + 3});
        character.carried.push_back({.item = letter, .slot = PackSlot::Keys});
        play->load(save);

        screen.shown();
        CHECK(screen.light_in(600.0F, 0.0F, 1280.0F, 900.0F) == 0);
        CHECK(screen.press_key(SDL_SCANCODE_I));
        CHECK(ui.is_open());
        CHECK(screen.shown() == 0);
        CHECK(screen.light_in(622.0F, 75.0F, 1270.0F, 922.0F) > 100000);

        // Within a bag, from one bag to another, and by a second press onto an item, which goes the other way.
        screen.drag(first_potion, screen.middle_of(first_potion + 5));
        CHECK(screen.in_slot(first_potion + 5).item == potion);
        CHECK(screen.in_slot(first_potion + 5).amount == 3);
        CHECK(screen.in_slot(first_potion).item == 0);
        screen.drag(PackSlot::Armour, screen.middle_of(PackSlot::Junk + 19));
        CHECK(screen.in_slot(PackSlot::Junk + 19).item == armour);
        screen.press(Button::Left, screen.middle_of(first_potion + 5));
        CHECK(screen.light_on_pointer() > 0);
        screen.press(Button::Left, screen.middle_of(PackSlot::Junk + 19));
        CHECK(screen.light_on_pointer() == 0);
        CHECK(screen.in_slot(PackSlot::Junk + 19).item == potion);
        CHECK(screen.in_slot(first_potion + 5).item == armour);
        screen.press(Button::Left, screen.middle_of(first_potion + 5));
        screen.press(Button::Left, screen.middle_of(PackSlot::Junk + 19));

        // The slot of what is on the pointer is darker. Losing the focus and closing the bags let go of it.
        const auto slot_light = [&](std::uint16_t slot) {
            const auto [x, y] = screen.middle_of(slot);
            return screen.light_in(x - 20.0F, y - 20.0F, x + 20.0F, y + 20.0F);
        };
        screen.move_to(screen.beside);
        const int before = slot_light(PackSlot::Junk + 19);
        screen.put(Button::Left, true, screen.middle_of(PackSlot::Junk + 19));
        screen.move_to(screen.beside);
        CHECK(slot_light(PackSlot::Junk + 19) != before);
        SDL_Event lost{};
        lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
        screen.send(lost);
        screen.put(Button::Left, false, screen.middle_of(first_potion));
        CHECK(screen.light_on_pointer() == 0);
        screen.press(Button::Left, screen.middle_of(PackSlot::Junk + 19));
        CHECK(screen.light_on_pointer() > 0);
        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE));
        CHECK(!ui.is_open());
        screen.shown();
        CHECK(screen.press_key(SDL_SCANCODE_I));
        screen.shown();
        CHECK(screen.light_on_pointer() == 0);
        screen.press(Button::Left, screen.middle_of(first_potion));
        CHECK(screen.in_slot(PackSlot::Junk + 19).item == armour);

        // The kit mends what is pressed until a right press.
        screen.press(Button::Right, screen.middle_of(first_potion + 1));
        CHECK(screen.light_on_pointer() > 0);
        screen.press(Button::Left, screen.middle_of(first_potion + 5));
        CHECK(screen.in_slot(first_potion + 5).item == potion);
        screen.press(Button::Left, screen.middle_of(PackSlot::Junk + 19));
        CHECK(screen.in_slot(PackSlot::Junk + 19).condition > 10);
        CHECK(screen.in_slot(first_potion + 1).item == kit);
        screen.press(Button::Right, screen.middle_of(PackSlot::Junk + 19));
        CHECK(screen.light_on_pointer() == 0);

        // A spell goes to the book, and a line says so.
        const auto text_line_light = [&] { return screen.light_in(440.0F, 240.0F, 600.0F, 264.0F); };
        CHECK(screen.shown() == 0);
        CHECK(text_line_light() == 0);
        screen.press(Button::Right, screen.middle_of(first_potion + 2));
        CHECK(screen.in_slot(first_potion + 2).item == 0);
        CHECK(std::ranges::any_of(play->character().carried,
                                  [&](const auto& carried) { return carried.item == page && carried.learned; }));
        CHECK(screen.shown() == 0);
        CHECK(text_line_light() > 0);

        // A letter opens its text and closes it again. Escape closes the text before the bags.
        const auto text_light = [&] { return screen.light_in(440.0F, 320.0F, 600.0F, 400.0F); };
        CHECK(text_light() == 0);
        screen.press(Button::Right, screen.middle_of(PackSlot::Keys));
        CHECK(screen.shown() == 0);
        CHECK(text_light() > 0);
        screen.press(Button::Right, screen.middle_of(PackSlot::Keys));
        CHECK(text_light() == 0);
        screen.press(Button::Right, screen.middle_of(PackSlot::Keys));
        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE));
        CHECK(text_light() == 0);
        CHECK(ui.is_open());

        screen.press(Button::Right, screen.middle_of(first_potion + 3));
        for (int i = 0; i < 180; ++i) {
            play->advance(frame, {});
        }
        CHECK(screen.in_slot(first_potion + 3).amount == 1);
        screen.press(Button::Right, screen.middle_of(first_potion + 5));
        CHECK(play->character().hit_points > 1);
        CHECK(screen.in_slot(first_potion + 5).amount == 2);

        // The whole stack is dropped, wherever the pointer is.
        screen.press(Button::Left, screen.middle_of(first_potion + 5));
        screen.press(Button::Right, screen.beside);
        CHECK(screen.in_slot(first_potion + 5).item == 0);
        CHECK(std::ranges::any_of(std::as_const(*play).simulation().items().all(), [&](const auto& each) {
            return each.carried && each.carried->item == potion && each.carried->amount == 2;
        }));

        // The cross of the bag that was opened last closes it. The description of an item is left of its slot, beside
        // the one bag that is left.
        for (std::size_t bag = screen.opened.size(); --bag > 1;) {
            const auto corner = SteamBags::slot_place(bag, 0);
            screen.press(Button::Left, {corner.x + 263.0F, corner.y - 17.0F});
        }
        CHECK(screen.shown() == 0);
        ui.advance(4.0F, *play);
        // Below the box for what an NPC says in passing.
        const auto light_beside_bags = [&] { return screen.light_in(700.0F, 260.0F, 940.0F, 900.0F); };
        screen.move_to(screen.beside);
        CHECK(light_beside_bags() == 0);
        screen.press(Button::Left, screen.middle_of(PackSlot::Armour));
        CHECK(light_beside_bags() == 0);
        play->move_item(PackSlot::Junk + 19, PackSlot::Armour);
        screen.move_to(screen.middle_of(PackSlot::Armour));
        CHECK(light_beside_bags() > 1000);

        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE));
        CHECK(!ui.is_open());
        CHECK(screen.shown() == 0);

        // The buttons of the action bar open and close the windows, and the one of the map does nothing yet. Steam's
        // equipment window is open for as long as there are `bonus_points`.
        character.quick_slots = {potion};
        play->load(save);
        const auto on_bar = [](float x) { return SteamScreen::At{x, 992.0F}; };
        CHECK(screen.press_key(SDL_SCANCODE_C));
        CHECK(screen.shown() == 0);
        CHECK(play->bonus_points());
        screen.press(Button::Left, on_bar(106.0F));
        CHECK(screen.shown() == 0);
        CHECK(!play->bonus_points());
        screen.press(Button::Left, on_bar(62.0F));
        CHECK(screen.shown() == 0);
        // The tabs of the spellbook.
        CHECK(screen.light_in(630.0F, 250.0F, 676.0F, 688.0F) > 1000);
        screen.press(Button::Left, on_bar(179.0F));
        screen.press(Button::Left, on_bar(23.0F));
        screen.shown();
        CHECK(screen.shown() == 0);
        CHECK(play->bonus_points());

        // A slot is used, and has another square for a moment.
        const auto potion_slot = on_bar(333.0F);
        const auto potion_light = [&] { return screen.light_in(307.0F, 966.0F, 359.0F, 1018.0F); };
        screen.press(Button::Left, potion_slot);
        screen.shown();
        CHECK(play->character().hit_points > 1);
        CHECK(screen.in_slot(first_potion).amount == 2);
        const int used_light = potion_light();
        ui.advance(0.2F, *play);
        CHECK(potion_light() != used_light);

        screen.put(Button::Left, true, on_bar(23.0F));
        CHECK(!ui.is_open());
        CHECK(screen.press_key(SDL_SCANCODE_I));

        // What is dragged onto a slot stays in the pack. What the slot had goes onto the pointer, which only another
        // slot of the bar takes it from.
        const auto& on_slots = play->character().quick_slots;
        screen.drag(first_potion, on_bar(613.0F));
        CHECK(on_slots[5] == potion);
        CHECK(screen.in_slot(first_potion).item == potion);
        CHECK(screen.light_on_pointer() == 0);
        screen.press(Button::Left, screen.middle_of(first_potion + 3));
        screen.press(Button::Left, on_bar(613.0F));
        CHECK(on_slots[5] == scroll);
        CHECK(screen.light_on_pointer() > 0);
        screen.press(Button::Left, screen.middle_of(first_potion + 3));
        CHECK(screen.light_on_pointer() > 0);
        CHECK(screen.in_slot(first_potion + 3).item == scroll);
        const SteamScreen::At second_row{389.0F, 928.0F};
        screen.press(Button::Left, second_row);
        CHECK(on_slots[13] == potion);
        CHECK(screen.light_on_pointer() == 0);
        screen.press(Button::Right, second_row);
        CHECK(on_slots[13] == 0);
        CHECK(screen.light_on_pointer() > 0);
        screen.press(Button::Right, second_row);
        CHECK(screen.light_on_pointer() == 0);
        CHECK(screen.in_slot(first_potion).amount == 2);

        for (float button = 1062.0F; button < 1260.0F; button += 39.0F) {
            CHECK(ui.is_open());
            screen.put(Button::Left, true, on_bar(button));
        }
        CHECK(!ui.is_open());
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: in a game of Steam the window of a body gives what the player presses, over the bags, and Escape "
          "closes it alone") {
    using Button = Pointer::Button;
    using data::ItemRecord;
    using data::PackSlot;
    using ui::SteamLootWindow;
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root);
        const auto& play = screen.play;
        auto& ui = screen.ui;
        const auto first_of = [&](ItemRecord::Category category) {
            return static_cast<std::uint16_t>(screen.first_item([&](const ItemRecord& item) {
                return item.category == category && item.world_model != 0 && item.pickup_text == 0;
            }));
        };
        const auto armour = first_of(ItemRecord::Armour);
        const auto gold = first_of(ItemRecord::Gold);
        const auto potion = first_of(ItemRecord::Potion);
        const auto scroll = first_of(ItemRecord::Scroll);

        auto save = play->save();
        auto& player = save.players.front();
        std::erase_if(player.character->carried, [](const auto& carried) { return !carried.worn; });
        player.character->carried.push_back({.item = armour, .slot = PackSlot::Armour});
        const float faces = player.heading * 6.2831853F / 1024.0F;
        auto& body = save.segments.front().levels.front().creatures.front();
        body.position = player.position + formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 800.0F;
        body.corpse_seconds = 60.0F;
        body.holds = {armour, gold, potion, potion, scroll};
        play->load(save);
        screen.shown();
        CHECK(!ui.is_open());
        const auto window_light = [&] { return screen.light_in(837.0F, 355.0F, 1084.0F, 670.0F); };
        CHECK(window_light() == 0);
        play->use_interaction_target();
        CHECK(screen.shown() == 0);
        CHECK(ui.is_open());
        CHECK(window_light() > 10000);
        const auto cursor = ui.cursor_place(*play, {1280, 1024});
        REQUIRE(cursor.has_value());
        CHECK(cursor->x == 790.0F);
        CHECK(cursor->y == 512.0F);

        // The tooltip of the body and of the player.
        const auto tooltip_light = [&] { return screen.light_in(1080.0F, 620.0F, 1250.0F, 890.0F); };
        const auto on_body = play->on_screen(play->searched()->creature.position, 1.25F);
        REQUIRE(on_body);
        screen.move_to({40.0F, 400.0F});
        const int without = tooltip_light();
        screen.move_to({on_body->x * 1280.0F, on_body->y * 1024.0F});
        CHECK(tooltip_light() > without + 1000);
        screen.move_to({200.0F, 60.0F});
        CHECK(tooltip_light() > without + 1000);

        // The description of an item is above it.
        const auto on_row = [](std::size_t row) {
            const auto place = SteamLootWindow::item_place(row);
            return SteamScreen::At{place.x + 26.0F, place.y + 26.0F};
        };
        const auto description_light = [&] { return screen.light_in(920.0F, 300.0F, 1080.0F, 350.0F); };
        screen.move_to(screen.beside);
        CHECK(description_light() == 0);
        screen.move_to(on_row(0));
        CHECK(description_light() > 0);

        const int had = play->character().gold;
        screen.press(Button::Left, on_row(1));
        CHECK(play->character().gold > had);
        screen.press(Button::Left, on_row(1));
        REQUIRE(play->searched() != nullptr);
        CHECK(play->searched()->holds == std::vector<std::uint16_t>{armour, 0, potion, potion, scroll});
        constexpr SteamScreen::At arrow_back{1021.0F, 650.0F};
        constexpr SteamScreen::At arrow_on{1049.0F, 650.0F};
        for (const auto& arrow : {arrow_on, arrow_on}) {
            screen.press(Button::Left, arrow);
            CHECK(screen.shown() == 0);
        }
        screen.press(Button::Left, on_row(0));
        CHECK(play->character().carries(scroll));
        CHECK(!play->character().carries(potion));
        for (const auto& arrow : {arrow_back, arrow_back}) {
            screen.press(Button::Left, arrow);
        }

        // The window lies over the slots of a bag, which do not answer there.
        CHECK(screen.press_key(SDL_SCANCODE_I));
        CHECK(screen.shown() == 0);
        const auto under_window = screen.middle_of(PackSlot::Armour);
        screen.press(Button::Left, under_window);
        CHECK(screen.light_on_pointer() == 0);
        CHECK(!ui.hides_cursor(*play));
        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE));
        CHECK(play->searched() == nullptr);
        CHECK(screen.shown() == 0);
        CHECK(ui.is_open());
        screen.press(Button::Left, under_window);
        CHECK(screen.light_on_pointer() > 0);
        CHECK(ui.hides_cursor(*play));

        play->use_interaction_target();
        CHECK(screen.shown() == 0);
        screen.press(Button::Left, {900.0F, 650.0F});
        CHECK(play->searched() == nullptr);
        CHECK(play->character().carries(potion));
        CHECK(std::ranges::count(play->character().carried, armour, &data::Character::Carried::item) == 2);
        CHECK(screen.press_key(SDL_SCANCODE_I));
        screen.shown();
        CHECK(!ui.is_open());
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: in a game of Steam the spellbook opens on a school that the player has a level in, describes "
          "what is under the pointer, casts a spell by a right press, and gives it to the action bar") {
    using Button = Pointer::Button;
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root);
        const auto& play = screen.play;
        const auto& book = play->spell_book();
        const auto& items = screen.game.tables.items.items;
        constexpr auto school = data::SpellSchool::Celestial;
        constexpr SteamScreen::At reagents_tab{645.0F, 656.0F};
        constexpr SteamScreen::At second_reagent{148.0F, 324.0F};

        auto save = play->save();
        auto& character = *save.players.front().character;
        character.mana = 100;
        character.skills = {{static_cast<std::uint8_t>(book.skill_for({.school = school})), 8}};
        character.quick_slots = {};
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (rules::school_of(items[i]) == school) {
                character.carried.push_back({.item = static_cast<std::int32_t>(i) + 1, .learned = true});
            }
        }
        play->load(save);
        const auto entries = play->spells();
        const auto entry = std::ranges::find_if(entries, [&](const auto& each) {
            return each.refusal == rules::Refusal::None && each.mana > 0 && each.spell->school == school &&
                   (each.spell->level == 3 || each.spell->level == 4);
        });
        REQUIRE(entry != entries.end());
        const auto& spell = *entry->spell;
        const SteamScreen::At at{96.0F + 288.0F * static_cast<float>(spell.level - 3),
                                 355.0F + 64.0F * static_cast<float>(spell.place)};
        const auto description_light = [&](SteamScreen::At under) {
            screen.move_to(under);
            return screen.light_in(900.0F, 600.0F, 1260.0F, 899.0F);
        };

        CHECK(screen.press_key(SDL_SCANCODE_B));
        CHECK(screen.shown() == 0);
        CHECK(screen.light_in(16.0F, 152.0F, 628.0F, 709.0F) > 100000);
        // The second page.
        screen.press(Button::Left, {561.0F, 660.0F});
        CHECK(description_light(screen.beside) == 0);
        CHECK(description_light(at) > 1000);
        constexpr SteamScreen::At first_quick_slot{333.0F, 992.0F};
        screen.put(Button::Left, true, at);
        CHECK(screen.light_on_pointer() > 0);
        screen.put(Button::Left, false, first_quick_slot);
        CHECK(play->character().quick_slots.front() == play->character().carried[entry->place].item);
        CHECK(screen.light_on_pointer() == 0);
        screen.press(Button::Left, at);
        screen.press(Button::Right, at);
        CHECK(screen.light_on_pointer() == 0);
        CHECK(play->character().mana == 100);
        screen.press(Button::Right, at);
        CHECK(play->character().mana < 100);
        CHECK(screen.ui.is_open());

        screen.press(Button::Left, reagents_tab);
        screen.move_to(screen.beside);
        const int plain = screen.light_in(171.0F, 200.0F, 400.0F, 294.0F);
        screen.move_to(second_reagent);
        CHECK(screen.light_in(171.0F, 200.0F, 400.0F, 294.0F) != plain);

        const auto third_number_light = [&] { return screen.light_in(208.0F, 326.0F, 222.0F, 342.0F); };
        const int unlit_bar = third_number_light();
        character.carried.push_back({.item = 32, .amount = 8, .slot = data::PackSlot::Reagents});
        play->load(save);
        CHECK(third_number_light() > unlit_bar);

        screen.put(Button::Left, true, {580.0F, 182.0F});
        CHECK(!screen.ui.is_open());
        CHECK(screen.light_in(16.0F, 152.0F, 628.0F, 709.0F) == 0);
    }
}

TEST_CASE("game data: in a game of Steam the player puts on and takes off what it wears between its bags and the "
          "equipment window") {
    using Button = Pointer::Button;
    using data::ItemRecord;
    using data::PackSlot;
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root);
        const auto& play = screen.play;
        constexpr std::uint16_t helmet_item = 5;
        const auto helmet = screen.first_item([](const ItemRecord& item) {
            return item.category == ItemRecord::Armour && item.kind == helmet_item &&
                   !item.has(ItemRecord::FemaleOnly) && item.has(ItemRecord::ShownOnCharacter);
        });
        const auto melee_weapon = [&](bool two_handed) {
            return screen.first_item([&](const ItemRecord& item) {
                return item.category == ItemRecord::Weapon && item.kind == 0 && item.skill > 0 &&
                       item.has(ItemRecord::TwoHanded) == two_handed;
            });
        };
        const auto sword = melee_weapon(false);
        const auto two_handed = melee_weapon(true);
        const auto shield =
            screen.first_item([](const ItemRecord& item) { return item.category == ItemRecord::Shield; });
        const auto potion =
            screen.first_item([](const ItemRecord& item) { return item.category == ItemRecord::Potion; });
        auto save = play->save();
        auto& character = *save.players.front().character;
        for (std::uint8_t skill = 0; skill < 26; ++skill) {
            character.skills[skill] = 5;
        }
        character.attribute_points = 0;
        character.carried = {{.item = sword, .worn = true, .slot = PackSlot::MainHand},
                             {.item = two_handed, .slot = PackSlot::Weapons},
                             {.item = shield, .slot = PackSlot::Armour},
                             {.item = helmet, .slot = PackSlot::Armour + 1},
                             {.item = potion, .slot = PackSlot::Potions}};
        play->load(save);

        const auto window_light = [&] { return screen.light_in(16.0F, 152.0F, 516.0F, 750.0F); };
        screen.shown();
        CHECK(window_light() == 0);
        CHECK(screen.press_key(SDL_SCANCODE_I));
        CHECK(screen.press_key(SDL_SCANCODE_C));
        CHECK(screen.shown() == 0);
        CHECK(window_light() > 100000);

        // The player stands between the slots, dressed as the scene shows it. Its image lies over every slot, and each
        // of them answers below.
        const auto player_light = [&] { return screen.light_in(170.0F, 360.0F, 370.0F, 660.0F); };
        const auto retake = [&] { screen.ui.prepare(*play, screen.target.extent()); };
        screen.move_to(screen.beside);
        const int without_player = player_light();
        retake();
        const int bareheaded = player_light();
        CHECK(bareheaded != without_player);

        // By a drag and by two presses, from a bag and to another slot of it.
        const auto wears = [&](std::uint16_t slot, std::int32_t item) {
            return screen.in_slot(slot).item == item && screen.in_slot(slot).worn;
        };
        const auto has = [&](std::uint16_t slot, std::int32_t item) {
            return screen.in_slot(slot).item == item && !screen.in_slot(slot).worn;
        };
        screen.move_to(screen.beside);
        const int without_helmet = window_light();
        const auto without = *play->shown_dress();
        screen.drag(PackSlot::Armour + 1, screen.middle_of(PackSlot::Helmet));
        CHECK(wears(PackSlot::Helmet, helmet));
        change_from(without, *play);
        retake();
        CHECK(player_light() != bareheaded);
        CHECK(screen.in_slot(PackSlot::Armour + 1).item == 0);
        screen.move_to(screen.beside);
        const int with_helmet = window_light();
        CHECK(with_helmet != without_helmet);
        const auto with = *play->shown_dress();
        screen.press(Button::Left, screen.middle_of(PackSlot::Helmet));
        CHECK(screen.light_on_pointer() > 0);
        // It is grey in its slot.
        CHECK(window_light() != with_helmet);
        screen.press(Button::Left, screen.middle_of(PackSlot::Armour + 7));
        CHECK(has(PackSlot::Armour + 7, helmet));
        screen.move_to(screen.beside);
        change_from(with, *play);
        retake();
        CHECK(player_light() == bareheaded);
        screen.drag(PackSlot::Armour + 7, screen.middle_of(PackSlot::Helmet));

        // What cannot be worn there stays where it was, and what is worn is not dropped.
        screen.drag(PackSlot::Potions, screen.middle_of(PackSlot::Helmet));
        CHECK(has(PackSlot::Potions, potion));
        screen.drag(PackSlot::Helmet, screen.middle_of(PackSlot::Gloves));
        CHECK(wears(PackSlot::Helmet, helmet));
        screen.press(Button::Right, screen.middle_of(PackSlot::Helmet));
        screen.press(Button::Left, screen.middle_of(PackSlot::Helmet));
        screen.press(Button::Right, screen.beside);
        CHECK(screen.light_on_pointer() == 0);
        CHECK(wears(PackSlot::Helmet, helmet));

        // A weapon for two hands and a shield take each other off.
        screen.drag(PackSlot::Armour, screen.middle_of(PackSlot::SecondHand));
        CHECK(wears(PackSlot::SecondHand, shield));
        CHECK(wears(PackSlot::MainHand, sword));
        screen.drag(PackSlot::Weapons, screen.middle_of(PackSlot::MainHand));
        CHECK(wears(PackSlot::MainHand, two_handed));
        CHECK(has(PackSlot::Weapons, sword));
        CHECK(has(PackSlot::Armour, shield));
        CHECK(screen.in_slot(PackSlot::SecondHand).item == 0);
        screen.drag(PackSlot::Armour, screen.middle_of(PackSlot::SecondHand));
        CHECK(wears(PackSlot::SecondHand, shield));
        CHECK(has(PackSlot::Weapons + 1, two_handed));
        CHECK(screen.in_slot(PackSlot::MainHand).item == 0);

        // The bags close and leave the window, where an item, an attribute and a number have a description.
        CHECK(screen.press_key(SDL_SCANCODE_I));
        screen.shown();
        const auto light_above_belt = [&] { return screen.light_in(110.0F, 480.0F, 430.0F, 560.0F); };
        const auto light_at_right = [&] { return screen.light_in(700.0F, 700.0F, 1260.0F, 924.0F); };
        screen.move_to(screen.beside);
        const int undescribed = light_above_belt();
        CHECK(light_at_right() == 0);
        CHECK(play->move_item(PackSlot::Helmet, PackSlot::Armour));
        screen.move_to(screen.middle_of(PackSlot::Belt));
        CHECK(light_above_belt() == undescribed);
        screen.move_to(screen.middle_of(PackSlot::SecondHand));
        CHECK(screen.light_in(520.0F, 300.0F, 1280.0F, 700.0F) > 1000);
        CHECK(light_at_right() == 0);
        screen.move_to({100.0F, 232.0F});
        CHECK(light_at_right() > 1000);
        screen.move_to({300.0F, 232.0F});
        CHECK(light_at_right() > 1000);
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: in a game of Steam the points that the player puts into its attributes can be taken back until "
          "the equipment window closes, and are neither lost nor spent twice") {
    using Button = Pointer::Button;
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root);
        const auto& play = screen.play;
        const auto& character = play->character();
        auto save = play->save();
        auto& saved = *save.players.front().character;
        saved.attribute_points = 2;
        const auto attributes = saved.attributes;
        auto raised = attributes;
        ++raised[data::Agility];
        ++raised[data::Strength];

        const auto arrow = [](float x, data::Attribute attribute) {
            return SteamScreen::At{x, 232.0F + 18.0F * static_cast<float>(attribute)};
        };
        const auto put_in = [&](data::Attribute attribute) { screen.press(Button::Left, arrow(330.0F, attribute)); };
        const auto take_back = [&](data::Attribute attribute) {
            screen.press(Button::Left, arrow(270.0F, attribute));
        };
        const auto open_with = [&](const data::Save& loaded) {
            play->load(loaded);
            CHECK(screen.press_key(SDL_SCANCODE_C));
            screen.shown();
            REQUIRE(play->bonus_points());
        };
        const auto choose = [&] {
            put_in(data::Agility);
            put_in(data::Agility);
            // There is no third one.
            put_in(data::Honor);
            take_back(data::Agility);
            take_back(data::Honor);
            put_in(data::Strength);
            CHECK(play->bonus_points()->left(character) == 0);
            CHECK(character.attributes == attributes);
        };

        const data::UiChoice plain{.skin = {}, .parts = {{data::UiRole::Character, data::UiSkin::Plain}}};
        const std::array<std::function<void()>, 6> closings{
            [&] { screen.put(Button::Left, true, {470.0F, 182.0F}); },
            [&] { CHECK(screen.press_key(SDL_SCANCODE_C)); },
            [&] { CHECK(screen.press_key(SDL_SCANCODE_ESCAPE)); },
            [&] { CHECK(screen.press_key(SDL_SCANCODE_V)); },
            [&] { CHECK(screen.press_key(SDL_SCANCODE_L)); },
            [&] { screen.ui.set_skins(screen.game, plain); }};
        for (std::size_t i = 0; i < closings.size(); ++i) {
            CAPTURE(i);
            open_with(save);
            choose();
            closings[i]();
            screen.shown();
            CHECK(!play->bonus_points());
            CHECK(character.attributes == raised);
            CHECK(character.attribute_points == 0);
            screen.press_key(SDL_SCANCODE_ESCAPE);
            CHECK(!screen.ui.is_open());
            screen.shown();
            CHECK(character.attributes == raised);
        }
        screen.ui.set_skins(screen.game, {});

        // The dead raise them too.
        auto dead_save = save;
        dead_save.players.front().character->hit_points = 0;
        open_with(dead_save);
        choose();
        screen.press_key(SDL_SCANCODE_ESCAPE);
        screen.shown();
        CHECK(character.attributes == raised);
        CHECK(character.attribute_points == 0);

        // A game that is saved with the window open has the points unspent, and what was put in goes to no other
        // player.
        open_with(save);
        choose();
        const auto within = play->save();
        CHECK(within.players.front().character->attributes == attributes);
        CHECK(within.players.front().character->attribute_points == 2);
        play->load(within);
        screen.shown();
        REQUIRE(play->bonus_points());
        CHECK(play->bonus_points()->left(character) == 2);
        screen.press_key(SDL_SCANCODE_ESCAPE);
        screen.shown();
        CHECK(character.attributes == attributes);
        CHECK(character.attribute_points == 2);
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: in a game of Steam a press on a skill in the window of the classes spends a point on it, and the "
          "cross closes the window") {
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const std::unique_ptr<SDL_Window, void (*)(SDL_Window*)> window(
            SDL_CreateWindow("", 640, 512, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
        REQUIRE(window != nullptr);
        const LoadedGame game(root);
        // Half of Steam's layout across and down.
        render::OffscreenTarget target(*graphics, {640, 512});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        Ui ui(game, *graphics, target.render_pass());

        const auto& rules = game.tables.character_rules;
        // The first skill of a group that the window lists, which is at the left end of its row.
        const auto first_of = [&](data::SkillGroup group) {
            const auto skill = std::ranges::find_if(rules.skill_order, [&](std::uint8_t number) {
                return rules.skills[number].group == group && play->growth().may_have(play->character(), number);
            });
            REQUIRE(skill != rules.skill_order.end());
            return *skill;
        };
        auto save = play->save();
        auto& saved = *save.players.front().character;
        saved.classes = {1, 0, 0, 0, 0};
        saved.level = 2;
        saved.experience = play->growth().experience_of_level(2).asked;
        saved.bank = 0;
        saved.points = 4;
        saved.attributes[data::Intellect] = 0;
        saved.skills.clear();
        saved.skill_experience.clear();
        play->load(save);
        const auto& character = play->character();
        const auto weapon = first_of(data::SkillGroup::Weapons);
        const auto general = first_of(data::SkillGroup::General);
        saved.skills[weapon] = 1;
        play->load(save);

        // What the UI draws alone, without any plain window.
        const auto drawn = [&] {
            overlay.begin_frame();
            ui.show(*play);
            ImGui::Render();
            CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
            return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                                 {0.0F, 0.0F, 0.0F, 1.0F});
        };
        // Of a rectangle of the layout.
        const auto light_in = [&](const formats::Image& image, float left, float top, float width, float height) {
            const auto pixel_of = [](float place) { return static_cast<std::size_t>(place / 2.0F); };
            int light = 0;
            for (auto y = pixel_of(top); y < pixel_of(top + height); ++y) {
                for (auto x = pixel_of(left); x < pixel_of(left + width); ++x) {
                    light += std::to_integer<int>(image.rgba[(y * image.width + x) * 4]);
                }
            }
            return light;
        };
        const auto window_light = [&] { return light_in(drawn(), 16.0F, 152.0F, 562.0F, 635.0F); };
        // Of the text under the pointer.
        const auto light_at_right = [&] { return light_in(drawn(), 900.0F, 700.0F, 360.0F, 199.0F); };
        const auto notice_light = [&] { return light_in(drawn(), 500.0F, 866.0F, 280.0F, 30.0F); };
        const auto send = [&](SDL_EventType type, float x, float y) {
            SDL_Event event{};
            event.type = type;
            if (type == SDL_EVENT_MOUSE_MOTION) {
                event.motion.windowID = SDL_GetWindowID(window.get());
                event.motion.x = x / 2.0F;
                event.motion.y = y / 2.0F;
            } else {
                event.button.windowID = SDL_GetWindowID(window.get());
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                event.button.x = x / 2.0F;
                event.button.y = y / 2.0F;
            }
            ui.handle(event, *play);
        };
        const auto press = [&](float x, float y) {
            send(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
            send(SDL_EVENT_MOUSE_BUTTON_UP, x, y);
        };

        CHECK(window_light() == 0);
        CHECK(press_in(ui, SDL_SCANCODE_V, *play));
        CHECK(ui.is_open());
        CHECK(window_light() > 100000);
        CHECK(light_at_right() == 0);

        // The first weapon is a level below the player: a point is the 100 that its next level takes. Past the level of
        // the player a press takes nothing and says so.
        press(175.0F, 440.0F);
        CHECK(character.skills.at(weapon) == 2);
        CHECK(character.points == 3);
        CHECK(light_at_right() > 1000);
        CHECK(notice_light() == 0);
        press(175.0F, 440.0F);
        CHECK(character.skills.at(weapon) == 2);
        CHECK(character.points == 3);
        CHECK(notice_light() > 1000);
        ui.advance(2.5F, *play);
        CHECK(notice_light() == 0);

        // A general skill, which no class has to give, has no level yet.
        press(175.0F, 640.0F);
        CHECK(character.skills.at(general) == 1);
        CHECK(character.points == 2);

        // The class has a text and takes no press.
        send(SDL_EVENT_MOUSE_MOTION, 100.0F, 285.0F);
        CHECK(light_at_right() > 1000);
        press(100.0F, 285.0F);
        CHECK(character.points == 2);
        CHECK(character.classes[0] == 1);

        // Without a point nothing rises.
        saved.points = 0;
        play->load(save);
        drawn();
        press(175.0F, 440.0F);
        CHECK(character.skills.at(weapon) == 1);
        CHECK(!character.skills.contains(general));

        // The bags stay while the window closes by its cross.
        CHECK(press_in(ui, SDL_SCANCODE_I, *play));
        press(530.0F, 192.0F);
        CHECK(window_light() == 0);
        CHECK(ui.is_open());
        CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        CHECK(!ui.is_open());

        // The plain window is there for who asks for it, and V is not.
        data::UiChoice plain;
        plain.parts[data::UiRole::Character] = data::UiSkin::Plain;
        ui.set_skins(game, plain);
        CHECK(!press_in(ui, SDL_SCANCODE_V, *play));
        CHECK(!ui.is_open());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a chest of a level that the player has opened stays open when it is "
                  "used again") {
    // A trapped chest of the sewer, by its number among the objects of the level.
    constexpr std::uint32_t chest = 103;
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        auto in_sewer = play->save();
        in_sewer.segment = 44;
        in_sewer.level = 1;
        in_sewer.players.front().character->hit_points = 30000;
        play->load(in_sewer);
        REQUIRE(play->level() != nullptr);
        const auto& simulation = std::as_const(*play).simulation();
        const auto chest_prop = [&]() -> const simulation::ActiveProp& {
            const auto props = simulation.props();
            const auto found = std::ranges::find(props, chest, [](const auto& prop) { return prop.prop().object; });
            REQUIRE(found != props.end());
            return *found;
        };
        const auto wait = [&](int frames) {
            for (int i = 0; i < frames; ++i) {
                play->advance(frame, {});
            }
        };
        // Before it, where it faces.
        auto& stands = in_sewer.players.front();
        stands.heading = std::fmod(chest_prop().prop().angles.y + 512.0F, 1024.0F);
        const float faces = stands.heading * 6.2831853F / 1024.0F;
        const formats::Vec3 ahead{std::sin(faces), 0.0F, std::cos(faces)};
        stands.position = chest_prop().prop().position - ahead * 1500.0F;
        play->load(in_sewer);
        wait(1);
        CHECK(!chest_prop().on());

        // The player disarms its trap by picking each symbol to find as the pointer comes to it.
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        play->start_lock();
        for (int frames = 0; play->lock() != nullptr && frames < 3000; ++frames) {
            const auto& attempt = play->lock()->attempt;
            const auto under = attempt.ring()[std::min(static_cast<std::size_t>(attempt.position()), std::size_t{6})];
            const auto wanted_symbols = attempt.wanted_symbols();
            const auto wanted = std::ranges::find(wanted_symbols, under, &rules::LockAttempt::WantedSymbol::symbol);
            if (attempt.running() && wanted != wanted_symbols.end() && !wanted->found) {
                play->pick_symbol(static_cast<std::size_t>(wanted - wanted_symbols.begin()));
            } else {
                wait(1);
            }
        }
        CHECK(play->lock() == nullptr);
        wait(120);
        REQUIRE(chest_prop().on());
        // When the animation that the chest plays began, below 0 for none.
        const auto opening_started = [&] {
            const auto* playing = chest_prop().playing();
            const auto* base = playing != nullptr ? playing->find(model::Playback::Role::Base) : nullptr;
            return base != nullptr ? base->started : -1.0;
        };
        const double opened_at = opening_started();
        CHECK(opened_at >= 0.0);

        const auto dropped = [&] {
            return std::ranges::count_if(simulation.items().all(),
                                         [](const auto& item) { return item.ground_item.object == 0; });
        };
        CHECK(dropped() > 0);
        // The key first picks up what fell nearer to the player than the chest.
        for (int picks = 0; picks < 20 && play->interaction_target().item; ++picks) {
            play->use_interaction_target();
            wait(1);
        }
        // Nothing comes of the uses that follow: the chest neither shuts nor opens again, and drops nothing more.
        const auto lying = dropped();
        for (int use = 0; use < 3; ++use) {
            REQUIRE(play->interaction_target().prop == chest);
            play->use_interaction_target();
            wait(30);
            CHECK(play->lock() == nullptr);
            CHECK(chest_prop().on());
            CHECK(opening_started() == opened_at);
            CHECK(dropped() == lying);
        }
    }
}

RELEASE_TEST_CASE("game data: in the play scene the ballista of the sewer throws its spear at a player before it") {
    constexpr std::size_t ballista = 61;
    constexpr std::uint16_t spear = 356;
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        auto in_sewer = play->save();
        in_sewer.segment = 44;
        in_sewer.level = 1;
        in_sewer.players.front().character->hit_points = 30000;
        play->load(in_sewer);
        REQUIRE(play->level() != nullptr);
        const auto thrower = [&]() -> const simulation::Actor& {
            const auto actors = std::as_const(*play).simulation().actors();
            const auto which = std::ranges::find(actors, ballista,
                                                 [](const auto& actor) { return actor.creature.body_type; });
            REQUIRE(which != actors.end());
            return *which;
        };
        // Before it, where it faces.
        const float faces = thrower().creature.heading * 6.2831853F / 1024.0F;
        in_sewer.players.front().position =
            thrower().creature.position +
            formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * (thrower().life.record_radius() + 800.0F);
        play->load(in_sewer);
        const auto& actor = thrower();
        const auto holds_spear = [&] {
            const auto& held = actor.creature.gear;
            return std::ranges::find(held, spear, &level::Attachment::item) != held.end();
        };
        const auto& simulation = std::as_const(*play).simulation();

        // It waits unloaded until a hit wakes it.
        for (int i = 0; i < 120; ++i) {
            play->advance(frame, {});
        }
        CHECK(actor.life.behaviour().mode == simulation::Behaviour::dormant);
        CHECK(!holds_spear());
        CHECK(simulation.missiles().empty());
        for (int i = 0; i < 600 && actor.life.behaviour().mode == simulation::Behaviour::dormant; ++i) {
            strike_at_nearest(*play, ballista);
        }
        REQUIRE(actor.life.behaviour().mode != simulation::Behaviour::dormant);

        bool loaded = false;
        int flown = 0;
        bool was_flying = false;
        const int full_health = play->character().hit_points;
        for (int i = 0; i < 60 * 60 && play->character().hit_points == full_health; ++i) {
            play->advance(frame, {});
            loaded = loaded || holds_spear();
            const auto missiles = simulation.missiles();
            CHECK(missiles.size() <= 1);
            for (const auto& missile : missiles) {
                CHECK(missile.ground_item.item == spear);
            }
            flown += !missiles.empty() && !was_flying ? 1 : 0;
            was_flying = !missiles.empty();
        }
        CHECK(loaded);
        CHECK(flown > 0);
        CHECK(play->character().hit_points < full_health);
        CHECK(play->character().hit_points > 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene the head of The Watcher talks when a player comes near, by the script "
                  "of an NPC that is not drawn") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        auto save = play->save();
        // Before the Tomb of Souls, whose head is placement 267 of the terrain.
        save.players.front().position = {1332224.0F, 0.0F, 1744758.0F};
        play->load(save);
        const auto head = [&]() -> const simulation::ActiveProp* {
            const auto props = std::as_const(*play).simulation().props();
            const auto found = std::ranges::find(props, 267U, [](const auto& prop) { return prop.prop().object; });
            return found != props.end() ? &*found : nullptr;
        };
        REQUIRE(head() != nullptr);
        CHECK(!head()->on());
        for (float waited = 0.0F; !head()->on(); waited += frame) {
            REQUIRE(waited < 20.0F);
            play->advance(frame, {});
        }
        CHECK(head()->playing() != nullptr);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a goblin mage throws its missiles at a player who comes near") {
    constexpr std::size_t goblin_mage = 452;
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto& simulation = std::as_const(*play).simulation();
        const auto mage = [&]() -> const simulation::Actor& {
            const auto actors = simulation.actors();
            const auto which = std::ranges::find(actors, goblin_mage,
                                                 [](const auto& actor) { return actor.creature.kind; });
            REQUIRE(which != actors.end());
            return *which;
        };
        auto point_in_front = play->save();
        point_in_front.players.front().position = {1323230.0F, 0.0F, 1480000.0F};
        point_in_front.players.front().character->hit_points = 30000;
        play->load(point_in_front);
        play->advance(frame, {});
        const float faces = mage().creature.heading * 6.2831853F / 1024.0F;
        point_in_front.players.front().position =
            mage().creature.position + formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 6000.0F;
        play->load(point_in_front);

        const auto pool = mage().pool;
        std::set<int> thrown;
        for (int i = 0; i < 60 * 60 && play->character().hit_points == 30000; ++i) {
            play->advance(frame, {});
            for (const auto& effect : simulation.effect_launches()) {
                if (effect.flight && effect.source == mage().creature.number) {
                    thrown.insert(effect.kind);
                }
            }
            if (!simulation.spell_flights().empty()) {
                static_cast<void>(target.render(
                    [&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                    play->clear_colour()));
            }
        }
        CHECK(play->character().hit_points < 30000);
        CHECK(!thrown.empty());
        CHECK(mage().pool != pool);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the key of a quick slot uses or casts what the slot holds, when the game would") {
    using data::ItemRecord;
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root);
        const auto& play = screen.play;
        auto& ui = screen.ui;
        const bool is_steam_version = screen.game.install.is_steam_version();
        const Controls controls{data::Settings()};
        const auto potion = screen.first_item([](const ItemRecord& item) {
            return item.category == ItemRecord::Potion && item.use_effect == ItemRecord::RestoreHealth &&
                   item.has(ItemRecord::Stackable);
        });
        const auto amount = [&] {
            const auto& carried = play->character().carried;
            const auto found = std::ranges::find(carried, potion, &data::Character::Carried::item);
            return found != carried.end() ? found->amount : 0;
        };
        const auto press = [&](SDL_Scancode scancode) {
            const auto slot = controls.quick_slot_of(key(scancode, true));
            REQUIRE(slot);
            ui.press_quick_slot(*slot, *play);
            screen.shown();
        };
        const auto wait = [&] {
            for (int i = 0; i < 180; ++i) {
                play->advance(frame, {});
            }
            screen.shown();
        };

        auto ready = play->save();
        ready.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        auto& character = *ready.players.front().character;
        character.hit_points = 1;
        character.level = 30;
        character.mana = 1000;
        for (std::uint8_t skill = 1; skill < 50; ++skill) {
            character.skills[skill] = 15;
        }
        character.carried = {{.item = potion, .amount = 3}};
        character.quick_slots = {potion};
        // Whether the key has the player drink, who stands anew as in `save`.
        const auto drinks_in = [&](const data::Save& save, const auto& before_press) {
            play->load(save);
            before_press();
            const auto had = amount();
            press(SDL_SCANCODE_1);
            return amount() == had - 1;
        };
        const auto drinks = [&](const auto& before_press) { return drinks_in(ready, before_press); };

        CHECK(drinks([] {}));
        CHECK(play->character().hit_points > 1);
        CHECK(ui.sounds().take().empty());
        screen.shown();
        CHECK((screen.light_over_heads() > 0) == is_steam_version);
        // While the player drinks, a press waits in the Collector's Edition and is lost in Steam.
        press(SDL_SCANCODE_1);
        CHECK(amount() == 2);
        wait();
        CHECK(amount() == (is_steam_version ? 2 : 1));
        // An empty slot, and one that the version does not have.
        press(SDL_SCANCODE_2);
        press(SDL_SCANCODE_F12);
        CHECK(ui.sounds().take().empty());

        CHECK(drinks([&] { screen.press_key(SDL_SCANCODE_L); }) == is_steam_version);
        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE));
        CHECK(!drinks([&] { ui.create_character(); }));
        ui.close_window();
        const bool drinks_in_conversation = drinks([&] {
            stand_before(*play, 37);
            screen.shown();
            play->use_interaction_target();
            screen.shown();
            REQUIRE(play->talk() != nullptr);
        });
        CHECK(drinks_in_conversation == is_steam_version);
        play->end_talk();
        screen.shown();
        const bool drinks_at_lock = drinks_in(before_trapped_chest(screen.game, ready), [&] {
            play->use_interaction_target();
            screen.shown();
            REQUIRE(play->lock() != nullptr);
        });
        CHECK(!drinks_at_lock);
        play->leave_lock();
        screen.shown();
        auto dead = ready;
        dead.players.front().character->hit_points = 0;
        CHECK(!drinks_in(dead, [] {}));
        ui.sounds().take();

        // Steam lowers the guard for it, and refuses a player that rolls.
        const auto after = [&](const simulation::Steering& steering) {
            play->load(ready);
            Controls::Input input;
            input.steering = steering;
            play->advance(frame, input);
            play->advance(frame, input);
            play->press_quick_slot(0);
            play->use_pressed_quick_slot();
            return amount() == 2;
        };
        CHECK(after({.blocks = true}) == is_steam_version);
        CHECK(play->player().guards() != is_steam_version);
        const bool used = after({.forward = true, .rolls = simulation::Roll::Forward});
        REQUIRE(play->player().movement.is_immovable());
        CHECK(used != is_steam_version);

        // The last one leaves its slot empty in the Collector's Edition alone, used or dropped.
        auto with_last = ready;
        with_last.players.front().character->carried.front().amount = 1;
        for (const bool drops : {false, true}) {
            CAPTURE(drops);
            play->load(with_last);
            if (drops) {
                REQUIRE(play->drop(0, 1));
            } else {
                press(SDL_SCANCODE_1);
            }
            screen.shown();
            CHECK(amount() == 0);
            CHECK(play->character().quick_slots.front() == (is_steam_version ? potion : 0));
        }

        // A spell is cast, and is heard to fail without a charge or mana.
        const auto page = screen.first_item([&](const ItemRecord& item) {
            return item.category == ItemRecord::ArcaneSpell && item.use_effect == ItemRecord::AttackSpell &&
                   item.use_parameter == 1;
        });
        character.carried = {{.item = page, .amount = 1, .learned = is_steam_version}};
        character.quick_slots = {page};
        play->load(ready);
        const auto& spent = play->character();
        // In the Collector's Edition the key only makes the spell ready, which shows the panel of the quick keys, and a
        // strike casts it.
        const auto panel_light = [&] { return screen.light_in(900.0F, 870.0F, 1250.0F, 1000.0F); };
        const auto strike = [&] {
            Controls::Input input;
            input.steering.strikes = true;
            play->advance(frame, input);
            screen.shown();
        };
        const auto light_in_play = panel_light();
        press(SDL_SCANCODE_1);
        CHECK(play->has_ready_spell() != is_steam_version);
        if (!is_steam_version) {
            CHECK(play->player().can_use_items());
            CHECK(spent.carried.front().spent == 0);
            CHECK(panel_light() > light_in_play);
            const auto with_ready_spell = play->save();
            play->load(ready);
            CHECK(!play->has_ready_spell());
            play->load(with_ready_spell);
            CHECK(play->has_ready_spell());
            strike();
        }
        CHECK(!play->player().can_use_items());
        CHECK((is_steam_version ? spent.mana < 1000 : spent.carried.front().spent == 1));
        CHECK(ui.sounds().take().empty());
        character.carried.front().spent = 1;
        character.mana = 0;
        play->load(ready);
        press(SDL_SCANCODE_1);
        if (!is_steam_version) {
            CHECK(ui.sounds().take().empty());
            strike();
        }
        CHECK(play->player().can_use_items());
        CHECK(ui.sounds().take() == std::vector<std::int32_t>{22});
        if (!is_steam_version) {
            CHECK(play->has_ready_spell());
            play->swap_weapons();
            screen.shown();
            CHECK(!play->has_ready_spell());
            CHECK(panel_light() == light_in_play);
        }
        // F takes up the spell of the first key that has one that attacks, and puts it away.
        play->load(ready);
        for (const bool is_ready : {true, false, true}) {
            play->toggle_ready_spell();
            screen.shown();
            CHECK(play->has_ready_spell() == (is_ready && !is_steam_version));
        }

        // Charge only says that it needs a target.
        if (is_steam_version) {
            const auto charge = screen.first_item([](const ItemRecord& item) {
                return item.category == ItemRecord::ClassAbility && item.use_parameter == 142;
            });
            character.carried = {{.item = charge, .learned = true}};
            character.quick_slots = {charge};
            play->load(ready);
            screen.shown();
            CHECK(screen.light_over_heads() == 0);
            press(SDL_SCANCODE_1);
            CHECK(play->character().carried.front().cooldown == 0.0F);
            CHECK(ui.sounds().take().empty());
            CHECK(screen.light_over_heads() > 0);
        }
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a player casts every spell that an item holds") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {320, 180});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const auto& simulation = std::as_const(*play).simulation();
        CHECK(play->cast_again() == rules::Refusal::None);
        // Before the goblins of the opening, who are not awake yet.
        auto ready = play->save();
        ready.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        auto& character = *ready.players.front().character;
        character.hit_points = 30000;
        character.level = 30;
        character.mana = 1000;
        for (std::uint8_t skill = 1; skill < 50; ++skill) {
            character.skills[skill] = 15;
        }
        const auto kit = character.carried;
        std::set<std::uint16_t> cast;
        std::set<std::int32_t> loops;
        const auto& items = game.tables.items;
        for (std::size_t number = 1; number <= items.count(); ++number) {
            using data::ItemRecord;
            const auto& item = items.item(number);
            const bool holds_spell =
                item.use_effect == ItemRecord::AttackSpell || item.use_effect == ItemRecord::OtherSpell ||
                item.use_effect == ItemRecord::EnchantHeldWeapon;
            if (!holds_spell || cast.contains(item.use_parameter)) {
                continue;
            }
            character.carried = kit;
            character.carried.push_back(
                {.item = static_cast<std::int32_t>(number), .amount = 5, .learned = ready.steam_version});
            play->load(ready);
            const auto place = play->character().carried.size() - 1;
            const auto entries = play->spells();
            const auto entry = std::ranges::find(entries, place, &rules::SpellBook::Entry::place);
            if (entry == entries.end()) {
                continue;
            }
            if (entry->refusal != rules::Refusal::None) {
                continue;
            }
            cast.insert(item.use_parameter);
            CHECK(play->cast(place) == rules::Refusal::None);
            for (int i = 0; i < 90; ++i) {
                play->advance(1.0F / 30.0F, {});
                for (const auto& loop : nearby_loops(*play)) {
                    loops.insert(loop.number);
                }
                if (i % 15 == 0) {
                    static_cast<void>(target.render(
                        [&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                        play->clear_colour()));
                }
            }
            CHECK(!simulation.player()->dead());
        }
        CHECK(cast.size() > 60);
        CHECK(loops.contains(18));
        // That of Locust Swarm. Here a player of the Steam version has no reagent for it.
        CHECK(loops.contains(31) != game.install.is_steam_version());

        auto dead = play->save();
        dead.players.front().character->hit_points = 0;
        play->load(dead);
        CHECK(play->cast_again() == rules::Refusal::None);
        REQUIRE(!play->spells().empty());
        CHECK(play->cast(play->spells().front().place) == rules::Refusal::Dead);
        CHECK(play->cast_again() == rules::Refusal::Dead);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene the cast bar of Steam fills while the player casts, and a game of the "
                  "Collector's Edition shows nothing of a cast") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        const bool is_steam_version = game.install.is_steam_version();
        render::OffscreenTarget target(*graphics, {640, 512});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        Ui ui(game, *graphics, target.render_pass());
        // On the left and on the right half of the bar.
        const auto halves_light = [&] {
            const auto shown = target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                {0.0F, 0.0F, 0.0F, 1.0F});
            return std::pair(light_of(shown, 262, 433, 58, 16), light_of(shown, 320, 433, 58, 16));
        };
        const std::pair nothing(0, 0);

        constexpr std::uint16_t magic_missile = 2;
        const auto& items = game.tables.items;
        std::size_t page = 1;
        while (items.item(page).category != data::ItemRecord::ArcaneSpell ||
               items.item(page).use_parameter != magic_missile) {
            ++page;
        }
        auto ready = play->save();
        auto& character = *ready.players.front().character;
        character.level = 30;
        character.mana = 1000;
        for (std::uint8_t skill = 1; skill < 50; ++skill) {
            character.skills[skill] = 15;
        }
        character.carried.push_back(
            {.item = static_cast<std::int32_t>(page), .amount = 5, .learned = is_steam_version});
        play->load(ready);
        CHECK(halves_light() == nothing);

        CHECK(play->cast(play->character().carried.size() - 1) == rules::Refusal::None);
        play->advance(frame, {});
        const auto at_first = halves_light();
        if (is_steam_version) {
            const auto cast = [&] { return play->player().casting().progress(); };
            REQUIRE(cast());
            CHECK(cast()->spell == magic_missile);
            while (cast() && cast()->done < 0.8F) {
                play->advance(frame, {});
            }
            REQUIRE(cast());
            const auto near_end = halves_light();
            CHECK(at_first.second > 0);
            CHECK(near_end.first > at_first.first);
            CHECK(near_end.second > at_first.second);
        } else {
            CHECK(play->player().casting().under_way());
            CHECK(at_first == nothing);
        }
        for (int i = 0; i < 300; ++i) {
            play->advance(frame, {});
        }
        CHECK(halves_light() == nothing);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a game of Steam shows its notices one at a time in two places, one of "
                  "the Collector's Edition has a bar, and both have plain lines for who asks") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const auto window = hidden_window(640, 512);
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {640, 512});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        Ui ui(game, *graphics, target.render_pass());

        struct Shown {
            bool low = false;
            bool high = false;
            bool bar = false;
            bool plain = false;
            bool operator==(const Shown&) const = default;
        };
        const auto drawn = [&] {
            return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                                 {0.0F, 0.0F, 0.0F, 1.0F});
        };
        // In a game of Steam the action bar is there.
        const int light_without_bar = light_of(drawn(), 262, 488, 116, 16);
        const auto shown = [&] {
            overlay.begin_frame();
            ui.show(*play);
            ImGui::Render();
            const auto sprites = drawn();
            return Shown{.low = light_of(sprites, 220, 432, 200, 16) > 0,
                         .high = light_of(sprites, 220, 118, 200, 16) > 0,
                         .bar = light_of(sprites, 262, 488, 116, 16) != light_without_bar,
                         .plain = ImGui::GetIO().MetricsRenderVertices > 0};
        };
        auto by_body = play->save();
        const auto& player = by_body.players.front();
        const float faces = player.heading * 6.2831853F / 1024.0F;
        auto& body = by_body.segments.front().levels.front().creatures.front();
        body.position = player.position + formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 800.0F;
        body.corpse_seconds = 60.0F;
        body.holds = {228};
        const auto search_body = [&] {
            play->load(by_body);
            play->use_interaction_target();
            play->use_interaction_target();
            play->advance(frame, {});
        };
        const Shown nothing;
        const Shown low{.low = true};
        const Shown high{.high = true};
        const Shown bar{.bar = true};
        const Shown plain{.plain = true};
        const auto show_notices_in = [&](data::UiSkin skin) {
            ui.set_skins(game, {.skin = {}, .parts = {{data::UiRole::Notices, skin}}});
            CHECK(shown() == nothing);
            search_body();
        };

        CHECK(shown() == nothing);
        search_body();
        if (game.install.is_steam_version()) {
            CHECK(shown() == low);
            ui.advance(2.0F, *play);
            CHECK(shown() == nothing);
            ui.advance(1.0F, *play);

            auto save = play->save();
            auto& character = *save.players.front().character;
            character.experience = play->growth().next_level(character).asked;
            play->load(save);
            play->advance(frame, {});
            REQUIRE(play->character().level == character.level + 1);
            CHECK(shown().high);
            // The level, the points for the attributes and those for the skills.
            for (int line = 0; line < 2; ++line) {
                ui.advance(3.5F, *play);
                CHECK(shown() == nothing);
                ui.advance(0.5F, *play);
                CHECK(shown() == high);
            }

            show_notices_in(data::UiSkin::Collectors);
        }
        CHECK(shown() == bar);
        ui.advance(1.5F, *play);
        show_notices_in(data::UiSkin::Plain);
        CHECK(shown() == plain);
        ui.advance(6.0F, *play);
        CHECK(shown() == nothing);
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: the player chooses a heraldry that an NPC has offered, which no key closes, on the page of the "
          "Collector's Edition or in the window of Steam, and a saved game keeps the offer") {
    using Button = Pointer::Button;
    struct Shown {
        std::filesystem::path root;
        std::filesystem::path other;
        bool is_steam_window;
    };
    std::vector<Shown> games;
    for (const auto& root : install_dirs<CollectorsEdition>()) {
        games.push_back({root, {}, false});
        for (const auto& steam : install_dirs<SteamEdition>()) {
            games.push_back({steam, root, false});
        }
    }
    for (const auto& root : install_dirs<SteamEdition>()) {
        games.push_back({root, {}, true});
    }
    for (const auto& [root, other, is_steam_window] : games) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root, other);
        const auto& play = screen.play;
        auto& ui = screen.ui;
        if (!other.empty()) {
            ui.set_skins(screen.game, {.skin = {}, .parts = {{data::UiRole::Conversation, data::UiSkin::Collectors}}});
        }
        // The page of the Collector's Edition is at 403, 360 of a layout that is 600 high.
        const auto on_page = [](float x, float y) {
            return SteamScreen::At{(403.0F + x) * 1024.0F / 600.0F, (360.0F + y) * 1024.0F / 600.0F};
        };
        const auto second_icon = is_steam_window ? SteamScreen::At{525.0F, 357.0F} : on_page(60.0F, 30.0F);
        const auto choice_light = [&] { return screen.light_in(700.0F, 620.0F, 850.0F, 700.0F); };
        const auto window_light = [&] { return screen.light_in(420.0F, 245.0F, 860.0F, 560.0F); };

        auto save = play->save();
        auto& offered = *save.players.front().character;
        offered.heraldries = 1;
        offered.quests = {};
        offered.quests[22] = 1;
        play->load(save);
        CHECK(screen.shown() == 0);
        CHECK(!ui.is_open());
        const int before = is_steam_window ? window_light() : choice_light();
        offered.heraldry_offer = 1;
        play->load(save);
        CHECK(screen.shown() == 0);
        CHECK(ui.is_open());
        CHECK((is_steam_window ? window_light() : choice_light()) > before + 1000);
        // In Steam the keys are still those of the game.
        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE) == !is_steam_window);
        CHECK(screen.shown() == 0);
        CHECK(ui.is_open());
        CHECK(play->save().players.front().character->heraldry_offer == 1);

        if (is_steam_window) {
            screen.press(Button::Left, second_icon);
            CHECK(play->character().heraldries == 1);
        }
        screen.put(Button::Left, true, is_steam_window ? SteamScreen::At{576.0F, 517.0F} : second_icon);
        CHECK(play->character().heraldries == (std::uint64_t{1} << 9 | 1));
        CHECK(play->character().heraldry_offer == 0);
        CHECK(!ui.is_open());
        CHECK(screen.shown() == 0);
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: in the play scene a game of the Collector's Edition shows the parts of Steam with the folders of "
          "both versions") {
    const auto others = install_dirs<SteamEdition>();
    for (const auto& root : install_dirs<CollectorsEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr || others.empty()) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root, others.front());
        const auto& play = screen.play;
        auto& ui = screen.ui;
        // All in pixels of Steam's layout.
        const auto class_light = [&] { return screen.light_in(92.0F, 100.0F, 108.0F, 126.0F); };
        const auto log_light = [&] { return screen.light_in(40.0F, 230.0F, 600.0F, 320.0F); };
        const auto panel_light = [&] { return screen.light_in(460.0F, 300.0F, 800.0F, 390.0F); };
        const auto lock_light = [&] { return screen.light_in(790.0F, 400.0F, 1100.0F, 700.0F); };
        const auto talk_light = [&] { return screen.light_in(910.0F, 620.0F, 1240.0F, 900.0F); };
        const auto remark_light = [&] { return screen.light_in(590.0F, 120.0F, 730.0F, 160.0F); };
        CHECK(screen.shown() == 0);
        CHECK(class_light() == 0);
        const auto at_start = play->save();

        ui.set_skins(screen.game, {.skin = data::UiSkin::Steam, .parts = {}});
        ui.prepare(*play, screen.target.extent());
        CHECK(screen.shown() == 0);
        CHECK(class_light() > 0);

        auto save = at_start;
        auto& player = save.players.front();
        player.character->quests = {};
        player.character->quests[1] = 1;
        play->load(save);
        CHECK(screen.shown() == 0);
        const int without_log = log_light();
        CHECK(screen.press_key(SDL_SCANCODE_L));
        CHECK(screen.shown() == 0);
        CHECK(log_light() > without_log);
        CHECK(screen.press_key(SDL_SCANCODE_L));

        // A new quest leaves the play going, and lies over the pack.
        auto& creatures = save.segments.front().levels.front().creatures;
        const auto npc = std::ranges::find_if(creatures, [](const auto& each) { return each.script.has_value(); });
        REQUIRE(npc != creatures.end());
        const int without_panel = panel_light();
        npc->script->shown_quest = 5;
        play->load(save);
        CHECK(screen.shown() == 0);
        CHECK(panel_light() > without_panel);
        CHECK(!ui.is_page_open());
        CHECK(screen.press_key(SDL_SCANCODE_I));
        CHECK(screen.shown() == 0);
        const int over_pack = panel_light();
        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE));
        CHECK(screen.shown() == 0);
        CHECK(panel_light() != over_pack);
        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE));

        play->load(before_trapped_chest(screen.game, at_start));
        CHECK(screen.shown() == 0);
        CHECK(lock_light() == 0);
        play->use_interaction_target();
        REQUIRE(play->lock() != nullptr);
        CHECK(screen.shown() == 0);
        CHECK(lock_light() > 0);
        play->leave_lock();

        const auto show_few = [&] {
            for (int i = 0; i < 4; ++i) {
                screen.shown();
            }
        };
        stand_before(*play, 37);
        show_few();
        CHECK(remark_light() == 0);
        play->use_interaction_target();
        show_few();
        REQUIRE(play->talk() != nullptr);
        CHECK(screen.shown() == 0);
        CHECK(talk_light() > 0);
        play->end_talk();
        show_few();
        CHECK(remark_light() > 0);

        // The goblins at the sewer gate, which attack.
        auto before_gate = at_start;
        before_gate.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        before_gate.players.front().character->hit_points = 30000;
        before_gate.flags.push_back({0, 7, 1});
        play->load(before_gate);
        CHECK(screen.shown() == 0);
        CHECK(screen.light_over_heads() == 0);
        const auto is_hurt = [](const auto& actor) { return actor.hit_points() < actor.max_hit_points(); };
        const auto actors = std::as_const(*play).simulation().actors();
        for (int i = 0; i < 3600 && std::ranges::none_of(actors, is_hurt); ++i) {
            strike_at_nearest(*play, 20);
        }
        screen.overlay.begin_frame();
        ui.show(*play);
        ImGui::Render();
        CHECK(screen.light_over_heads() > 0);

        ui.ask({.text = "Eat it?", .asks = true});
        CHECK(screen.shown() == 0);
        CHECK(ui.is_play_stopped());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene a hit of the player shows at once and goes by itself, and the bar of the "
                  "Collector's Edition names what is ahead") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root);
        const auto& play = screen.play;
        auto& ui = screen.ui;
        // The panel of a conversation would reach into the bar.
        ui.set_skins(screen.game, {.skin = {}, .parts = {{data::UiRole::Notices, data::UiSkin::Collectors},
                                                         {data::UiRole::Conversation, data::UiSkin::Plain}}});
        // Of the bar, in pixels of Steam's layout.
        const auto light = [&] { return screen.light_in(520.0F, 976.0F, 760.0F, 1008.0F); };
        // In a game of Steam the action bar is under it.
        const int without_bar = light();

        // The goblins at the sewer gate, which attack.
        const auto at_start = play->save();
        auto before_gate = at_start;
        before_gate.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        before_gate.players.front().character->hit_points = 30000;
        before_gate.flags.push_back({0, 7, 1});
        const auto show = [&] {
            screen.overlay.begin_frame();
            ui.show(*play);
            ImGui::Render();
        };
        const auto hurt_goblin = [&] {
            play->load(before_gate);
            show();
            const auto is_hurt = [](const auto& actor) { return actor.hit_points() < actor.max_hit_points(); };
            const auto actors = std::as_const(*play).simulation().actors();
            REQUIRE(std::ranges::none_of(actors, is_hurt));
            for (int i = 0; i < 3600 && std::ranges::none_of(actors, is_hurt); ++i) {
                strike_at_nearest(*play, 20);
            }
            REQUIRE(std::ranges::any_of(actors, is_hurt));
            show();
        };
        hurt_goblin();
        CHECK(light() != without_bar);
        CHECK(screen.light_over_heads() == 0);
        ui.advance(1.0F, *play);
        play->load(at_start);
        CHECK(light() == without_bar);

        // The name of a door says where it leads, on a wider bar than that of an NPC, which goes in a conversation.
        const auto light_at_end = [&] { return screen.light_in(460.0F, 976.0F, 510.0F, 1008.0F); };
        const int without_end = light_at_end();
        constexpr std::uint32_t inn_door = 118;
        const auto placements = assets::overworld_files(screen.game.install).placements();
        const auto door = std::ranges::find(placements, inn_door, &formats::TerrainPlacement::id);
        REQUIRE(door != placements.end());
        const auto is_ahead_from = [&](float heading) {
            const float faces = heading * 6.2831853F / 1024.0F;
            auto save = at_start;
            save.players.front().heading = heading;
            save.players.front().position =
                door->position - formats::Vec3{std::sin(faces), 0.0F, std::cos(faces)} * 1500.0F;
            play->load(save);
            return play->interaction_target().prop == inn_door;
        };
        REQUIRE(std::ranges::any_of(std::array{0.0F, 256.0F, 512.0F, 768.0F}, is_ahead_from));
        show();
        CHECK(light_at_end() != without_end);
        stand_before(*play, 37);
        show();
        CHECK(light() != without_bar);
        CHECK(light_at_end() == without_end);
        play->advance(frame, {});
        play->use_interaction_target();
        play->advance(frame, {});
        show();
        REQUIRE(play->talk() != nullptr);
        // By the rules of Steam the use key still works in a conversation.
        CHECK((light() != without_bar) == screen.game.install.is_steam_version());
        play->end_talk();
        play->load(at_start);

        // Steam's own number over the goblin, which does not outlast the scene.
        if (screen.game.install.is_steam_version()) {
            ui.set_skins(screen.game, {});
            hurt_goblin();
            CHECK(light() == without_bar);
            CHECK(screen.light_over_heads() > 0);
            play->load(before_gate);
            show();
            CHECK(screen.light_over_heads() == 0);
        }
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene Steam's target frame is of the foe that the player has as its target "
                  "or of the character that it speaks to, and a game of the Collector's Edition has none, and the cone "
                  "is over the target while its option is on") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root);
        const auto& play = screen.play;
        const bool is_steam_version = screen.game.install.is_steam_version();
        const auto show = [&] {
            screen.shown();
            screen.ui.prepare(*play, screen.target.extent());
        };
        // Inside the ring, and of the bar of the hit points.
        const auto portrait_light = [&] { return screen.light_in(510.0F, 56.0F, 556.0F, 102.0F); };
        const auto bar_light = [&] { return screen.light_in(325.0F, 70.0F, 477.0F, 80.0F); };
        show();
        CHECK(bar_light() == 0);

        // The goblins at the sewer gate, which attack.
        const auto at_start = play->save();
        auto before_gate = at_start;
        before_gate.players.front().position = {1074438.0F, 0.0F, 1355257.0F};
        before_gate.players.front().character->hit_points = 30000;
        before_gate.flags.push_back({0, 7, 1});
        play->load(before_gate);
        const auto& simulation = std::as_const(*play).simulation();
        for (int i = 0; i < 3600 && simulation.target() == nullptr; ++i) {
            strike_at_nearest(*play, 20);
        }
        const auto* target = simulation.target();
        REQUIRE(target != nullptr);
        CHECK((bar_light() > 0) == is_steam_version);
        // The cone in the scene, and the name that only Steam has over the head too.
        const auto scene = [&] {
            return screen.target
                .render([&](VkCommandBuffer commands, VkExtent2D extent) { play->draw(commands, extent); },
                        play->clear_colour())
                .rgba;
        };
        const auto name_light = [&] { return screen.light_in(320.0F, 140.0F, 960.0F, 850.0F); };
        const auto without_cone = scene();
        const int without_name = name_light();
        play->show_target_cone(true);
        CHECK(scene() != without_cone);
        CHECK((name_light() > without_name) == is_steam_version);
        play->show_target_cone(false);
        CHECK(scene() == without_cone);
        CHECK(name_light() == without_name);

        const int without_portrait = portrait_light();
        screen.ui.prepare(*play, screen.target.extent());
        const int foe_case = portrait_light();
        CHECK((foe_case > without_portrait + 23 * 23 * 20) == is_steam_version);
        // Loaded skins have the portrait taken again.
        screen.ui.set_skins(screen.game, {.skin = {}, .parts = {{data::UiRole::Vitals, data::UiSkin::Plain}}});
        CHECK(portrait_light() == without_portrait);
        screen.ui.prepare(*play, screen.target.extent());
        CHECK(portrait_light() == foe_case);
        screen.ui.set_skins(screen.game, {});
        if (is_steam_version) {
            CHECK(play->clear_target());
            CHECK(bar_light() == 0);
        }

        play->load(at_start);
        stand_before(*play, 37);
        show();
        // In the Collector's Edition the cone is over an NPC to speak to as well.
        const auto before_npc = scene();
        play->show_target_cone(true);
        CHECK((scene() != before_npc) == !is_steam_version);
        play->show_target_cone(false);
        play->use_interaction_target();
        show();
        REQUIRE(play->talk() != nullptr);
        show();
        CHECK((bar_light() > 0) == is_steam_version);
        const int speaker_light = portrait_light();
        CHECK((speaker_light > 23 * 23 * 20) == is_steam_version);
        CHECK((speaker_light != foe_case) == is_steam_version);
        play->end_talk();
        show();
        CHECK(bar_light() == 0);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in the play scene the compass of the Collector's Edition turns with the player while its "
                  "option is on, and a game of Steam has it for who asks") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {800, 600});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        Ui ui(game, *graphics, target.render_pass());
        // Of the dial, and of the needle over its middle.
        const auto light = [&] {
            const auto shown = target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                {0.0F, 0.0F, 0.0F, 1.0F});
            return std::pair(light_of(shown, 735, 1, 64, 64), light_of(shown, 751, 17, 32, 32));
        };
        const auto light_when_facing = [&](float heading) {
            auto save = play->save();
            save.players.front().heading = heading;
            play->load(save);
            return light();
        };
        const std::pair nothing(0, 0);

        if (game.install.is_steam_version()) {
            CHECK(light() == nothing);
            ui.set_skins(game, {.skin = {}, .parts = {{data::UiRole::Compass, data::UiSkin::Collectors}}});
        }
        const auto to_north = light_when_facing(0.0F);
        const auto to_east = light_when_facing(256.0F);
        CHECK(to_north.second > 10000);
        CHECK(to_east.second != to_north.second);
        // The dial round the needle stays as it is.
        CHECK(to_east.first - to_east.second == to_north.first - to_north.second);
        ui.set_options({.compass = false});
        CHECK(light() == nothing);
        ui.set_options({});
        CHECK(light() == to_east);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the quest log, a quest that an NPC shows and the letter that the player picks up have the page "
                  "of the Collector's Edition or the log and the panel of Steam over the play scene") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        constexpr std::uint16_t summons = 120;
        const LoadedGame game(root);
        // As large as the layout of the page.
        render::OffscreenTarget target(*graphics, {800, 600});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        IMGUI_CHECKVERSION();
        const std::unique_ptr<ImGuiContext, void (*)(ImGuiContext*)> gui(ImGui::CreateContext(), ImGui::DestroyContext);
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().DisplaySize = {800.0F, 600.0F};
        ImGui::GetIO().Fonts->Build();
        Ui ui(game, *graphics, target.render_pass(),
              {.skin = {}, .parts = {{data::UiRole::Quests, data::UiSkin::Collectors}}});
        const auto show = [&] {
            play->advance(frame, {});
            ImGui::NewFrame();
            ui.show(*play);
            ImGui::Render();
            return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                                 {0.0F, 0.0F, 0.0F, 1.0F});
        };
        // Of the first lines below the title, where no other part draws.
        const auto light = [&] {
            const int sum = light_of(show(), 300, 85, 320, 45);
            CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
            return sum;
        };
        const auto takes_key = [&](SDL_Scancode scancode) { return press_in(ui, scancode, *play); };
        // The first lines alone: the status bar moves with the time.
        const auto page_lines = [&] {
            const auto shown = show();
            std::vector<std::byte> texels;
            for (std::size_t y = 85; y < 130; ++y) {
                const auto row = shown.rgba.begin() + static_cast<std::ptrdiff_t>(y * shown.width * 4);
                texels.insert(texels.end(), row + 300 * 4, row + 620 * 4);
            }
            return texels;
        };
        const auto scroll_rows = [&](int steps) {
            SDL_Event event{};
            event.type = SDL_EVENT_MOUSE_WHEEL;
            event.wheel.integer_y = steps;
            ui.handle(event, *play);
            return page_lines();
        };
        const auto press_at = [&](float x, float y) {
            SDL_Event event{};
            event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            event.button.button = SDL_BUTTON_LEFT;
            event.button.down = true;
            event.button.x = x;
            event.button.y = y;
            return ui.handle(event, *play);
        };
        // The cross is as far down as the page has lines.
        const auto press_down_page = [&](float x) {
            for (float y = 90.0F; y < 600.0F && ui.is_open(); y += 20.0F) {
                CHECK(press_at(x, y));
            }
        };

        auto save = play->save();
        auto& quests = save.players.front().character->quests;
        quests = {};
        quests[1] = 1;
        play->load(save);
        CHECK(light() == 0);
        CHECK(takes_key(SDL_SCANCODE_L));
        CHECK(light() > 0);
        CHECK(ui.is_page_open() != game.install.is_steam_version());
        const auto short_log = page_lines();
        CHECK(scroll_rows(-1) == short_log);
        press_down_page(600.0F);
        CHECK(ui.is_open());
        press_down_page(640.0F);
        CHECK(!ui.is_open());
        CHECK(light() == 0);

        for (std::size_t quest = 1; quest < 60; ++quest) {
            quests[quest] = 1;
        }
        play->load(save);
        CHECK(takes_key(SDL_SCANCODE_L));
        const auto upper_end = page_lines();
        CHECK(scroll_rows(-1) != upper_end);
        CHECK(scroll_rows(1) == upper_end);
        CHECK(scroll_rows(-1000) != upper_end);
        CHECK(takes_key(SDL_SCANCODE_L));
        CHECK(light() == 0);

        quests = {};
        auto& level = save.segments.front().levels.front();
        const auto npc = std::ranges::find_if(level.creatures, [](const auto& each) { return each.script.has_value(); });
        REQUIRE(npc != level.creatures.end());
        npc->script->shown_quest = 5;
        play->load(save);
        CHECK(light() > 0);
        CHECK(takes_key(SDL_SCANCODE_L));
        CHECK(light() == 0);

        npc->script->shown_quest.reset();
        auto& letter = level.dropped.emplace_back();
        letter.item = summons;
        letter.position = save.players.front().position;
        play->load(save);
        CHECK(light() == 0);
        play->use_interaction_target();
        CHECK(light() > 0);
        CHECK(play->character().carries(summons));
        CHECK(takes_key(SDL_SCANCODE_L));
        CHECK(ui.is_open());
        press_down_page(592.0F);
        CHECK(!ui.is_open());
        CHECK(graphics->validation_messages() == 0);
        if (!game.install.is_steam_version()) {
            continue;
        }

        // Unasked, a game of Steam has its own panel, which leaves the keys and the mouse to the game. Left of the bags.
        ui.set_skins(game, {});
        const auto panel_light = [&] { return light_of(show(), 290, 180, 90, 50); };
        const auto press_cross = [&] { return press_at(831.0F * 0.625F, 257.0F * 600.0F / 1024.0F); };
        level.dropped.clear();
        npc->script->shown_quest = 5;
        play->load(save);
        CHECK(panel_light() > 0);
        CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
        CHECK(!ui.is_open());
        CHECK(!takes_key(SDL_SCANCODE_W));
        CHECK(!press_cross());
        CHECK(panel_light() > 0);
        CHECK(takes_key(SDL_SCANCODE_I));
        CHECK(press_cross());
        CHECK(panel_light() == 0);
        CHECK(ui.is_open());
        CHECK(takes_key(SDL_SCANCODE_I));

        play->load(save);
        CHECK(panel_light() > 0);
        CHECK(takes_key(SDL_SCANCODE_ESCAPE));
        CHECK(panel_light() == 0);
        CHECK(!takes_key(SDL_SCANCODE_ESCAPE));

        const auto show_few = [&] {
            for (int i = 0; i < 3; ++i) {
                show();
            }
        };
        // The messenger shows a quest as the player asks about the letter, and the end of the conversation closes it.
        npc->script->shown_quest.reset();
        play->load(save);
        stand_before(*play, 37);
        show_few();
        play->use_interaction_target();
        show_few();
        REQUIRE(play->talk() != nullptr);
        CHECK(panel_light() == 0);
        play->ask("Letter");
        show_few();
        CHECK(panel_light() > 0);
        play->end_talk();
        show_few();
        CHECK(panel_light() == 0);

        // Play goes on beside Steam's log.
        const auto names_light = [&] { return light_of(show(), 200, 145, 170, 220); };
        const auto task_light = [&] { return light_of(show(), 36, 140, 150, 60); };
        const auto press = [&](float layout_x, float layout_y) {
            CHECK(press_at(layout_x * 0.625F, layout_y * 600.0F / 1024.0F));
        };
        for (std::size_t quest = 1; quest < 60; ++quest) {
            quests[quest] = 1;
        }
        play->load(save);
        stand_before(*play, 37);
        show_few();
        play->use_interaction_target();
        show_few();
        REQUIRE(play->talk() != nullptr);
        // The bags and the equipment open beside a conversation. Any other window ends it, which closes them all.
        CHECK(takes_key(SDL_SCANCODE_I));
        CHECK(takes_key(SDL_SCANCODE_C));
        show_few();
        CHECK(play->talk() != nullptr);
        CHECK(play->bonus_points().has_value());
        CHECK(takes_key(SDL_SCANCODE_L));
        show_few();
        CHECK(play->talk() == nullptr);
        CHECK(!ui.is_open());
        CHECK(takes_key(SDL_SCANCODE_L));
        const int first_page = names_light();
        CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
        CHECK(!ui.is_page_open());
        const int no_task = task_light();
        press(457.0F, 266.0F);
        CHECK(task_light() > no_task);
        press(545.0F, 673.0F);
        const int second_page = names_light();
        CHECK(second_page != first_page);
        press(580.0F, 182.0F);
        CHECK(!ui.is_open());
        CHECK(task_light() == 0);
        CHECK(takes_key(SDL_SCANCODE_L));
        CHECK(names_light() == second_page);
        CHECK(task_light() == no_task);
        press(373.0F, 673.0F);
        CHECK(names_light() == first_page);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the message box over the play scene closes by its buttons alone, and by Esc for a "
                  "question of Steam, and whoever asks gets the answer") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const auto window = hidden_window(800, 600);
        const LoadedGame game(root);
        const bool is_steam_version = game.install.is_steam_version();
        render::OffscreenTarget target(*graphics, {800, 600});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        Ui ui(game, *graphics, target.render_pass());

        using Answer = OpenWindows::Answer;
        struct At {
            float x = 0;
            float y = 0;
        };
        constexpr At beside{100.0F, 100.0F};
        // Of the box of the Collector's Edition.
        constexpr At left_button{288.0F, 468.0F};
        constexpr At right_button{513.0F, 468.0F};
        // Of the sprites, where no other part draws.
        const auto light = [&] {
            const auto drawn = target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                {0.0F, 0.0F, 0.0F, 1.0F});
            return light_of(drawn, 200, 200, 400, 345);
        };
        const auto plain_windows = [&] {
            for (int i = 0; i < 2; ++i) {
                overlay.begin_frame();
                ui.show(*play);
                ImGui::Render();
            }
            return ImGui::GetIO().MetricsRenderWindows;
        };
        const auto takes_key = [&](SDL_Scancode scancode) { return press_in(ui, scancode, *play); };
        const auto move_to = [&](At at) {
            SDL_Event event{};
            event.type = SDL_EVENT_MOUSE_MOTION;
            event.motion.x = at.x;
            event.motion.y = at.y;
            return ui.handle(event, *play);
        };
        const auto press = [&](At at, std::uint8_t button = SDL_BUTTON_LEFT) {
            SDL_Event event{};
            event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            event.button.button = button;
            event.button.down = true;
            event.button.x = at.x;
            event.button.y = at.y;
            return ui.handle(event, *play);
        };
        // The place of an answer in Steam's own box.
        const auto place_of = [](Answer answer) {
            for (float y = 0; y < 600.0F; y += 4.0F) {
                for (float x = 0; x < 800.0F; x += 4.0F) {
                    if (ui::SteamMessageBox::pressed({.text = {}, .asks = true}, x, y, 800.0F, 600.0F) == answer) {
                        return At{x, y};
                    }
                }
            }
            return At{};
        };
        using Sounds = std::vector<std::int32_t>;
        light();
        plain_windows();
        CHECK(light() == 0);
        CHECK(!ui.is_play_stopped());

        // A message has the box of the Collector's Edition in both versions, over a window that waits under it.
        ui.set_skins(game, {.skin = {}, .parts = {{data::UiRole::SavedGames, data::UiSkin::Plain}}});
        ui.choose_save();
        CHECK(plain_windows() > 0);
        ui.tell_not_loaded("quick.json", data::SaveVersionError("version 9"));
        CHECK(ui.sounds().take() == Sounds{25});
        CHECK(ui.is_open());
        CHECK(ui.is_play_stopped());
        CHECK(ui.is_page_open());
        CHECK(plain_windows() == 0);
        CHECK(light() > 0);
        for (const auto scancode : {SDL_SCANCODE_ESCAPE, SDL_SCANCODE_RETURN, SDL_SCANCODE_I, SDL_SCANCODE_W}) {
            CAPTURE(scancode);
            CHECK(takes_key(scancode));
        }
        CHECK(move_to(beside));
        CHECK(press(beside));
        CHECK(press(right_button, SDL_BUTTON_RIGHT));
        ui.advance(1.0F, *play);
        CHECK(ui.is_play_stopped());
        CHECK(ui.sounds().take().empty());
        CHECK(press(right_button));
        CHECK(press(right_button));
        CHECK(ui.sounds().take() == Sounds{24});
        ui.advance(0.4F, *play);
        CHECK(ui.is_play_stopped());
        ui.advance(0.2F, *play);
        CHECK(!ui.is_play_stopped());
        CHECK(light() == 0);
        CHECK(plain_windows() > 0);
        ui.close_window();
        CHECK(!ui.is_open());
        CHECK(plain_windows() == 0);

        std::optional<Answer> answer;
        const auto ask = [&] {
            answer.reset();
            ui.ask({.text = "Overwrite?", .asks = true}, [&](Answer given) { answer = given; });
        };
        ask();
        CHECK(ui.sounds().take().empty());
        CHECK(ui.is_open());
        CHECK(ui.is_page_open());
        // The scene goes on behind a question of Steam.
        CHECK(ui.is_play_stopped() != is_steam_version);
        move_to(beside);
        const int unlit = light();
        CHECK(unlit > 0);
        CHECK(press(beside));
        CHECK(takes_key(SDL_SCANCODE_RETURN));
        ui.advance(1.0F, *play);
        CHECK(!answer);
        CHECK(takes_key(SDL_SCANCODE_ESCAPE));
        ui.advance(1.0F, *play);
        if (is_steam_version) {
            CHECK(answer == Answer::No);
            for (const auto wanted : {Answer::Yes, Answer::No}) {
                ask();
                move_to(place_of(wanted));
                CHECK(light() != unlit);
                CHECK(press(place_of(wanted)));
                ui.advance(0.0F, *play);
                CHECK(answer == wanted);
            }
            CHECK(ui.sounds().take().empty());
        } else {
            CHECK(!answer);
            CHECK(press(right_button));
            ui.advance(0.4F, *play);
            CHECK(!answer);
            ui.advance(0.2F, *play);
            CHECK(answer == Answer::No);
            ask();
            CHECK(press(left_button));
            ui.advance(0.6F, *play);
            CHECK(answer == Answer::Yes);
            CHECK(ui.sounds().take() == Sounds{24, 24});
        }
        CHECK(!ui.is_open());

        ui.set_skins(game, {.skin = data::UiSkin::Plain, .parts = {}});
        const int plain_before = plain_windows();
        ui.tell_not_saved("quick.json");
        CHECK(light() == 0);
        CHECK(plain_windows() > 0);
        CHECK(plain_before == 0);
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: the menu of the Collector's Edition saves the game in a slot with a name, and asks before it writes "
          "over a file, also one that cannot be read, and before it ends the game") {
    for (const auto& root : install_dirs<CollectorsEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {800, 600});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        const std::unique_ptr<ImGuiContext, void (*)(ImGuiContext*)> gui(ImGui::CreateContext(), ImGui::DestroyContext);
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().DisplaySize = {800.0F, 600.0F};
        ImGui::GetIO().Fonts->Build();
        Ui ui(game, *graphics, target.render_pass());
        const TemporaryDirectory folder;
        int reports = 0;
        ui.keep_saves_in(folder.path, [&](const std::string&) { ++reports; });

        struct At {
            float x = 0;
            float y = 0;
        };
        constexpr At save_button{400.0F, 312.0F};
        constexpr At resume_button{400.0F, 342.0F};
        constexpr At quit_button{400.0F, 372.0F};
        constexpr At third_slot{30.0F, 304.0F};
        constexpr At fifth_slot{30.0F, 458.0F};
        constexpr At yes{288.0F, 468.0F};
        constexpr At no{513.0F, 468.0F};
        // A message box closes within the time of a frame here.
        const auto shown = [&] {
            ui.advance(0.6F, *play);
            ImGui::NewFrame();
            ui.show(*play);
            ImGui::Render();
            return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                                 {0.0F, 0.0F, 0.0F, 1.0F});
        };
        const auto press = [&](At at) {
            SDL_Event event{};
            event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
            event.button.button = SDL_BUTTON_LEFT;
            event.button.down = true;
            event.button.x = at.x;
            event.button.y = at.y;
            CHECK(ui.handle(event, *play));
            shown();
        };
        const auto press_key = [&](SDL_Scancode scancode) { return press_in(ui, scancode, *play); };
        const auto type = [&](const char* text) {
            SDL_Event event{};
            event.type = SDL_EVENT_TEXT_INPUT;
            event.text.text = text;
            CHECK(ui.handle(event, *play));
        };
        const auto asks = [&] { return ui.is_play_stopped(); };
        const auto file_of = [&](std::uint32_t slot) {
            return data::save_file(folder.path, {play->character().id, data::SaveSlot::Kind::Numbered, slot});
        };
        const auto name_in = [&](std::uint32_t slot) { return data::Save::parse(formats::read_file(file_of(slot))).name; };
        shown();

        ui.open_menu(*play);
        CHECK(ui.is_page_open());
        CHECK(!ui.is_play_stopped());
        press(third_slot);
        press(save_button);
        CHECK(ui.is_typing_name());
        // A key that opens a window in play is only typed here.
        CHECK(press_key(SDL_SCANCODE_I));
        type("Gates");
        CHECK(press_key(SDL_SCANCODE_BACKSPACE));
        CHECK(press_key(SDL_SCANCODE_RETURN));
        CHECK(!ui.is_typing_name());
        CHECK(!ui.is_open());
        CHECK(name_in(2) == "Gate");
        CHECK(data::screenshot_of(folder.path, {play->character().id, data::SaveSlot::Kind::Numbered, 2}).has_value());

        // The slot is still the chosen one. Enter on nothing keeps the name that it has.
        const auto overwrite_save = [&] {
            ui.open_menu(*play);
            press(save_button);
            CHECK(asks());
            press(no);
            CHECK(!asks());
            CHECK(!ui.is_typing_name());
            press(save_button);
            press(yes);
            CHECK(ui.is_typing_name());
        };
        overwrite_save();
        CHECK(press_key(SDL_SCANCODE_KP_5));
        CHECK(press_key(SDL_SCANCODE_RETURN));
        CHECK(!ui.is_open());
        CHECK(name_in(2) == "Gate");

        // What cannot be written leaves the old file, and the player is told.
        std::filesystem::create_directory(folder.path / play->character().id / "2.json.new");
        overwrite_save();
        type("way");
        CHECK(press_key(SDL_SCANCODE_RETURN));
        CHECK(asks());
        CHECK(reports == 1);
        press(yes);
        CHECK(!ui.is_open());
        CHECK(name_in(2) == "Gate");

        formats::write_file(file_of(4), std::as_bytes(std::span(std::string_view("nothing of a saved game"))));
        ui.open_menu(*play);
        CHECK(reports == 2);
        press(fifth_slot);
        press(save_button);
        CHECK(asks());
        press(no);
        press(resume_button);
        CHECK(!ui.is_open());
        CHECK(formats::read_file(file_of(4)).size() == 23);

        ui.open_menu(*play);
        press(quit_button);
        press(no);
        CHECK(!ui.is_in_menu());
        press(quit_button);
        press(yes);
        CHECK(ui.is_in_menu());
        CHECK(!ui.quits());
        CHECK(!data::has_save(folder.path, {play->character().id, data::SaveSlot::Kind::Autosave}));

        // Eleven of another hero, each older than the one before.
        auto older = data::Save::parse(formats::read_file(file_of(2)));
        older.players.front().character->name = "Brom";
        const auto brom = data::new_character_id();
        const auto file_of_brom = [&](std::uint32_t slot) {
            return data::save_file(folder.path, {brom, data::SaveSlot::Kind::Numbered, slot});
        };
        std::filesystem::create_directory(folder.path / brom);
        for (std::uint32_t slot = 0; slot < 11; ++slot) {
            older.name = "Mill " + std::to_string(slot);
            older.saved_at -= std::chrono::hours(1);
            const auto json = older.serialize();
            formats::write_file(file_of_brom(slot), std::as_bytes(std::span(json)));
        }
        constexpr At load_button = save_button;
        constexpr At main_menu_button = resume_button;
        constexpr At second_slot{30.0F, 227.0F};
        ui.choose_save(OpenWindows::main_menu_list);
        const auto first_page = shown();
        CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
        CHECK(!ui.cursor_place(*play, {800, 600}));
        ui.sounds().take();
        press(second_slot);
        CHECK(!ui.take_chosen_save());
        press(second_slot);
        CHECK(ui.take_chosen_save() == file_of_brom(0));
        CHECK(ui.sounds().take() == std::vector<std::int32_t>{26, 26});
        SDL_Event wheel{};
        wheel.type = SDL_EVENT_MOUSE_WHEEL;
        wheel.wheel.integer_y = -1;
        ui.handle(wheel, *play);
        CHECK(light_of(shown(), 96, 294, 189, 66) != light_of(first_page, 96, 294, 189, 66));
        press(load_button);
        const auto chosen = ui.take_chosen_save();
        CHECK(chosen == file_of_brom(9));
        press(third_slot);
        press(load_button);
        CHECK(!ui.take_chosen_save());
        press(main_menu_button);
        CHECK(ui.is_in_menu());
        press(second_slot);
        press(second_slot);
        CHECK(!ui.take_chosen_save());

        REQUIRE(chosen);
        play->load(data::Save::parse(formats::read_file(*chosen)));
        ui.close_window();
        CHECK(play->character().name == "Brom");
        // Over the game, as the key for the quick save opens it.
        ui.choose_save();
        CHECK(ui.is_play_stopped());
        CHECK(!ui.is_in_menu());
        press(main_menu_button);
        CHECK(!ui.is_open());

        ui.set_skins(game, {.skin = data::UiSkin::Plain, .parts = {}});
        ui.open_menu(*play);
        shown();
        shown();
        CHECK(ImGui::GetIO().MetricsRenderWindows > 0);
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: the menu of Steam saves the game under a new number, asks before it writes over a saved game, "
          "deletes one or leaves the game, and has a screen that loads one") {
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root);
        using Button = SteamScreen::Button;
        using At = SteamScreen::At;
        auto& ui = screen.ui;
        auto& play = *screen.play;
        constexpr At save_button{600.0F, 715.0F};
        constexpr At load_button{600.0F, 765.0F};
        constexpr At quit_button{600.0F, 865.0F};
        constexpr At tag_button{835.0F, 155.0F};
        constexpr At menu_button{218.0F, 992.0F};
        constexpr At upper_row{600.0F, 365.0F};
        constexpr At second_row{600.0F, 425.0F};
        constexpr At yes{490.0F, 810.0F};
        constexpr At no{790.0F, 810.0F};
        // OK of a message, which has the box of the Collector's Edition.
        constexpr At ok{449.0F, 799.0F};

        const TemporaryDirectory folder;
        const auto other = folder.path / data::new_character_id();
        std::filesystem::create_directory(other);
        formats::write_file(other / "7.json", std::as_bytes(std::span(std::string_view("nothing of a saved game"))));
        ui.keep_saves_in(folder.path, [](const std::string&) {});
        const auto press = [&](At at, Button button = Button::Left) {
            screen.move_to(at);
            screen.shown();
            screen.put(button, true, at);
            screen.shown();
        };
        const auto type = [&](const char* text) {
            SDL_Event event{};
            event.type = SDL_EVENT_TEXT_INPUT;
            event.text.text = text;
            CHECK(ui.handle(event, play));
        };
        const auto slot = [&](std::uint32_t number) {
            return data::SaveSlot{play.character().id, data::SaveSlot::Kind::Numbered, number};
        };
        const auto has = [&](std::uint32_t number) { return data::has_save(folder.path, slot(number)); };
        screen.shown();

        ui.open_menu(play);
        CHECK(ui.is_page_open());
        CHECK(!ui.is_play_stopped());
        press(tag_button);
        CHECK(ui.is_typing_name());
        type("a?");
        CHECK(screen.press_key(SDL_SCANCODE_RETURN));
        CHECK(ui.sounds().take() == std::vector<std::int32_t>{22});
        press(tag_button);
        type("gate");
        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE));
        CHECK(!ui.is_typing_name());
        press(save_button);
        CHECK(!ui.is_open());
        CHECK(data::Save::parse(formats::read_file(data::save_file(folder.path, slot(8)))).name == "gate");
        CHECK(data::screenshot_of(folder.path, slot(8)).has_value());
        CHECK(screen.press_key(SDL_SCANCODE_I));
        CHECK(!ui.is_page_open());
        press(menu_button);
        CHECK(ui.is_page_open());
        press(save_button);
        CHECK(has(9));

        // The newest game is the uppermost, when they are not of the same second.
        auto older = data::Save::parse(formats::read_file(data::save_file(folder.path, slot(8))));
        older.saved_at -= std::chrono::hours(1);
        const auto json = older.serialize();
        formats::write_file(data::save_file(folder.path, slot(8)), std::as_bytes(std::span(json)));
        const auto ask_to_overwrite = [&](At row) {
            ui.open_menu(play);
            press(row);
            press(save_button);
        };
        ask_to_overwrite(second_row);
        press(no);
        CHECK(ui.is_open());
        CHECK(has(8));
        CHECK(!has(10));
        press(save_button);
        press(yes);
        CHECK(!ui.is_open());
        CHECK(!has(8));
        CHECK(has(9));
        CHECK(has(10));

        // What cannot be written leaves the old game where it was, and the player is told.
        std::filesystem::create_directory(folder.path / play.character().id / "11.json.new");
        ask_to_overwrite(upper_row);
        press(yes);
        CHECK(ui.is_play_stopped());
        CHECK(has(9));
        CHECK(has(10));
        CHECK(!has(11));
        press(ok);
        ui.advance(0.6F, play);
        CHECK(!ui.is_open());

        ui.open_menu(play);
        for (const auto answer : {no, yes}) {
            press(upper_row, Button::Right);
            CHECK(has(9));
            CHECK(has(10));
            press(answer);
            CHECK(ui.is_open());
        }
        const auto left = data::saves_of(folder.path, play.character().id, [](const std::string&) {});
        REQUIRE(left.size() == 1);

        press(load_button);
        press(no);
        CHECK(!ui.is_play_stopped());
        press(load_button);
        press(yes);
        CHECK(ui.is_play_stopped());
        CHECK(ui.is_in_menu());
        CHECK(!ui.take_chosen_save());
        press(upper_row);
        CHECK(ui.take_chosen_save() == data::save_file(folder.path, left[0].slot));
        const int list_light = screen.light_in(0.0F, 0.0F, 1280.0F, 1024.0F);
        // MAIN MENU is in its place there.
        press(save_button);
        CHECK(ui.is_in_menu());
        CHECK(screen.light_in(0.0F, 0.0F, 1280.0F, 1024.0F) != list_light);

        ui.open_menu(play);
        press(quit_button);
        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE));
        screen.shown();
        CHECK(!ui.is_in_menu());

        // An autosave that cannot be written holds nothing up.
        int reports = 0;
        ui.keep_saves_in(folder.path, [&](const std::string&) { ++reports; });
        const data::SaveSlot autosave{play.character().id, data::SaveSlot::Kind::Autosave};
        const auto blocker = folder.path / play.character().id / "autosave.json.new";
        std::filesystem::create_directory(blocker);
        ui.sounds().take();
        press(quit_button);
        press(yes);
        CHECK(ui.is_in_menu());
        CHECK(!ui.quits());
        CHECK(reports == 1);
        CHECK(!data::has_save(folder.path, autosave));
        // The player is told.
        CHECK(ui.sounds().take() == std::vector<std::int32_t>{25});
        press(ok);
        ui.advance(0.6F, play);
        std::filesystem::remove(blocker);
        ui.autosave(play);
        CHECK(data::screenshot_of(folder.path, autosave).has_value());
        data::delete_save(folder.path, left[0].slot);
        ui.choose_save();
        press(upper_row);
        CHECK(ui.take_chosen_save() == data::save_file(folder.path, autosave));
        // The screen of the Collector's Edition has pages, so it can show these too. Its first slot is the chosen one.
        ui.set_skins(screen.game, {.skin = data::UiSkin::Collectors, .parts = {}});
        ui.choose_save();
        press({48.0F, 282.0F});
        CHECK(ui.take_chosen_save() == data::save_file(folder.path, autosave));
        CHECK(ui.is_play_stopped());
        ui.set_skins(screen.game, {});
        ui.choose_save();
        press(upper_row, Button::Right);
        press(yes);
        CHECK(!data::has_save(folder.path, autosave));

        auto dead = play.save();
        dead.players.front().character->hit_points = 0;
        play.load(dead);
        ui.autosave(play);
        CHECK(!data::has_save(folder.path, autosave));
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the page of the settings changes an option at once, holds the file back while a thumb is "
                  "held, sets the defaults of its version and leads to the page of the keys and the main menu") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const auto window = hidden_window(800, 600);
        const LoadedGame game(root);
        const bool is_steam_version = game.install.is_steam_version();
        // That of the layout of the page.
        render::OffscreenTarget target(*graphics, is_steam_version ? VkExtent2D{1280, 1024} : VkExtent2D{800, 600});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        Ui ui(game, *graphics, target.render_pass(),
              {.skin = {}, .parts = {{data::UiRole::MainMenu, data::UiSkin::Plain}}});

        const auto shipped = formats::GameOptions::shipped_with(is_steam_version);
        data::Settings settings;
        settings.options = shipped;
        settings.options.compass = false;
        settings.options.point_and_click = true;
        settings.display = {.fullscreen = true, .width = 1000, .height = 700};
        ui.set_options(settings.options);

        formats::Image drawn;
        // Like a frame of the program. Returns whether the player has changed a setting.
        const auto pass = [&] {
            ui.advance(frame, *play);
            overlay.begin_frame();
            ui.show(*play);
            const auto changed = ui.show_settings(settings, window.get());
            ImGui::Render();
            if (changed) {
                settings = *changed;
                ui.set_options(settings.options);
            }
            drawn = target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                {0.0F, 0.0F, 0.0F, 1.0F});
            return changed.has_value();
        };
        struct At {
            float x;
            float y;
        };
        const auto at = [&](At collectors, At steam) { return is_steam_version ? steam : collectors; };
        const auto send = [&](SDL_EventType type, At place) {
            SDL_Event event{};
            event.type = type;
            event.motion.windowID = SDL_GetWindowID(window.get());
            if (type == SDL_EVENT_MOUSE_MOTION) {
                event.motion.x = place.x;
                event.motion.y = place.y;
            } else {
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                event.button.x = place.x;
                event.button.y = place.y;
            }
            ui.handle(event, *play);
        };
        const auto click = [&](At place) {
            send(SDL_EVENT_MOUSE_BUTTON_DOWN, place);
            send(SDL_EVENT_MOUSE_BUTTON_UP, place);
        };
        const auto escape = [&] { ui.handle(key(SDL_SCANCODE_ESCAPE, true), *play); };
        const auto shows_window = [](const char* title) {
            const auto* shown = ImGui::FindWindowByName(title);
            return shown != nullptr && shown->Active;
        };
        const auto* main_menu = "Dungeon Lords";
        const auto* plain_window = "Settings (settings.json)";
        const auto keys_button = at({400, 313}, {640, 622});
        const auto defaults_button = at({400, 343}, {640, 672});
        const auto exit_button = at({400, 373}, {640, 722});
        const auto more_button = at({400, 403}, {640, 772});

        ui.open_main_menu();
        ui.open_options();
        CHECK(!pass());
        CHECK(ui.is_in_menu());
        CHECK(!shows_window(main_menu));
        CHECK(!shows_window(plain_window));

        // The right arrow of the random encounters.
        click(at({213, 206}, {850, 173}));
        CHECK(ui.sounds().take() == std::vector<std::int32_t>{23});
        CHECK(pass());
        CHECK(settings.options.random_encounters == 2);
        CHECK(!pass());

        // The thumb of the effects.
        send(SDL_EVENT_MOUSE_BUTTON_DOWN, at({624, 440}, {1206, 310}));
        CHECK(!pass());
        send(SDL_EVENT_MOUSE_MOTION, at({500, 440}, {900, 310}));
        CHECK(pass());
        CHECK(settings.options.sound_volume == 0);
        CHECK(ui.is_dragging_slider());
        CHECK(!ui.take_volume_sound());
        send(SDL_EVENT_MOUSE_BUTTON_UP, at({500, 440}, {900, 310}));
        CHECK(!ui.is_dragging_slider());
        const auto heard = ui.take_volume_sound();
        REQUIRE(heard);
        CHECK(heard->number == 431);
        CHECK(heard->bus == audio::Bus::Effects);

        // The gamma does nothing.
        click(at({603, 208}, {115, 310}));
        CHECK(ui.sounds().take().empty());
        CHECK(!pass());

        // The right arrow of the resolution.
        const auto sizes = display_sizes(window.get());
        const auto larger = sizes.upper_bound({1000, 700});
        click(at({709, 161}, {227, 243}));
        CHECK(pass() == (larger != sizes.end()));
        CHECK(settings.display.width == (larger != sizes.end() ? larger->first : 1000));
        CHECK(settings.display.fullscreen);

        click(defaults_button);
        CHECK(pass());
        auto expected = shipped;
        // Each is on the page of the other version alone.
        (is_steam_version ? expected.compass : expected.point_and_click) = !is_steam_version;
        CHECK(settings.options == expected);
        CHECK(settings.display == data::Display{.fullscreen = true});
        CHECK(!pass());

        // The second key of JUMP, in row 8, or 6 in Steam, and the first one of FORWARD.
        using Keys = std::vector<std::string>;
        const auto key_of_jump = at({274, 347}, {800, 345});
        const auto light_of_jump = [&] {
            return is_steam_version ? light_of(drawn, 760, 332, 80, 24) : light_of(drawn, 220, 341, 44, 14);
        };
        const auto light_of_forward = [&] {
            return is_steam_version ? light_of(drawn, 664, 152, 80, 24) : light_of(drawn, 172, 165, 44, 14);
        };
        // Below the title of Steam, and the last line of 1.5C.
        const auto note_light = [&] {
            return is_steam_version ? light_of(drawn, 500, 96, 280, 22) : light_of(drawn, 280, 568, 250, 14);
        };
        const auto press = [&](SDL_Scancode scancode, bool repeat = false) {
            return ui.bind_pressed_key(key(scancode, true, repeat));
        };
        click(keys_button);
        CHECK(!pass());
        CHECK(!press(SDL_SCANCODE_X));
        const int jump_before = light_of_jump();
        const int forward_before = light_of_forward();
        const int note_before = note_light();
        ui.sounds().take();
        for (const auto aborts : {SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_PAUSE}) {
            click(key_of_jump);
            CHECK(ui.sounds().take() == std::vector<std::int32_t>{23});
            CHECK(press(aborts));
            CHECK(!press(aborts));
        }
        CHECK(!pass());
        CHECK(light_of_jump() == jump_before);

        click(key_of_jump);
        CHECK(press(SDL_SCANCODE_PRINTSCREEN));
        CHECK(press(SDL_SCANCODE_W, true));
        CHECK(!ui.bind_pressed_key(key(SDL_SCANCODE_W, false)));
        CHECK(!pass());
        CHECK(press(SDL_SCANCODE_W));
        CHECK(!press(SDL_SCANCODE_W));
        CHECK(pass());
        CHECK(settings.keys["jump"] == Keys{"Space", "W"});
        CHECK(settings.keys["forward"] == Keys{"Up"});
        CHECK(light_of_jump() != jump_before);
        CHECK(light_of_forward() != forward_before);
        CHECK(note_light() != note_before);
        CHECK(!pass());

        // The menu keeps its last key.
        click(key_of_jump);
        CHECK(!pass());
        CHECK(note_light() == note_before);
        CHECK(press(SDL_SCANCODE_ESCAPE));
        CHECK(!press(SDL_SCANCODE_ESCAPE));
        CHECK(!pass());
        CHECK(settings.keys["menu"] == Keys{"Escape"});
        CHECK(note_light() != note_before);

        // With another one it can lose Escape, which leads back all the same.
        click(at({773, 237}, {800, 735}));
        CHECK(press(SDL_SCANCODE_N));
        CHECK(pass());
        CHECK(settings.keys["menu"] == Keys{"Escape", "N"});
        click(key_of_jump);
        CHECK(press(SDL_SCANCODE_ESCAPE));
        CHECK(pass());
        CHECK(settings.keys["jump"] == Keys{"Space", "Escape"});
        CHECK(settings.keys["menu"] == Keys{"N"});
        CHECK(!shows_window(main_menu));
        escape();
        pass();
        CHECK(shows_window(main_menu));

        // The page of the keys was open last.
        ui.open_options();
        if (is_steam_version) {
            SDL_Event turn{};
            turn.type = SDL_EVENT_MOUSE_WHEEL;
            turn.wheel.windowID = SDL_GetWindowID(window.get());
            turn.wheel.integer_y = -2;
            ui.handle(turn, *play);
            click(key_of_jump);
            CHECK(press(SDL_SCANCODE_X));
            CHECK(pass());
            CHECK(settings.keys["attack"] == Keys{"Keypad 1", "X"});
        }
        click(at({400, 343}, {640, 944}));
        CHECK(pass());
        CHECK(settings.keys == default_keys(is_steam_version));
        CHECK(settings.options == expected);
        click(at({400, 313}, {640, 894}));
        pass();

        click(more_button);
        pass();
        CHECK(shows_window(plain_window));
        escape();
        pass();
        CHECK(!shows_window(plain_window));
        CHECK(!shows_window(main_menu));
        click(exit_button);
        pass();
        CHECK(shows_window(main_menu));

        // A thumb that is held as the page closes is let go.
        ui.open_options();
        send(SDL_EVENT_MOUSE_BUTTON_DOWN, at({624, 440}, {1206, 310}));
        send(SDL_EVENT_MOUSE_MOTION, at({600, 440}, {1100, 310}));
        CHECK(ui.is_dragging_slider());
        escape();
        CHECK(!ui.is_dragging_slider());
        CHECK(pass());
        CHECK(shows_window(main_menu));
        ui.open_options();
        CHECK(!ui.is_dragging_slider());

        ui.set_skins(game, {.skin = data::UiSkin::Plain, .parts = {}});
        pass();
        CHECK(shows_window(main_menu));
        ui.open_options();
        pass();
        CHECK(shows_window(plain_window));
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the program goes from the main menu into a game and back, by quitting and at the end of "
                  "the game, and the windows keep nothing of the game before") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const auto window = hidden_window(800, 600);
        const LoadedGame game(root);
        const bool is_steam_version = game.install.is_steam_version();
        render::OffscreenTarget target(*graphics, {800, 600});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        Ui ui(game, *graphics, target.render_pass(), {.skin = data::UiSkin::Plain, .parts = {}});
        const TemporaryDirectory folder;
        ui.keep_saves_in(folder.path, [](const std::string& message) { FAIL_CHECK(message); });
        int begun = 0;
        ui.set_on_new_game([&] {
            CHECK(ui.is_in_menu());
            ++begun;
        });

        // Like a frame of the program.
        const auto pass = [&] {
            if (!ui.is_play_stopped()) {
                play->set_behind_page(ui.is_page_open());
                play->advance(frame, {});
            }
            ui.advance(frame, *play);
            overlay.begin_frame();
            ui.show(*play);
            ImGui::Render();
        };
        const auto press = [&](const char* title, const std::string& button) {
            CAPTURE(title);
            CAPTURE(button);
            pass();
            auto* shown = ImGui::FindWindowByName(title);
            REQUIRE(shown != nullptr);
            REQUIRE(shown->Active);
            ImGui::ActivateItemByID(shown->GetID(button.c_str()));
            pass();
            pass();
        };
        const auto* main_menu = "Dungeon Lords";
        const auto* new_character = "A new character";
        const auto* saved_games = "Saved games";
        constexpr auto yes_string = ui::SteamMessageBox::yes_string;
        const auto strings = formats::StringTable::parse(game.install.read("D6STRING.DAT"));
        const auto* yes = strings.find(yes_string);
        const auto quit_to_menu = [&] {
            ui.open_menu(*play);
            CHECK(!ui.is_in_menu());
            press(saved_games, "Main menu");
            press("###message box", yes != nullptr ? formats::utf8_of(*yes) : "#" + std::to_string(yes_string));
            ui.advance(0.6F, *play);
            pass();
        };
        const auto escape = [&] { return press_in(ui, SDL_SCANCODE_ESCAPE, *play); };
        const auto begin = [&] {
            press(new_character, "Play");
            // The help, which a new game of the Collector's Edition begins with.
            CHECK(ui.is_open() != is_steam_version);
            if (!is_steam_version) {
                CHECK(escape());
            }
        };

        ui.open_main_menu();
        CHECK(ui.is_in_menu());
        CHECK(ui.is_open());
        CHECK(ui.is_page_open());
        CHECK(ui.is_play_stopped());
        CHECK(ui.cursor_place(*play, {1280, 1024}).has_value() == is_steam_version);
        CHECK(escape());
        CHECK(press_in(ui, SDL_SCANCODE_I, *play));
        CHECK(ui.is_in_menu());

        // The films come once nobody has clicked for a while.
        const float patience = is_steam_version ? 60.0F : 52.0F;
        ui.advance(patience - 1.0F, *play);
        SDL_Event click{};
        click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        ui.handle(click, *play);
        ui.advance(patience - 1.0F, *play);
        CHECK(ui.take_films().films.empty());
        ui.advance(2.0F, *play);
        const auto idle = ui.take_films();
        CHECK(idle.films == std::vector{Film::Credits, Film::Intro, Film::Story});
        CHECK(idle.escape_ends_all);
        CHECK(film_files(game, idle.films).size() == 3);
        ui.advance(2.0F, *play);
        CHECK(ui.take_films().films.empty());

        press(main_menu, "Options");
        overlay.begin_frame();
        ui.show_settings(data::Settings(), window.get());
        ImGui::Render();
        CHECK(ImGui::FindWindowByName("Settings (settings.json)")->Active);
        CHECK(escape());
        CHECK(ui.is_in_menu());
        press(main_menu, "New Game");
        press(new_character, "Main menu");
        press(main_menu, "Load Game");
        CHECK(ui.is_in_menu());
        CHECK(ImGui::FindWindowByName(saved_games)->Active);
        CHECK(escape());
        CHECK(begun == 0);

        press(main_menu, "New Game");
        begin();
        CHECK(begun == 1);
        CHECK(!ui.is_in_menu());
        CHECK(!ui.is_open());
        CHECK(!ui.is_play_stopped());
        const int windows_at_start = ImGui::GetIO().MetricsRenderWindows;

        auto later = play->save();
        later.day = 3;
        play->load(later);
        ui.close_window();
        pass();
        // In Steam with a notice, which is still there when the player quits.
        ui.save_quickly(*play);
        const auto slot = data::SaveSlot{play->character().id};
        REQUIRE(data::has_save(folder.path, slot));
        if (is_steam_version) {
            press_in(ui, SDL_SCANCODE_I, *play);
            pass();
        }

        quit_to_menu();
        CHECK(ui.is_in_menu());
        CHECK(!ui.quits());
        CHECK(data::has_save(folder.path, {slot.character_id, data::SaveSlot::Kind::Autosave}) == is_steam_version);

        press(main_menu, "New Game");
        begin();
        CHECK(begun == 2);
        CHECK(!ui.is_open());
        CHECK(play->day() == 1);
        CHECK(play->character().id.empty());
        CHECK(ImGui::GetIO().MetricsRenderWindows == windows_at_start);

        quit_to_menu();
        press(main_menu, "Load Game");
        CHECK(ui.is_in_menu());
        auto saved = data::Save::parse(formats::read_file(data::save_file(folder.path, slot)));
        play->load(saved);
        ui.close_window();
        CHECK(!ui.is_open());
        CHECK(play->day() == 3);
        pass();

        // An event of this segment ends the game.
        constexpr std::size_t last_segment = 14;
        constexpr std::int32_t farewell = 6;
        saved.segment = last_segment;
        saved.level = 1;
        saved.flags.push_back({last_segment, farewell, 1});
        saved.players.front().position =
            game.levels.load(assets::LevelPlace{last_segment, 1}).navigation.nodes.front().position *
            level::world_units_per_level_unit;
        play->load(saved);
        for (int i = 0; i < 180 && !ui.is_in_menu(); ++i) {
            pass();
        }
        CHECK(play->is_over());
        CHECK(ui.is_in_menu());
        const auto end = ui.take_films();
        CHECK(end.films == std::vector{Film::End, Film::Credits});
        CHECK(!end.escape_ends_all);
        CHECK(film_files(game, end.films).size() == 2);
        press(main_menu, "New Game");
        begin();
        CHECK(begun == 3);
        CHECK(!ui.is_in_menu());
        CHECK(play->level() == nullptr);

        ui.open_main_menu();
        CHECK(!ui.quits());
        press(main_menu, "Exit");
        CHECK(ui.quits());
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the main menu of either version leads by clicks to a new character, the saved games, the "
                  "options and the end of the program, and begins anew each time the player is back") {
    struct MenuOf {
        data::UiSkin skin;
        // The middles of the buttons, from the top of a screen of 1280 by 1024.
        std::vector<float> to_new_game;
        std::vector<float> to_saved_games;
        float options;
        float exit;
        float multiplayer;
        std::vector<std::int32_t> opening_sounds;
    };
    const MenuOf steam{data::UiSkin::Steam, {356}, {412}, 524, 636, 468, {}};
    const MenuOf collectors{data::UiSkin::Collectors, {448, 448}, {448, 528}, 608, 688, 528, {400, 401, 414}};
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const auto window = hidden_window(1280, 1024);
        const LoadedGame game(root);
        render::OffscreenTarget target(*graphics, {1280, 1024});
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        const auto menus = game.install.is_steam_version() ? std::vector{steam, collectors} : std::vector{collectors};
        for (const auto& menu : menus) {
            CAPTURE(name_of(menu.skin));
            Ui ui(game, *graphics, target.render_pass(),
                  {.skin = data::UiSkin::Plain, .parts = {{data::UiRole::MainMenu, menu.skin}}});
            const auto pass = [&](float seconds) {
                ui.advance(seconds, *play);
                overlay.begin_frame();
                ui.show(*play);
                ImGui::Render();
                return target.render(
                    [&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                    {0.0F, 0.0F, 0.0F, 1.0F});
            };
            // Longer than any animation of a menu.
            const auto wait = [&] { return pass(3.0F); };
            const auto click = [&](float down) {
                SDL_Event event{};
                event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = true;
                event.button.x = 640;
                event.button.y = down;
                CHECK(ui.handle(event, *play));
                wait();
            };
            const auto come_back = [&] {
                CHECK(ui.handle(key(SDL_SCANCODE_ESCAPE, true), *play));
                pass(frame);
                ui.sounds().take();
                wait();
                CHECK(ui.is_in_menu());
                CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
                CHECK(ui.sounds().take() == menu.opening_sounds);
            };
            const auto is_open = [](const char* title) {
                const auto* shown = ImGui::FindWindowByName(title);
                return shown != nullptr && shown->Active;
            };

            ui.open_main_menu();
            const auto opened = wait();
            CHECK(ui.sounds().take() == menu.opening_sounds);
            CHECK(light_of(opened, 560, static_cast<std::size_t>(menu.exit) - 20, 160, 40) > 0);
            click(menu.multiplayer);
            CHECK(ui.sounds().take().empty());
            if (menu.skin == data::UiSkin::Steam) {
                constexpr float tutorial = 580;
                click(tutorial);
                CHECK(ui.take_films().films == std::vector{Film::Tutorial});
                CHECK(ui.is_in_menu());
            }
            CHECK(film_files(game, {Film::Tutorial}).size() == (game.install.is_steam_version() ? 1 : 0));
            CHECK(film_files(game, {Film::PublisherLogo, Film::DeveloperLogo, Film::Intro}).size() == 3);

            std::ranges::for_each(menu.to_new_game, click);
            CHECK(is_open("A new character"));
            come_back();
            std::ranges::for_each(menu.to_saved_games, click);
            CHECK(is_open("Saved games"));
            come_back();
            click(menu.options);
            come_back();
            CHECK(!ui.quits());
            click(menu.exit);
            CHECK(ui.quits());
        }
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: in the play scene of the Collector's Edition the player makes a hero step by step with the mouse "
          "and starts the game with it, and the hero is there for the next game") {
    for (const auto& root : install_dirs<CollectorsEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        const auto window = hidden_window(800, 600);
        const LoadedGame game(root);
        // As large as the layout of the screen.
        render::OffscreenTarget target(*graphics, {800, 600}, VK_FORMAT_B8G8R8A8_UNORM);
        const auto play = std::make_unique<Play>(*graphics, target.render_pass(), game, quiet());
        platform::Overlay overlay(window.get(), *graphics, target.render_pass());
        Ui ui(game, *graphics, target.render_pass(), {}, VK_FORMAT_B8G8R8A8_UNORM);
        const TemporaryDirectory folder;
        ui.keep_saves_in(folder.path, [](const std::string& message) { FAIL_CHECK(message); });

        const auto drawn = [&] {
            overlay.begin_frame();
            ui.advance(frame, *play);
            ui.show(*play);
            ImGui::Render();
            ui.prepare(*play, target.extent());
            return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { ui.draw(commands, extent, *play); },
                                 {0.0F, 0.0F, 0.0F, 1.0F});
        };
        struct At {
            float x = 0;
            float y = 0;
        };
        const auto press = [&](At at) {
            for (const bool is_down : {true, false}) {
                SDL_Event event{};
                event.type = is_down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
                event.button.windowID = SDL_GetWindowID(window.get());
                event.button.button = SDL_BUTTON_LEFT;
                event.button.down = is_down;
                event.button.x = at.x;
                event.button.y = at.y;
                overlay.handle(event);
                ui.handle(event, *play);
            }
            drawn();
        };
        const auto hero_light = [&] { return light_of(drawn(), 215, 60, 158, 300); };
        const auto arrow_light = [&] { return light_of(drawn(), 216, 383, 16, 15); };
        constexpr At first_button{100.0F, 560.0F};
        constexpr At second_button{300.0F, 560.0F};
        constexpr At third_button{490.0F, 560.0F};
        constexpr At cross{775.0F, 35.0F};
        constexpr At strength{100.0F, 120.0F};
        constexpr At first_skill{430.0F, 160.0F};
        const auto previous = [](int row) { return At{224.0F, 390.0F + 23.0F * static_cast<float>(row)}; };
        const auto next = [](int row) { return At{366.0F, 390.0F + 23.0F * static_cast<float>(row)}; };
        const auto heraldry = [](int place) { return At{236.0F + 31.0F * static_cast<float>(place), 400.0F}; };
        const std::vector<std::int32_t> one_sound{27};

        const auto close_help = [&] {
            CHECK(!ui.is_in_menu());
            CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        };

        ui.create_character();
        const int without_arrow = arrow_light();
        CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
        CHECK(ui.is_in_menu());
        CHECK(ui.is_play_stopped());
        press(next(0));
        CHECK(ui.sounds().take().empty());
        press(first_button);
        CHECK(arrow_light() != without_arrow);
        press(cross);
        CHECK(ui.is_in_menu());
        CHECK(ui.sounds().take() == std::vector<std::int32_t>{400});

        ui.create_character();
        drawn();
        press(first_button);
        const int human_light = hero_light();
        press(next(2));
        CHECK(ui.sounds().take() == one_sound);
        for (int i = 0; i < 4; ++i) {
            press(next(0));
        }
        press(previous(0));
        CHECK(hero_light() != human_light);
        // Another race is left-handed again, so that one press gives the right hand.
        press(next(2));
        press(next(3));
        press(previous(1));
        ui.sounds().take();
        press(strength);
        CHECK(ui.sounds().take().empty());

        press(second_button);
        press(strength);
        press(strength);
        press(first_skill);
        CHECK(ui.sounds().take() == std::vector<std::int32_t>{27, 27, 27});
        // That gives the points back.
        press(first_button);
        press(second_button);
        press(strength);
        press(first_skill);
        press(second_button);
        CHECK(!ui.is_typing_name());
        press(heraldry(3));
        CHECK(ui.is_typing_name());
        // A hero has to have a name.
        press(second_button);
        press(first_button);
        CHECK(press_in(ui, SDL_SCANCODE_RETURN, *play));
        CHECK(ui.is_typing_name());
        SDL_Event typed{};
        typed.type = SDL_EVENT_TEXT_INPUT;
        typed.text.text = "Durin";
        CHECK(ui.handle(typed, *play));
        press(first_button);
        CHECK(!ui.is_typing_name());
        press(heraldry(2));
        CHECK(ui.is_typing_name());
        CHECK(press_in(ui, SDL_SCANCODE_ESCAPE, *play));
        CHECK(!ui.is_typing_name());
        CHECK(ui.is_in_menu());
        press(second_button);
        close_help();
        CHECK(!ui.is_open());
        CHECK(!ui.is_play_stopped());

        const auto made = play->character();
        const auto& rules = game.tables.character_rules;
        std::minstd_rand unused;
        auto expected = rules::new_character(rules, game.tables.items, false, {"Durin", 2, false, 4}, unused);
        const auto strength_before = expected.attributes[0];
        const rules::Growth growth(false, rules);
        CHECK(growth.raise(expected, data::Strength));
        const auto skill = std::ranges::find_if(rules.skill_order, [&](std::uint8_t number) {
            return rules.skills[number].group == data::SkillGroup::Weapons && growth.may_have(expected, number);
        });
        REQUIRE(skill != rules.skill_order.end());
        CHECK(growth.raise_skill(expected, *skill));
        CHECK(made.name == "Durin");
        CHECK(made.race == 2);
        CHECK(made.classes.front() == 4);
        CHECK(made.heraldries == 4);
        CHECK(made.is_right_handed);
        CHECK(made.look == data::Look{.skin = 1, .hair_style = 0, .hair_colour = 2});
        CHECK(made.attributes[0] == strength_before + 1);
        CHECK(made.attributes == expected.attributes);
        CHECK(made.skills == expected.skills);
        CHECK(made.points == expected.points);
        CHECK(made.hit_points == expected.hit_points);
        CHECK(made.carried.size() == expected.carried.size());

        // The screen opens with that hero, also after another game.
        play->begin_game(rules::Choice{.name = "Other"});
        ui.create_character();
        drawn();
        press(third_button);
        CHECK(ui.is_in_menu());
        ui.create_character();
        drawn();
        CHECK(ImGui::GetIO().MetricsRenderWindows == 0);
        press(first_button);
        close_help();
        CHECK(!ui.is_open());
        CHECK(play->character().name == "Durin");
        CHECK(play->character().skills == made.skills);
        CHECK(graphics->validation_messages() == 0);
    }
}

TEST_CASE("game data: in the play scene of Steam the player makes a hero with the mouse and starts the game with it, "
          "and EXIT leads to the main menu") {
    for (const auto& root : install_dirs<SteamEdition>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        const platform::Sdl sdl;
        SteamScreen screen(*graphics, root);
        auto& ui = screen.ui;
        const auto& play = screen.play;
        using At = SteamScreen::At;
        const auto press = [&](At at) {
            screen.put(SteamScreen::Button::Left, true, at);
            ui.prepare(*play, screen.target.extent());
            CHECK(screen.shown() == 0);
        };
        const auto hero_light = [&] { return screen.light_in(600.0F, 200.0F, 1100.0F, 770.0F); };
        const auto description_light = [&] { return screen.light_in(1000.0F, 790.0F, 1250.0F, 910.0F); };
        constexpr At exit{1180.0F, 974.0F};
        constexpr At done{100.0F, 974.0F};
        constexpr At start{990.0F, 974.0F};
        constexpr At mage{194.0F, 139.0F};
        constexpr At dwarf{400.0F, 490.0F};

        ui.create_character();
        ui.prepare(*play, screen.target.extent());
        CHECK(screen.shown() == 0);
        CHECK(ui.is_in_menu());
        CHECK(ui.is_play_stopped());
        const int without_description = description_light();
        press(mage);
        CHECK(description_light() != without_description);
        const int human_light = hero_light();
        press(dwarf);
        CHECK(hero_light() != human_light);

        press(exit);
        CHECK(ui.is_in_menu());
        CHECK(ui.is_play_stopped());
        ui.create_character();
        CHECK(screen.shown() == 0);
        press(mage);
        press(dwarf);

        const At up{324.0F, 243.0F};
        const At down{260.0F, 243.0F};
        press(up);
        press(up);
        press(down);
        press({160.0F + 3.0F * 34.0F + 17.0F, 387.0F});
        press({413.0F, 673.0F});
        press({413.0F, 691.0F});
        CHECK(!ui.is_typing_name());
        press(done);
        CHECK(ui.is_typing_name());
        // A hero has to have a name.
        CHECK(screen.press_key(SDL_SCANCODE_RETURN));
        CHECK(ui.is_typing_name());
        SDL_Event typed{};
        typed.type = SDL_EVENT_TEXT_INPUT;
        typed.text.text = "Durin";
        CHECK(ui.handle(typed, *play));
        CHECK(screen.press_key(SDL_SCANCODE_ESCAPE));
        CHECK(!ui.is_typing_name());
        CHECK(ui.is_in_menu());
        press(mage);
        press(start);
        CHECK(!ui.is_open());
        CHECK(!ui.is_play_stopped());

        const auto& hero = play->character();
        const auto& dwarfs = screen.game.tables.character_rules.races[2];
        CHECK(hero.name == "Durin");
        CHECK(hero.race == 2);
        CHECK(hero.classes.front() == 2);
        CHECK(hero.heraldries == 8);
        CHECK(hero.is_right_handed);
        CHECK(hero.look == data::Look{.skin = 1, .hair_style = 0, .hair_colour = 2});
        CHECK(hero.attributes[0] == dwarfs.attributes[0] + 1);
        CHECK(hero.attribute_points >= 5);
        CHECK(hero.attribute_points < 18);

    }
}
