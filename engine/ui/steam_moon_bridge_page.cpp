#include "engine/ui/steam_moon_bridge_page.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

#include <algorithm>
#include <string_view>

namespace odl::ui {

namespace {

using Action = SteamMoonBridgePage::Action;
using Press = SteamMoonBridgePage::Press;

// In pixels of Steam's layout from the top left corner of the panel, and the pieces in texels of the texture.
constexpr float panel_left = 450.0F;
constexpr float panel_top = 296.0F;
constexpr Rect panel{0.0F, 0.0F, 380.0F, 433.0F};
constexpr float title_x = 184.0F;
constexpr float title_line = 46.0F;
constexpr float name_x = 188.0F;
constexpr float name_line = 156.0F;
constexpr float listed_row_x = 132.0F;
constexpr float listed_row_y = 82.0F;
constexpr float listed_step = 39.0F;
constexpr Rect picked_frame{411.0F, 226.0F, 56.0F, 56.0F};
constexpr float picked_row_x = 107.0F;
constexpr float picked_row_y = 179.0F;
constexpr float rune_inset = 8.0F;
constexpr float dial_x = 51.0F;
constexpr float dial_y = 251.0F;
constexpr std::size_t dial_columns = 3;
constexpr float square_step = 54.0F;
constexpr float rune_size = 38.0F;
// Of the texture of the highlights, around a rune of the dial.
constexpr Rect lit_square{90.0F, 63.0F, 50.0F, 50.0F};
constexpr float lit_square_margin = 6.0F;
constexpr Rect previous_arrow{60.0F, 134.0F, 44.0F, 32.0F};
constexpr Rect next_arrow{273.0F, 134.0F, 44.0F, 32.0F};
// The row of the texture that has each lit arrow, straight below the arrow of the panel.
constexpr float lit_arrow_top = 457.0F;
constexpr Rect lit_button{621.0F, 161.0F, 112.0F, 26.0F};
constexpr Rect first_button{225.0F, 288.0F, 112.0F, 26.0F};
constexpr float button_step = 26.0F;
constexpr float word_x = 278.0F;
constexpr float first_word_line = 304.0F;
constexpr Rect lit_cross{411.0F, 189.0F, 17.0F, 17.0F};
constexpr Rect cross{324.0F, 32.0F, 17.0F, 17.0F};
constexpr std::array<Action, SteamMoonBridgePage::button_count> buttons{Action::Activate, Action::Clear,
                                                                        Action::Leave};

// The runes are in two rows of the texture: on violet for a picked rune, on black for any other.
constexpr Rect rune_source(std::size_t rune, bool is_picked) {
    return {412.0F + 40.0F * static_cast<float>(rune), is_picked ? 28.0F : 68.0F, rune_size, rune_size};
}

constexpr Rect dial_place(std::size_t rune) {
    return {dial_x + square_step * static_cast<float>(rune % dial_columns),
            dial_y + square_step * static_cast<float>(rune / dial_columns), rune_size, rune_size};
}

constexpr Rect button_place(std::size_t button) {
    return {first_button.x, first_button.y + button_step * static_cast<float>(button), first_button.width,
            first_button.height};
}

bool is_picked(const SteamMoonBridgePage::State& state, std::uint8_t rune) {
    return std::ranges::find(state.picked, rune) != state.picked.end();
}

} // namespace

// Steam `00506c90` gives the page its places to press in this order as it draws (`004b5930`), and the first one that
// has the pointer answers.
std::optional<SteamMoonBridgePage::Press> SteamMoonBridgePage::pressed(const State& state, float x, float y,
                                                                       float screen_width, float screen_height) {
    if (state.is_departing) {
        return std::nullopt;
    }
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across - panel_left;
    const float down = y / layout.down - panel_top;
    for (std::uint8_t rune = 0; rune < rune_count; ++rune) {
        if (state.known[rune] && !is_picked(state, rune) && contains(dial_place(rune), across, down)) {
            return Press{Action::Pick, rune};
        }
    }
    if (contains(previous_arrow, across, down)) {
        return Press{Action::Previous};
    }
    if (contains(next_arrow, across, down)) {
        return Press{Action::Next};
    }
    for (std::size_t i = 0; i < button_count; ++i) {
        const bool answers = buttons[i] != Action::Activate || state.picked.size() == bridge_runes;
        if (answers && contains(button_place(i), across, down)) {
            return Press{buttons[i]};
        }
    }
    return contains(cross, across, down) ? std::optional(Press{Action::Close}) : std::nullopt;
}

void SteamMoonBridgePage::add(std::vector<Sprite>& sprites, const State& state, float x, float y, float screen_width,
                              float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    const auto put = [&](const Texture& from, const Rect& source, float across, float down) {
        canvas.put(from.number, source, panel_left + across, panel_top + down);
    };
    const auto centred = [&](const Font& font, std::string_view text, float middle, float line) {
        canvas.write_centred(font, text, panel_left + middle, panel_top + line);
    };
    const auto lit = pressed(state, x, y, screen_width, screen_height);
    const auto light_arrow = [&](Action action, const Rect& arrow) {
        if (lit == Press{action}) {
            put(texture, {arrow.x, lit_arrow_top, arrow.width, arrow.height}, arrow.x, arrow.y);
        }
    };
    // Steam `004a2210`: a capital at the start of each word.
    const auto& worded = PlayerFrame::shown_name;

    put(texture, panel, 0.0F, 0.0F);
    centred(title_font, worded(title), title_x, title_line);
    centred(name_font, worded(state.listed.name), name_x, name_line);
    for (std::size_t i = 0; i < bridge_runes; ++i) {
        if (state.listed.runes[i] < rune_count) {
            put(texture, rune_source(state.listed.runes[i], false), listed_row_x + listed_step * static_cast<float>(i),
                listed_row_y);
        }
    }
    for (std::size_t i = 0; i < state.picked.size(); ++i) {
        const float across = picked_row_x + square_step * static_cast<float>(i);
        put(texture, picked_frame, across, picked_row_y);
        if (state.picked[i] < rune_count) {
            put(texture, rune_source(state.picked[i], true), across + rune_inset, picked_row_y + rune_inset);
        }
    }
    for (std::uint8_t rune = 0; rune < rune_count; ++rune) {
        if (!state.known[rune]) {
            continue;
        }
        const auto place = dial_place(rune);
        const bool picked = is_picked(state, rune);
        put(texture, rune_source(rune, picked), place.x, place.y);
        if (picked || lit == Press{Action::Pick, rune}) {
            put(highlight, lit_square, place.x - lit_square_margin, place.y - lit_square_margin);
        }
    }
    light_arrow(Action::Previous, previous_arrow);
    light_arrow(Action::Next, next_arrow);
    for (std::size_t i = 0; i < button_count; ++i) {
        const bool is_lit = lit == Press{buttons[i]};
        const auto place = button_place(i);
        if (is_lit) {
            put(texture, lit_button, place.x, place.y);
        }
        const bool is_refused = buttons[i] == Action::Activate && state.picked.size() != bridge_runes;
        centred(is_lit ? lit_word_font : is_refused ? refused_word_font : word_font, in_capitals(button_words[i]),
                word_x, first_word_line + button_step * static_cast<float>(i));
    }
    if (lit == Press{Action::Close}) {
        put(texture, lit_cross, cross.x, cross.y);
    }
}

} // namespace odl::ui
