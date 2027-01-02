#include "engine/ui/player_frame.h"

#include "engine/formats/text.h"
#include "engine/ui/art.h"
#include "engine/ui/steam_frame.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace odl::ui {

namespace {

// In texels of the texture, and where its top left corner goes in the layout.
struct Piece {
    Rect source;
    float x;
    float y;
};
constexpr Piece frame{{9.0F, 5.0F, 275.0F, 121.0F}, 12.0F, 16.0F};
constexpr Piece hit_point_bar{{328.0F, 41.0F, 152.0F, 10.0F}, 113.0F, 70.0F};
constexpr Piece mana_bar{{328.0F, 55.0F, 152.0F, 10.0F}, 113.0F, 84.0F};
constexpr Piece experience_bar{{328.0F, 158.0F, 38.0F, 11.0F}, 37.0F, 117.0F};
constexpr float icons_end = 259.0F;
// Where the middle of each text is across, and the line that its glyphs stand on.
constexpr float name_x = 187.0F;
constexpr float level_x = 54.0F;
// The icon of a class is drawn at `class_icon_scale` of its size.
constexpr float class_icon_x = 75.0F;
constexpr float class_icon_y = 94.0F;
constexpr float class_icon_scale = 0.66F;
// Where the portrait goes. The breath that is spent rises over it from its lower edge, in a column that is
// `breath_inset` narrower on each side, and in two columns beside that one, which end `breath_inset` above the lower
// edge and reach no higher than `breath_inset` below the upper one.
constexpr Rect portrait_place{23.0F, 46.0F, 67.0F, 67.0F};
// The left edge of what the frame shows of the portrait of a player, and the top left corner of the mask in the frame's
// texture. Both are as large as the place of the portrait.
constexpr std::uint32_t portrait_side = 67;
constexpr std::uint32_t shown_from_x = 31;
constexpr std::uint32_t mask_x = 330;
constexpr std::uint32_t mask_y = 75;
constexpr float breath_inset = 8.0F;
constexpr Colour breath_colour{0.0F, 128.0F / 255.0F, 1.0F, 128.0F / 255.0F};

// The game has 0xDF for a capital and 0xFF for its small letter, and its fonts have the sharp s for both. Here
// both are small letters without a capital: the sharp s and the y with two dots.
bool is_capital(char32_t code) { return (code >= 'A' && code <= 'Z') || (code >= 0xC0 && code <= 0xDE); }
bool is_small(char32_t code) { return (code >= 'a' && code <= 'z') || (code >= 0xDF && code <= 0xFF); }
bool has_capital(char32_t code) { return is_small(code) && code != 0xDF && code != 0xFF; }
// shortcut: a character past the character codes of the game counts as a letter and keeps its case; map its case
// when a name in those letters is given in the wrong one.
bool is_letter(char32_t code) { return is_capital(code) || is_small(code) || code > 0xFF; }

} // namespace

std::string PlayerFrame::shown_name(std::string_view name) {
    constexpr char32_t capital_to_small = 0x20;
    std::string shown;
    bool is_word_start = true;
    while (!name.empty()) {
        char32_t code = formats::take_code_point(name);
        if (is_word_start) {
            is_word_start = !is_letter(code);
            if (has_capital(code)) {
                code -= capital_to_small;
            }
        } else if (is_capital(code)) {
            code += capital_to_small;
        } else {
            // An apostrophe is inside a word.
            is_word_start = !is_small(code) && code <= 0xFF && code != '\'';
        }
        formats::append_utf8(shown, code);
    }
    return shown;
}

int PlayerFrame::shown_class(std::span<const std::int8_t> classes) {
    const auto taken = [&](std::size_t slot) { return slot < classes.size() ? int{classes[slot]} : 0; };
    int shown = taken(0);
    if (taken(2) > 0) {
        shown = taken(2);
    }
    if (taken(3) > 0 && shown != taken(2)) {
        shown = taken(3);
    }
    return taken(4) > 0 ? taken(4) : shown;
}

Rect PlayerFrame::class_icon(std::size_t number) {
    constexpr std::size_t icons_per_row = 7;
    constexpr float step = 54.0F;
    return {612.0F + step * static_cast<float>((number - 1) % icons_per_row),
            320.0F + step * static_cast<float>((number - 1) / icons_per_row), 52.0F, 52.0F};
}

formats::Image PlayerFrame::shown_portrait(const formats::Image& portrait_image, const formats::Image& frame_art,
                                           std::uint32_t first_row) {
    const auto has = [](const formats::Image& image, std::uint32_t x, std::uint32_t y) {
        return image.width >= x + portrait_side && image.height >= y + portrait_side &&
               image.rgba.size() == std::size_t{image.width} * image.height * 4;
    };
    if (!has(portrait_image, shown_from_x, first_row) || !has(frame_art, mask_x, mask_y)) {
        throw std::invalid_argument("ui: an image is too small for the portrait of the player frame");
    }
    formats::Image shown{portrait_side, portrait_side, true, {}};
    shown.rgba.reserve(std::size_t{portrait_side} * portrait_side * 4);
    for (std::uint32_t y = 0; y < portrait_side; ++y) {
        const auto* colours =
            &portrait_image.rgba[(std::size_t{first_row + y} * portrait_image.width + shown_from_x) * 4];
        const auto* mask = &frame_art.rgba[(std::size_t{mask_y + y} * frame_art.width + mask_x) * 4];
        for (std::uint32_t x = 0; x < portrait_side; ++x) {
            shown.rgba.insert(shown.rgba.end(), colours + x * 4, colours + x * 4 + 3);
            shown.rgba.push_back(mask[x * 4 + 3]);
        }
    }
    premultiply(shown);
    return shown;
}

void PlayerFrame::add(std::vector<Sprite>& sprites, const Player& player, float screen_width,
                      float screen_height) const {
    const auto layout = steam_frame::left_aligned_layout(screen_width, screen_height);
    const SteamCanvas canvas(sprites, layout);
    const auto bar = [&](const Piece& piece, std::int64_t part, std::int64_t all) {
        steam_frame::put_bar(canvas, texture, piece.source, piece.x, piece.y, part, all);
    };
    const auto water = [&](float x, float y, float width, float height) {
        sprites.push_back({white.number,
                           {0.0F, 0.0F, 1.0F, 1.0F},
                           layout.on_screen({x, y, width, height}),
                           Filter::Nearest,
                           breath_colour});
    };

    if (portrait.width > 0.0F) {
        canvas.put(portrait.number, {0.0F, 0.0F, portrait_place.width, portrait_place.height}, portrait_place.x,
                   portrait_place.y);
    }
    if (player.max_breath > 0) {
        const auto rows = static_cast<std::int64_t>(portrait_place.height);
        const auto spent = static_cast<float>(std::min(rows - rows * player.breath / player.max_breath, rows));
        if (spent > 0.0F) {
            const float top = portrait_place.y + portrait_place.height - spent;
            const float side_top = std::max(top, portrait_place.y + breath_inset);
            const float side_height = portrait_place.y + portrait_place.height - breath_inset - side_top;
            if (side_height > 0.0F) {
                water(portrait_place.x, side_top, breath_inset, side_height);
            }
            water(portrait_place.x + breath_inset, top, portrait_place.width - 2.0F * breath_inset, spent);
            if (side_height > 0.0F) {
                water(portrait_place.x + portrait_place.width - breath_inset, side_top, breath_inset, side_height);
            }
        }
    }
    canvas.put(texture.number, frame.source, frame.x, frame.y);
    bar(hit_point_bar, player.hit_points, player.max_hit_points);
    bar(mana_bar, player.mana, player.max_mana);
    bar(experience_bar, std::int64_t{player.experience} - player.experience_of_level,
        std::int64_t{player.experience_of_next_level} - player.experience_of_level);
    steam_frame::put_icons(canvas, texture, icons_end, player.poisoned, player.afraid);
    canvas.write_centred(name_font, shown_name(player.name), name_x, steam_frame::name_line);
    canvas.write_centred(level_font, std::to_string(player.level), level_x, steam_frame::level_line);
    if (const int shown = shown_class(player.classes); shown > 0) {
        const auto source = class_icon(static_cast<std::size_t>(shown));
        // The size on the screen is rounded as that of every piece, and then scaled and cut to a whole number.
        auto place = layout.on_screen({class_icon_x, class_icon_y, source.width, source.height});
        place.width = std::trunc(place.width * class_icon_scale);
        place.height = std::trunc(place.height * class_icon_scale);
        sprites.push_back({class_icons.number, source, place, Filter::Linear});
    }
}

} // namespace odl::ui
