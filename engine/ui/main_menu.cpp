#include "engine/ui/main_menu.h"

#include "engine/ui/collectors_canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <span>
#include <utility>

namespace odl::ui {

namespace {

using enum MainMenuEntry;
using State = MainMenu::State;
using Stage = State::Stage;

constexpr float layout_width = 800.0F;
constexpr std::size_t portcullis_frames = MainMenu::frame_counts[MainMenu::Portcullis];
constexpr std::size_t fire_frames = MainMenu::frame_counts[MainMenu::LeftFire];
constexpr std::size_t bar_frames = MainMenu::frame_counts[MainMenu::FirstBar];
constexpr float seconds_per_portcullis_frame = 0.062F;
constexpr float seconds_per_fire_frame = 0.05F;
constexpr float seconds_per_bar_frame = 0.041F;
constexpr float seconds_to_exit = 0.5F;

struct Point {
    float x;
    float y;
};
constexpr std::array<Point, MainMenu::animation_count> places{
    {{300.0F, 190.0F}, {62.0F, 433.0F}, {628.0F, 433.0F}, {300.0F, 247.0F}, {300.0F, 293.0F}, {300.0F, 339.0F},
     {300.0F, 388.0F}}};
// The game has its version at 2, 572, where a longer line runs over the logo of the publisher.
constexpr Point version_place{2.0F, 548.0F};
constexpr float first_bar_x = places[MainMenu::FirstBar].x;
// Where a bar can be clicked.
constexpr float click_x = 351.0F;
constexpr std::array<float, MainMenu::bar_count> click_tops{254.0F, 301.0F, 349.0F, 399.0F};
constexpr float click_width = 104.0F;
constexpr float click_height = 26.0F;
constexpr float word_drop = 7.0F;
// The middle of a word from the left edge of its bar, by frame from `first_frame_with_a_word` on. Bars 1 and 3 come
// from the left post, bars 2 and 4 from the right one.
constexpr std::size_t first_frame_with_a_word = 2;
using WordPath = std::array<float, bar_frames - first_frame_with_a_word>;
constexpr WordPath from_the_left{-20.0F, 6.0F,  33.0F, 59.0F, 81.0F,  96.0F, 101.0F,
                                 100.0F, 99.0F, 98.0F, 99.0F, 100.0F, 101.0F};
constexpr WordPath from_the_right{224.0F, 198.0F, 170.0F, 144.0F, 122.0F, 107.0F, 101.0F,
                                  102.0F, 103.0F, 104.0F, 103.0F, 102.0F, 101.0F};
// The edge of the post that a bar comes from. It hides the part of a word that is behind it.
constexpr std::array<float, MainMenu::bar_count> post_edges{324.0F, 484.0F, 321.0F, 488.0F};
constexpr Colour black{0.0F, 0.0F, 0.0F, 1.0F};
constexpr Colour grey_word{0.35F, 0.35F, 0.35F, 1.0F};

// Empty for an entry that leads out of the menu.
std::span<const MainMenuEntry> entries_of(MainMenuEntry list) {
    static constexpr std::array main{Singleplayer, Multiplayer, Options, Exit};
    static constexpr std::array one_player{NewGame, LoadGame, MainList};
    static constexpr std::array more_players{Lan, Internet, MainList};
    static constexpr std::array internet{DirectIp, GameSpy, MainList};
    switch (list) {
    case MainList: return main;
    case Singleplayer: return one_player;
    case Multiplayer: return more_players;
    case Internet: return internet;
    default: return {};
    }
}

float length_of(Stage stage) {
    switch (stage) {
    case Stage::PortcullisFalls:
    case Stage::PortcullisRises: return static_cast<float>(portcullis_frames) * seconds_per_portcullis_frame;
    case Stage::BarsComeOut:
    case Stage::BarsGoIn: return static_cast<float>(bar_frames) * seconds_per_bar_frame;
    case Stage::Exits: return seconds_to_exit;
    case Stage::WaitsForAClick:
    case Stage::Closed: break;
    }
    return std::numeric_limits<float>::infinity();
}

std::size_t frame_at(float seconds, float seconds_per_frame, std::size_t count) {
    return std::min(static_cast<std::size_t>(seconds / seconds_per_frame), count - 1);
}

std::optional<std::size_t> portcullis_frame(const State& state) {
    const auto moved = frame_at(state.seconds_in_stage, seconds_per_portcullis_frame, portcullis_frames);
    switch (state.stage) {
    case Stage::PortcullisFalls: return moved;
    case Stage::PortcullisRises: return portcullis_frames - 1 - moved;
    case Stage::Closed: return std::nullopt;
    default: return portcullis_frames - 1;
    }
}

std::optional<std::size_t> bar_frame(const State& state) {
    const auto moved = frame_at(state.seconds_in_stage, seconds_per_bar_frame, bar_frames);
    switch (state.stage) {
    case Stage::BarsComeOut: return moved;
    case Stage::BarsGoIn: return bar_frames - 1 - moved;
    case Stage::WaitsForAClick:
    case Stage::Exits: return bar_frames - 1;
    default: return std::nullopt;
    }
}

// The layout of 800 by 600 in the middle of a screen that has room for all of it.
struct Placement {
    CollectorsLayout layout;
    // In pixels of the layout.
    float left;
    float top;

    Placement(float screen_width, float screen_height)
        : layout(screen_width, std::min(screen_height, screen_width * CollectorsLayout::height / layout_width)),
          left(std::floor((screen_width - layout_width * layout.scale) / 2.0F) / layout.scale),
          top(std::floor((screen_height - CollectorsLayout::height * layout.scale) / 2.0F) / layout.scale) {}
};

// Leaves of `sprites` what is between `left` and `right`, in pixels of the screen.
void cut_off(std::span<Sprite> sprites, float left, float right) {
    for (auto& sprite : sprites) {
        auto& [x, y, width, height] = sprite.target;
        const float texels_per_pixel = sprite.source.width / width;
        const float start = std::clamp(left, x, x + width);
        const float end = std::clamp(right, start, x + width);
        sprite.source.x += (start - x) * texels_per_pixel;
        sprite.source.width = (end - start) * texels_per_pixel;
        x = start;
        width = end - start;
    }
}

} // namespace

std::string MainMenu::frame_file(std::size_t animation, std::size_t frame) {
    struct Files {
        const char* name;
        std::size_t first;
    };
    static constexpr std::array<Files, animation_count> files{{{"GuiGATEAnim", 0},
                                                               {"GuiFireAnimA", 0},
                                                               {"GuiFireAnimB", 0},
                                                               {"GuiHBarA", 17},
                                                               {"GuiHBarB", 17},
                                                               {"GuiHBarC", 17},
                                                               {"GuiHBarD", 17}}};
    std::array<char, 48> path{};
    std::snprintf(path.data(), path.size(), "mainmenu/%s%04zu.bmp", files.at(animation).name,
                  files.at(animation).first + frame);
    return path.data();
}

void MainMenu::State::choose(MainMenuEntry entry) {
    if (stage == Stage::WaitsForAClick) {
        clicked = entry;
        stage = entry == Exit ? Stage::Exits : Stage::BarsGoIn;
        seconds_in_stage = 0;
        sounds.push_back(entry == Exit ? portcullis_stops : bars_go_in);
    }
}

void MainMenu::State::advance(float seconds) {
    seconds_of_fire = std::fmod(seconds_of_fire + seconds, static_cast<float>(fire_frames) * seconds_per_fire_frame);
    seconds_in_stage += seconds;
    for (float length = length_of(stage); seconds_in_stage >= length; length = length_of(stage)) {
        seconds_in_stage -= length;
        end_stage();
    }
}

void MainMenu::State::end_stage() {
    switch (stage) {
    case Stage::PortcullisFalls:
        stage = Stage::BarsComeOut;
        sounds.insert(sounds.end(), {portcullis_stops, bars_come_out});
        break;
    case Stage::BarsComeOut: stage = Stage::WaitsForAClick; break;
    case Stage::BarsGoIn:
        if (entries_of(*clicked).empty()) {
            stage = Stage::PortcullisRises;
            sounds.push_back(portcullis_moves);
        } else {
            list = *std::exchange(clicked, std::nullopt);
            stage = Stage::BarsComeOut;
            sounds.push_back(bars_come_out);
        }
        break;
    case Stage::PortcullisRises: sounds.push_back(portcullis_stops); [[fallthrough]];
    case Stage::Exits:
        stage = Stage::Closed;
        chosen = clicked;
        break;
    case Stage::WaitsForAClick:
    case Stage::Closed: break;
    }
}

std::optional<MainMenuEntry> MainMenu::pressed(const State& state, float x, float y, float screen_width,
                                               float screen_height) {
    if (state.stage != Stage::WaitsForAClick) {
        return std::nullopt;
    }
    const Placement placement(screen_width, screen_height);
    const float across = x / placement.layout.scale - placement.left;
    const float down = y / placement.layout.scale - placement.top;
    const auto entries = entries_of(state.list);
    for (std::size_t bar = 0; bar < entries.size(); ++bar) {
        if (contains({click_x, click_tops[bar], click_width, click_height}, across, down)) {
            return state.unavailable.contains(entries[bar]) ? std::nullopt : std::optional(entries[bar]);
        }
    }
    return std::nullopt;
}

void MainMenu::add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const {
    const Placement placement(screen_width, screen_height);
    const auto& [layout, left, top] = placement;
    const CollectorsCanvas canvas(sprites, layout);
    const auto put = [&](std::size_t animation, std::size_t frame) {
        canvas.put(animations[animation].at(frame), left + places[animation].x, top + places[animation].y);
    };

    sprites.push_back({.texture = white.number,
                       .source = {0.0F, 0.0F, 1.0F, 1.0F},
                       .target = {0.0F, 0.0F, screen_width, screen_height},
                       .colour = black});
    canvas.put(backdrop, left, top);
    if (const auto frame = portcullis_frame(state)) {
        put(Portcullis, *frame);
    }
    const auto fire_frame = frame_at(state.seconds_of_fire, seconds_per_fire_frame, fire_frames);
    put(LeftFire, fire_frame);
    put(RightFire, fire_frame);
    // The line reaches into the black part of the left fire.
    canvas.write(version_font, version, left + version_place.x, top + version_place.y);

    const auto frame = bar_frame(state);
    if (!frame) {
        return;
    }
    const auto entries = entries_of(state.list);
    for (std::size_t bar = 0; bar < bar_count; ++bar) {
        // A bar without an entry stays in.
        const std::size_t shown = bar < entries.size() ? *frame : 0;
        put(FirstBar + bar, shown);
        if (shown < first_frame_with_a_word) {
            continue;
        }
        const bool comes_from_the_left = bar % 2 == 0;
        const auto& path = comes_from_the_left ? from_the_left : from_the_right;
        const float middle = first_bar_x + path[shown - first_frame_with_a_word];
        const auto entry = entries[bar];
        const auto first = sprites.size();
        canvas.write_centred(word_font, words.at(entry), left + middle, top + click_tops[bar] + word_drop);
        const auto word = std::span(sprites).subspan(first);
        const float post = (left + post_edges[bar]) * layout.scale;
        cut_off(word, comes_from_the_left ? post : 0.0F, comes_from_the_left ? screen_width : post);
        if (state.unavailable.contains(entry)) {
            for (auto& glyph : word) {
                glyph.colour = grey_word;
            }
        }
    }
}

} // namespace odl::ui
