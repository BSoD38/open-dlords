#include "engine/ui/steam_keys_page.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"
#include "engine/ui/steam_menu_art.h"

#include <algorithm>
#include <cmath>

namespace odl::ui {

namespace {

using Frame = SteamOptionsFrame;
using Kind = SteamKeysPage::Spot::Kind;
using Spot = SteamKeysPage::Spot;
using State = SteamKeysPage::State;

// The pieces in texels of the textures, and the places in pixels of Steam's layout.
constexpr Rect panel{0.0F, 0.0F, 617.0F, 754.0F};
constexpr float panel_x = 340.0F;
constexpr float panel_y = 108.0F;
constexpr float note_middle = 635.0F;
constexpr float note_line = 104.0F;
constexpr float heading_line = 140.0F;
constexpr std::array heading_places{400.0F, 686.0F};
constexpr float label_x = 400.0F;
constexpr float first_line = 169.0F;
constexpr std::array key_middles{703.0F, 799.0F};
constexpr std::array field_places{Rect{657.0F, 152.0F, 94.0F, 26.0F}, Rect{753.0F, 152.0F, 94.0F, 26.0F}};
constexpr float row_step = 30.0F;
// The pieces and the places of the arrows are records 191 and 192 of the game, and the piece of the thumb is 193.
constexpr Rect lit_up{638.0F, 26.0F, 24.0F, 30.0F};
constexpr Rect lit_down{638.0F, 694.0F, 24.0F, 30.0F};
constexpr Rect thumb{644.0F, 636.0F, 29.0F, 22.0F};
constexpr float arrow_x = 916.0F;
constexpr float up_y = 134.0F;
constexpr float down_y = 802.0F;
constexpr float thumb_x = 913.0F;
constexpr float thumb_y = 166.0F;
constexpr float thumb_way = 616.0F;
constexpr Rect box_piece{0.0F, 0.0F, 572.0F, 242.0F};
constexpr float box_x = 365.0F;
constexpr float box_y = 391.0F;
constexpr float box_middle = 640.0F;
constexpr float command_line = 445.0F;
constexpr std::array box_line_places{491.0F, 511.0F, 531.0F};

std::size_t last_first(const State& state) {
    return state.rows.size() - std::min(state.rows.size(), SteamKeysPage::rows_shown);
}

std::size_t end_of_rows(const State& state) {
    return std::min(state.rows.size(), state.first + SteamKeysPage::rows_shown);
}

float drop_of(const State& state, std::size_t row) { return row_step * static_cast<float>(row - state.first); }

} // namespace

void SteamKeysPage::State::scroll(int count) {
    if (!waiting) {
        first = static_cast<std::size_t>(
            std::clamp(static_cast<int>(first) + count, 0, static_cast<int>(last_first(*this))));
    }
}

void SteamKeysPage::State::press(const Spot& spot, float y, float screen_height) {
    switch (spot.kind) {
    case Kind::Field:
        waiting = spot.field;
        sounds.push_back(Frame::click_sound);
        break;
    case Kind::Up: scroll(-1); break;
    case Kind::Down: scroll(1); break;
    case Kind::Bar:
        held_thumb = 0.0F;
        drag(y, screen_height);
        break;
    case Kind::Button: break;
    }
}

void SteamKeysPage::State::drag(float y, float screen_height) {
    if (held_thumb) {
        const float middle = y * SteamLayout::height / screen_height - thumb_y;
        held_thumb = std::clamp(middle - thumb.height / 2.0F, 0.0F, thumb_way);
        first = static_cast<std::size_t>(
            std::lround(*held_thumb * static_cast<float>(last_first(*this)) / thumb_way));
    }
}

void SteamKeysPage::State::release() { held_thumb.reset(); }

std::optional<Spot> SteamKeysPage::pressed(const State& state, float x, float y, float screen_width,
                                           float screen_height) {
    if (state.waiting || state.held_thumb) {
        return std::nullopt;
    }
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    for (std::size_t row = state.first; row < end_of_rows(state); ++row) {
        for (std::size_t key = 0; key < field_places.size() && !state.rows[row].unavailable; ++key) {
            if (contains(field_places[key], across, down - drop_of(state, row))) {
                return Spot{Kind::Field, {row, key}};
            }
        }
    }
    if (last_first(state) > 0) {
        if (contains({arrow_x, up_y, lit_up.width, lit_up.height}, across, down)) {
            return Spot{Kind::Up};
        }
        if (contains({arrow_x, down_y, lit_down.width, lit_down.height}, across, down)) {
            return Spot{Kind::Down};
        }
        constexpr float way_top = up_y + lit_up.height;
        if (contains({thumb_x, way_top, thumb.width, down_y - way_top}, across, down)) {
            return Spot{Kind::Bar};
        }
    }
    const auto button = Frame::button_at(Frame::Page::Keys, across, down);
    return button ? std::optional(Spot{.kind = Kind::Button, .button = *button}) : std::nullopt;
}

void SteamKeysPage::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
                        const SteamOptionsFrame& frame, float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    const auto& worded = PlayerFrame::shown_name;
    frame.add(sprites, Frame::Page::Keys, screen_width, screen_height);
    canvas.put(texture.number, panel, panel_x, panel_y);
    canvas.write_centred(frame.value_font, state.note, note_middle, note_line);
    for (std::size_t i = 0; i < headings.size(); ++i) {
        canvas.write(frame.heading_font, worded(headings[i]), heading_places[i], heading_line);
    }
    for (std::size_t row = state.first; row < end_of_rows(state); ++row) {
        const float line = first_line + drop_of(state, row);
        const auto& [label, keys, unavailable] = state.rows[row];
        const auto colour = unavailable ? steam_grey : Colour{1.0F, 1.0F, 1.0F, 1.0F};
        canvas.write(frame.label_font, worded(label), label_x, line, colour);
        for (std::size_t key = 0; key < key_middles.size(); ++key) {
            canvas.write_centred(frame.value_font, keys[key], key_middles[key], line, colour);
        }
    }

    if (lit == Spot{Kind::Up}) {
        canvas.put(texture.number, lit_up, arrow_x, up_y);
    } else if (lit == Spot{Kind::Down}) {
        canvas.put(texture.number, lit_down, arrow_x, down_y);
    }
    if (last_first(state) > 0) {
        const float way = state.held_thumb ? *state.held_thumb
                                           : std::trunc(thumb_way * static_cast<float>(state.first) /
                                                        static_cast<float>(last_first(state)));
        canvas.put(texture.number, thumb, thumb_x, thumb_y + way);
    }

    if (!state.waiting) {
        frame.add_buttons(sprites, Frame::Page::Keys,
                          lit && lit->kind == Kind::Button ? std::optional(lit->button) : std::nullopt, screen_width,
                          screen_height);
        return;
    }
    canvas.put(box.number, box_piece, box_x, box_y);
    canvas.write_centred(frame.value_font, worded(state.rows.at(state.waiting->row).label), box_middle, command_line);
    for (std::size_t i = 0; i < box_lines.size(); ++i) {
        canvas.write_centred(frame.label_font, worded(box_lines[i]), box_middle, box_line_places[i]);
    }
}

} // namespace odl::ui
