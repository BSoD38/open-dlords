#include "engine/ui/steam_main_menu.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

#include <span>

namespace odl::ui {

namespace {

using enum MainMenuEntry;

// The pieces in texels of the textures, and the places in pixels of Steam's layout.
constexpr Rect backdrop_piece{0.0F, 0.0F, SteamLayout::width, SteamLayout::height};
constexpr Rect panel{0.0F, 0.0F, 230.0F, 406.0F};
constexpr float panel_x = 526.0F;
constexpr float panel_y = 286.0F;
constexpr Rect first_button{557.0F, 330.0F, 169.0F, 52.0F};
constexpr float button_step = 56.0F;
constexpr float piece_x = 256.0F;
constexpr float lit_piece_x = 436.0F;
constexpr std::array piece_tops{43.0F, 100.0F, 156.0F, 212.0F, 268.0F, 324.0F};
constexpr float middle = 640.0F;
// From the upper edge of a button.
constexpr float word_drop = 28.0F;
constexpr float version_end = 1264.0F;
constexpr float version_line = 1016.0F;
constexpr Colour black{0.0F, 0.0F, 0.0F, 1.0F};
constexpr Colour white_word{1.0F, 1.0F, 1.0F, 1.0F};
constexpr Colour grey_word{0.45F, 0.45F, 0.45F, 1.0F};

// Empty for an entry that leads out of the menu.
std::span<const MainMenuEntry> entries_of(MainMenuEntry list) {
    static constexpr std::array main{NewGame, LoadGame, Multiplayer, Options, Tutorial, Exit};
    static constexpr std::array more_players{Lan, DirectIp, SteamLobby, MainList};
    switch (list) {
    case MainList: return main;
    case Multiplayer: return more_players;
    default: return {};
    }
}

Rect place_of_button(std::size_t button) {
    auto place = first_button;
    place.y += button_step * static_cast<float>(button);
    return place;
}

} // namespace

void SteamMainMenu::State::choose(MainMenuEntry entry) {
    if (entries_of(entry).empty()) {
        chosen = entry;
    } else {
        list = entry;
    }
}

std::optional<MainMenuEntry> SteamMainMenu::pressed(const State& state, float x, float y, float screen_width,
                                                    float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const auto entries = entries_of(state.list);
    for (std::size_t button = 0; button < entries.size(); ++button) {
        if (contains(place_of_button(button), (x - layout.margin) / layout.across, y / layout.down)) {
            return state.unavailable.contains(entries[button]) ? std::nullopt : std::optional(entries[button]);
        }
    }
    return std::nullopt;
}

void SteamMainMenu::add(std::vector<Sprite>& sprites, const State& state, std::optional<MainMenuEntry> lit,
                        float screen_width, float screen_height) const {
    const SteamLayout layout(screen_width, screen_height);
    const SteamCanvas canvas(sprites, layout);
    sprites.push_back({.texture = white.number,
                       .source = {0.0F, 0.0F, 1.0F, 1.0F},
                       .target = {0.0F, 0.0F, screen_width, screen_height},
                       .colour = black});
    canvas.put(backdrop.number, backdrop_piece, 0.0F, 0.0F);
    canvas.write_ending(version_font, version, version_end, version_line);
    canvas.put(texture.number, panel, panel_x, panel_y);
    const auto entries = entries_of(state.list);
    for (std::size_t button = 0; button < entries.size(); ++button) {
        const auto entry = entries[button];
        const auto place = place_of_button(button);
        const bool is_lit = lit == entry;
        canvas.put(texture.number,
                   {is_lit ? lit_piece_x : piece_x, piece_tops.at(button), place.width, place.height}, place.x,
                   place.y);
        const auto& font = is_lit ? lit_word_font : word_font;
        const auto word = PlayerFrame::shown_name(words.at(entry));
        canvas.write(font, word, middle - SteamCanvas::half_of(font, word), place.y + word_drop,
                     state.unavailable.contains(entry) ? grey_word : white_word);
    }
}

} // namespace odl::ui
