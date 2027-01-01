#include "engine/ui/steam_game_menu.h"

#include "engine/ui/steam_canvas.h"

#include <algorithm>
#include <cmath>
#include <span>

namespace odl::ui {

namespace {

using On = SteamGameMenu::Press::On;
using State = SteamGameMenu::State;

// The pieces in texels of the textures, and the places in pixels of Steam's layout.
constexpr Rect backdrop_piece{0.0F, 0.0F, SteamLayout::width, SteamLayout::height};
constexpr Rect panel{0.0F, 0.0F, 618.0F, 574.0F};
constexpr Rect preview_frame{16.0F, 672.0F, 538.0F, 180.0F};
constexpr Rect row_piece{21.0F, 933.0F, 423.0F, 56.0F};
constexpr Rect chosen_frame{16.0F, 857.0F, 538.0F, 66.0F};
constexpr Rect thumb{623.0F, 132.0F, 29.0F, 22.0F};
constexpr Rect lit_up{629.0F, 26.0F, 20.0F, 30.0F};
constexpr Rect lit_down{629.0F, 517.0F, 20.0F, 30.0F};
constexpr Rect tag_button{588.0F, 6.0F, 22.0F, 21.0F};
// The pieces of the four buttons, which are not evenly apart.
constexpr float button_piece_x = 256.0F;
constexpr float lit_button_piece_x = 436.0F;
constexpr std::array button_piece_tops{43.0F, 100.0F, 156.0F, 212.0F};

constexpr float panel_x = 331.0F;
constexpr float panel_y = 105.0F;
constexpr float middle = 615.0F;
constexpr float title_line = 75.0F;
constexpr float hint_line = 101.0F;
constexpr float frame_x = 347.0F;
constexpr float preview_y = 140.0F;
constexpr Rect picture_place{398.0F, 150.0F, 200.0F, 160.0F};
constexpr Rect tag_place{829.0F, 148.0F, tag_button.width, tag_button.height};
constexpr float preview_x = 621.0F;
constexpr float preview_line = 161.0F;
constexpr float preview_step = 18.0F;
constexpr float party_line = 222.0F;
constexpr Rect first_row{398.0F, 343.0F, 435.0F, row_piece.height};
constexpr float row_step = 60.0F;
constexpr float arrow_x = 909.0F;
constexpr float up_y = 131.0F;
constexpr float down_y = 622.0F;
constexpr float thumb_x = 904.0F;
constexpr float thumb_y = 163.0F;
// How far down the thumb goes.
constexpr float thumb_way = 439.0F;
constexpr Rect first_button{531.0F, 695.0F, 169.0F, 52.0F};
constexpr float button_step = 50.0F;

struct Button {
    On on;
    SteamGameMenu::Word word;
};
constexpr std::array buttons_in_play{
    Button{On::Save, SteamGameMenu::SaveGame}, Button{On::Load, SteamGameMenu::LoadGame},
    Button{On::Close, SteamGameMenu::Resume}, Button{On::Quit, SteamGameMenu::QuitGame}};
constexpr std::array buttons_to_load{Button{On::Close, SteamGameMenu::MainMenu}};

std::span<const Button> buttons_of(const State& state) {
    return state.in_play ? std::span<const Button>(buttons_in_play) : std::span<const Button>(buttons_to_load);
}

Rect place_of_button(std::size_t index) {
    auto place = first_button;
    place.y += button_step * static_cast<float>(index);
    return place;
}

// `line` is from 0, of the rows that show.
Rect place_of_row(std::size_t line) {
    auto place = first_row;
    place.y += row_step * static_cast<float>(line);
    return place;
}

std::size_t last_first(const State& state) {
    return state.rows.size() - std::min(state.rows.size(), SteamGameMenu::rows_shown);
}

std::size_t end_of_rows(const State& state) {
    return std::min(state.rows.size(), state.first + SteamGameMenu::rows_shown);
}

float thumb_offset(const State& state) {
    if (state.held_thumb) {
        return *state.held_thumb;
    }
    const auto last = last_first(state);
    return last > 0 ? std::trunc(thumb_way * static_cast<float>(state.first) / static_cast<float>(last)) : 0.0F;
}

} // namespace

void SteamGameMenu::State::scroll(int count) {
    first = static_cast<std::size_t>(
        std::clamp(static_cast<int>(first) + count, 0, static_cast<int>(last_first(*this))));
}

void SteamGameMenu::State::hold_thumb(float y, float screen_height) {
    held_thumb = std::clamp(y * SteamLayout::height / screen_height - thumb_y, 0.0F, thumb_way);
    first = static_cast<std::size_t>(*held_thumb * static_cast<float>(last_first(*this)) / thumb_way);
}

std::optional<std::size_t> SteamGameMenu::previewed(const State& state, const std::optional<Press>& lit) {
    return lit && lit->on == On::Row ? lit->row : state.chosen;
}

std::optional<SteamGameMenu::Press> SteamGameMenu::pressed(const State& state, float x, float y, float screen_width,
                                                           float screen_height) {
    if (state.held_thumb) {
        return std::nullopt;
    }
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    if (state.in_play && contains(tag_place, across, down)) {
        return Press{On::Tag};
    }
    for (std::size_t row = state.first; row < end_of_rows(state); ++row) {
        if (contains(place_of_row(row - state.first), across, down)) {
            return Press{On::Row, row};
        }
    }
    const float offset = thumb_offset(state);
    if (contains({arrow_x, up_y, lit_up.width, lit_up.height + offset}, across, down)) {
        return Press{On::Up};
    }
    const float below_thumb = down_y - thumb_way + offset;
    if (contains({arrow_x, below_thumb, lit_down.width, down_y + lit_down.height - below_thumb}, across, down)) {
        return Press{On::Down};
    }
    if (contains({thumb_x, thumb_y + offset, thumb.width, thumb.height}, across, down)) {
        return Press{On::Thumb};
    }
    const auto buttons = buttons_of(state);
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        if (contains(place_of_button(i), across, down)) {
            return Press{buttons[i].on};
        }
    }
    return std::nullopt;
}

void SteamGameMenu::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Press>& lit,
                        float screen_width, float screen_height) const {
    const SteamLayout layout(screen_width, screen_height);
    const SteamCanvas canvas(sprites, layout);
    const std::size_t screen = state.in_play ? 0 : 1;
    const auto is_lit = [&](On on) { return lit && lit->on == on; };
    if (!state.in_play) {
        canvas.put(backdrop.number, backdrop_piece, 0.0F, 0.0F);
    }
    canvas.put(texture.number, panel, panel_x, panel_y);
    canvas.write_centred(title_font, titles[screen], middle, title_line);
    canvas.write_centred(text_font, hints[screen], middle, hint_line);

    canvas.put(texture.number, preview_frame, frame_x, preview_y);
    if (const auto& preview = state.preview) {
        if (const auto& picture = preview->picture) {
            sprites.push_back({picture->number,
                               {0.0F, 0.0F, picture->width, picture->height},
                               layout.on_screen(picture_place),
                               Filter::Linear});
        }
        canvas.write(name_font, preview->name, preview_x, preview_line);
        canvas.write(text_font, preview->time, preview_x, preview_line + preview_step);
        canvas.write(text_font, preview->place, preview_x, preview_line + 2.0F * preview_step);
        const float party_step = previewed(state, lit) ? 15.0F : 18.0F;
        for (float line = party_line; const auto& member : preview->party) {
            canvas.write(party_font, member, preview_x, line);
            line += party_step;
        }
    }
    if (state.in_play) {
        canvas.put(button_texture.number, tag_button, tag_place.x, tag_place.y);
    }

    for (std::size_t row = state.first; row < end_of_rows(state); ++row) {
        const auto place = place_of_row(row - state.first);
        const auto& texts = state.rows[row];
        canvas.put(texture.number, row_piece, place.x + 6.0F, place.y);
        canvas.write(name_font, texts.name, place.x + 16.0F, place.y + 14.0F);
        canvas.write(text_font, texts.time, place.x + 16.0F, place.y + 32.0F);
        canvas.write(text_font, texts.hero, place.x + 16.0F, place.y + 48.0F);
        if (row == state.chosen) {
            canvas.put(texture.number, chosen_frame, frame_x, place.y - 5.0F);
        }
    }

    if (is_lit(On::Up)) {
        canvas.put(texture.number, lit_up, arrow_x, up_y);
    } else if (is_lit(On::Down)) {
        canvas.put(texture.number, lit_down, arrow_x, down_y);
    }
    canvas.put(texture.number, thumb, thumb_x, thumb_y + thumb_offset(state));

    const auto buttons = buttons_of(state);
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        const bool lights = is_lit(buttons[i].on);
        const auto place = place_of_button(i);
        canvas.put(button_texture.number,
                   {lights ? lit_button_piece_x : button_piece_x, button_piece_tops.at(i), place.width, place.height},
                   place.x, place.y);
        canvas.write_centred(lights ? lit_word_font : word_font, words[buttons[i].word], middle, place.y + 24.0F);
    }
}

} // namespace odl::ui
