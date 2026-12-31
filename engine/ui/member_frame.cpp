#include "engine/ui/member_frame.h"

#include "engine/formats/text.h"
#include "engine/ui/art.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace odl::ui {

namespace {

// The screen that the Steam version lays its interface out on. A screen that is wider than 4:3 keeps the layout
// 4:3, and this part at its left edge (steam `00460ef0`).
constexpr float layout_width = 1280.0F;
constexpr float layout_height = 1024.0F;
constexpr float widest = 4.0F / 3.0F;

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
// The icons are in a row that ends at `icons_end`, each `between_icons` to the left of the one before.
constexpr Rect poison_icon{455.0F, 160.0F, 13.0F, 18.0F};
constexpr Rect fear_icon{410.0F, 160.0F, 17.0F, 17.0F};
constexpr float icons_end = 259.0F;
constexpr float icons_y = 73.0F;
constexpr float between_icons = 3.0F;
// Where the middle of each text is across, and the line that its glyphs stand on.
constexpr float name_x = 187.0F;
constexpr float name_y = 61.0F;
constexpr float level_x = 54.0F;
constexpr float level_y = 125.0F;
// The icons of the classes are in rows of `class_icons_in_a_row`, `class_icon_step` apart, from `first_class_icon`
// on, which is that of class 1. An icon is drawn at `class_icon_scale` of its size.
constexpr Rect first_class_icon{612.0F, 320.0F, 52.0F, 52.0F};
constexpr int class_icons_in_a_row = 7;
constexpr float class_icon_step = 54.0F;
constexpr float class_icon_x = 75.0F;
constexpr float class_icon_y = 94.0F;
constexpr float class_icon_scale = 0.66F;
// Where the portrait goes. The breath that is spent rises over it from its lower edge, in a column that is
// `breath_inset` narrower on each side, and in two columns beside that one, which end `breath_inset` above the lower
// edge and reach no higher than `breath_inset` below the upper one.
constexpr Rect portrait_place{23.0F, 46.0F, 67.0F, 67.0F};
// The top left corners of what the frame shows of the portrait of a member, and of the mask in the frame's texture.
// Both are as large as the place of the portrait.
constexpr std::uint32_t portrait_side = 67;
constexpr std::uint32_t shown_from_x = 31;
constexpr std::uint32_t shown_from_y = 46;
constexpr std::uint32_t mask_x = 330;
constexpr std::uint32_t mask_y = 75;
constexpr float breath_inset = 8.0F;
constexpr Colour breath_colour{0.0F, 128.0F / 255.0F, 1.0F, 128.0F / 255.0F};

// The game has 0xDF for a capital and 0xFF for its small letter, and its fonts have the sharp s for both. Here
// both are small letters without a capital: the sharp s and the y with two dots.
bool is_capital(char32_t code) { return (code >= 'A' && code <= 'Z') || (code >= 0xC0 && code <= 0xDE); }
bool is_small(char32_t code) { return (code >= 'a' && code <= 'z') || (code >= 0xDF && code <= 0xFF); }
bool has_a_capital(char32_t code) { return is_small(code) && code != 0xDF && code != 0xFF; }
// shortcut: a character past the character codes of the game counts as a letter and keeps its case; map its case
// when a name in those letters is given in the wrong one.
bool is_letter(char32_t code) { return is_capital(code) || is_small(code) || code > 0xFF; }

} // namespace

std::string MemberFrame::shown_name(std::string_view name) {
    constexpr char32_t capital_to_small = 0x20;
    std::string shown;
    bool starts_a_word = true;
    while (!name.empty()) {
        char32_t code = formats::take_code_point(name);
        if (starts_a_word) {
            starts_a_word = !is_letter(code);
            if (has_a_capital(code)) {
                code -= capital_to_small;
            }
        } else if (is_capital(code)) {
            code += capital_to_small;
        } else {
            // An apostrophe is inside a word.
            starts_a_word = !is_small(code) && code <= 0xFF && code != '\'';
        }
        formats::append_utf8(shown, code);
    }
    return shown;
}

int MemberFrame::shown_class(std::span<const std::int8_t> classes) {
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

formats::Image MemberFrame::shown_portrait(const formats::Image& portrait_image, const formats::Image& frame_art) {
    const auto has = [](const formats::Image& image, std::uint32_t x, std::uint32_t y) {
        return image.width >= x + portrait_side && image.height >= y + portrait_side &&
               image.rgba.size() == std::size_t{image.width} * image.height * 4;
    };
    if (!has(portrait_image, shown_from_x, shown_from_y) || !has(frame_art, mask_x, mask_y)) {
        throw std::invalid_argument("ui: an image is too small for the portrait of the member frame");
    }
    formats::Image shown{portrait_side, portrait_side, true, {}};
    shown.rgba.reserve(std::size_t{portrait_side} * portrait_side * 4);
    for (std::uint32_t y = 0; y < portrait_side; ++y) {
        const auto* colours =
            &portrait_image.rgba[(std::size_t{shown_from_y + y} * portrait_image.width + shown_from_x) * 4];
        const auto* mask = &frame_art.rgba[(std::size_t{mask_y + y} * frame_art.width + mask_x) * 4];
        for (std::uint32_t x = 0; x < portrait_side; ++x) {
            shown.rgba.insert(shown.rgba.end(), colours + x * 4, colours + x * 4 + 3);
            shown.rgba.push_back(mask[x * 4 + 3]);
        }
    }
    premultiply(shown);
    return shown;
}

void MemberFrame::add(std::vector<Sprite>& sprites, const Member& member, float screen_width,
                      float screen_height) const {
    const float across = std::min(screen_width, screen_height * widest) / layout_width;
    const float down = screen_height / layout_height;
    // `source` with its top left corner at `x`, `y` of the layout. Each side of its rectangle on the screen is
    // rounded by itself.
    const auto put_of = [&](const Texture& from, const Rect& source, float x, float y) {
        sprites.push_back({from.number,
                           source,
                           {std::round(x * across), std::round(y * down), std::round(source.width * across),
                            std::round(source.height * down)},
                           Filter::Linear});
    };
    const auto put = [&](const Rect& source, float x, float y) { put_of(texture, source, x, y); };
    const auto bar = [&](const Piece& piece, std::int64_t part, std::int64_t all) {
        const auto full = static_cast<std::int64_t>(piece.source.width);
        const auto filled = all > 0 ? std::min(full * part / all, full) : 0;
        if (filled > 0) {
            put({piece.source.x, piece.source.y, static_cast<float>(filled), piece.source.height}, piece.x, piece.y);
        }
    };
    float end = icons_end;
    const auto icon = [&](const Rect& source) {
        put(source, end - source.width, icons_y);
        end -= source.width + between_icons;
    };
    const auto water = [&](float x, float y, float width, float height) {
        sprites.push_back({white.number,
                           {0.0F, 0.0F, 1.0F, 1.0F},
                           {std::round(x * across), std::round(y * down), std::round(width * across),
                            std::round(height * down)},
                           Filter::Nearest,
                           breath_colour});
    };

    if (portrait.width > 0.0F) {
        put_of(portrait, {0.0F, 0.0F, portrait_place.width, portrait_place.height}, portrait_place.x,
               portrait_place.y);
    }
    if (member.most_breath > 0) {
        const auto rows = static_cast<std::int64_t>(portrait_place.height);
        const auto spent = static_cast<float>(std::min(rows - rows * member.breath / member.most_breath, rows));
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
    put(frame.source, frame.x, frame.y);
    bar(hit_point_bar, member.hit_points, member.most_hit_points);
    bar(mana_bar, member.mana, member.most_mana);
    bar(experience_bar, std::int64_t{member.experience} - member.experience_of_level,
        std::int64_t{member.experience_of_next_level} - member.experience_of_level);
    if (member.poisoned) {
        icon(poison_icon);
    }
    if (member.afraid) {
        icon(fear_icon);
    }
    // A line of white text with its middle at `x` of the layout, by a half of its width that is a whole number.
    const auto centred = [&](const Font& font, std::string_view text, float x, float y) {
        const float left = x - std::trunc(width_of(font, text) / 2.0F);
        add_text(sprites, font, text, left * across, y * down, {1.0F, 1.0F, 1.0F, 1.0F}, {across, down});
    };
    centred(name_font, shown_name(member.name), name_x, name_y);
    centred(level_font, std::to_string(member.level), level_x, level_y);
    if (const int place = shown_class(member.classes) - 1; place >= 0) {
        // The size on the screen is rounded as that of every piece, and then scaled and cut to a whole number.
        sprites.push_back({class_icons.number,
                           {first_class_icon.x + class_icon_step * static_cast<float>(place % class_icons_in_a_row),
                            first_class_icon.y + class_icon_step * static_cast<float>(place / class_icons_in_a_row),
                            first_class_icon.width, first_class_icon.height},
                           {std::round(class_icon_x * across), std::round(class_icon_y * down),
                            std::trunc(std::round(first_class_icon.width * across) * class_icon_scale),
                            std::trunc(std::round(first_class_icon.height * down) * class_icon_scale)},
                           Filter::Linear});
    }
}

} // namespace odl::ui
