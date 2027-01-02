#include "engine/ui/item_frame.h"

#include "engine/ui/player_frame.h"

#include <algorithm>
#include <cmath>

namespace odl::ui {

namespace {

constexpr float line_step = 16.0F;

// A half that is a whole number, as the games have it.
float half(float length) { return std::trunc(length / 2.0F); }

// Calls `use` with the start and the length of each piece of a row of `length`, whose last piece is cut.
template <typename Use>
void repeat(float length, float step, Use use) {
    for (float at = 0.0F; at < length && step > 0.0F; at += step) {
        use(at, std::min(step, length - at));
    }
}

} // namespace

void ItemFrame::add_frame(const CollectorsCanvas& canvas, const Rect& place, std::string_view title,
                          float alpha) const {
    constexpr float title_room = 118.0F;
    const auto [left, top, width, height] = place;
    const auto put = [&](Piece piece, const Rect& source, float x, float y) {
        canvas.put(Region{pieces[piece].number, source}, x, y);
    };
    canvas.fill(white, {left + 4.0F, top + 4.0F, width + 24.0F, height + 24.0F}, {0.0F, 0.0F, 0.0F, alpha});
    canvas.put(pieces[UpperLeft], left - 8.0F, top - 9.0F);
    repeat(width - 17.0F, pieces[Top].width, [&](float at, float length) {
        put(Top, {0.0F, 0.0F, length, pieces[Top].height}, left + 33.0F + at, top);
    });
    const float corner = left + 33.0F + width - 17.0F;
    const float right_edge = corner + pieces[UpperRight].width;
    const float bar_top = top + pieces[UpperRight].height;
    canvas.put(pieces[UpperRight], corner, top);
    repeat(height, pieces[Right].height, [&](float at, float length) {
        put(Right, {0.0F, 0.0F, pieces[Right].width, length}, right_edge - pieces[Right].width, bar_top + at);
    });
    canvas.put(pieces[LowerRight], right_edge - pieces[LowerRight].width, bar_top + height);
    // The last rows of the bitmap are not used.
    repeat(height - 6.0F, pieces[Left].height - 9.0F, [&](float at, float length) {
        put(Left, {0.0F, 0.0F, pieces[Left].width, length}, left - 1.0F, top + 22.0F + at);
    });
    const float lower_corner = top + 22.0F + height - 6.0F;
    const float lower_edge = lower_corner + pieces[LowerLeft].height;
    canvas.put(pieces[LowerLeft], left, lower_corner);
    repeat(width, pieces[Bottom].width, [&](float at, float length) {
        put(Bottom, {0.0F, 0.0F, length, pieces[Bottom].height}, left + pieces[LowerLeft].width + at,
            lower_edge - pieces[Bottom].height);
    });

    if (title.empty()) {
        return;
    }
    const float middle = left + 16.0F + half(width);
    const auto& plate = pieces[TitlePlate];
    const float title_width = width_of(text_font, title);
    if (title_width > title_room) {
        const float side = half(plate.width - title_room + title_width);
        put(TitlePlate, {0.0F, 0.0F, side, plate.height}, middle - side, top - 8.0F);
        put(TitlePlate, {plate.width - side, 0.0F, side, plate.height}, middle, top - 8.0F);
    } else {
        canvas.put(plate, middle - half(plate.width), top - 8.0F);
    }
    canvas.write_centred(text_font, title, middle, top - 3.0F);
}

void ItemFrame::add(std::vector<Sprite>& sprites, std::span<const FrameLine> lines, float x, float y,
                    float screen_width, float screen_height, int cost) const {
    constexpr float least_width = 148.0F;
    if (lines.empty()) {
        return;
    }
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    // A line with a colon has two parts, and the first parts of all lines end at the same place.
    const auto width_before_colon = [&](std::string_view text) {
        const auto colon = text.find(':');
        return colon != std::string_view::npos ? width_of(text_font, text.substr(0, colon)) : 0.0F;
    };
    float longest = least_width;
    float before = 0.0F;
    float after = 0.0F;
    for (const auto& line : lines) {
        const float width = width_of(text_font, line.text);
        longest = std::max(longest, width);
        if (const float first_part = width_before_colon(line.text); first_part > 0.0F) {
            before = std::max(before, first_part);
            after = std::max(after, width - first_part);
        }
    }
    const float width = std::max(longest, before + after) + 8.0F;
    const float text_height = line_step * static_cast<float>(std::max(lines.size() - 1, std::size_t{1}));
    const float height = text_height + 2.0F;
    const float left = std::min(std::max(x < 0.0F ? -x - 32.0F - width : x, 8.0F), layout.width - width - 36.0F);
    const float top =
        std::max(std::min(y, CollectorsLayout::height - line_step * static_cast<float>(lines.size() + 2)), 9.0F);

    add_frame(canvas, {left, top, width, height}, lines.front().text, 1.0F);

    const float middle = left + 16.0F + half(width);
    float line_top = top + 22.0F;
    for (const auto& line : lines.subspan(1)) {
        if (const float first_part = width_before_colon(line.text); first_part > 0.0F) {
            canvas.write(text_font, line.text, left + 16.0F + before - first_part, line_top);
        } else {
            canvas.write_centred(text_font, line.text, middle, line_top);
        }
        line_top += line_step;
    }
    if (cost != 0) {
        const float bar = middle - half(pieces[CostBar].width);
        const float cost_top = top + 22.0F + text_height;
        canvas.put(pieces[CostBar], bar, cost_top);
        canvas.write(cost_font, cost_word, bar + 8.0F, cost_top + 5.0F);
        canvas.write_centred(text_font, std::to_string(cost), bar + 102.0F, cost_top + 5.0F);
    }
}

void add_steam_frame(std::vector<Sprite>& sprites, const SteamLayout& layout, const Texture& texture,
                     const Texture& white, const Rect& place) {
    // `target_x`, `target_y` are from the upper left corner of the frame.
    const auto put = [&](const Rect& source, float target_x, float target_y) {
        sprites.push_back({texture.number, source,
                           layout.on_screen({place.x + target_x, place.y + target_y, source.width, source.height}),
                           Filter::Linear});
    };
    const auto darken = [&](float target_x, float target_y, float across, float down) {
        sprites.push_back({white.number,
                           {0.0F, 0.0F, 1.0F, 1.0F},
                           layout.on_screen({place.x + target_x, place.y + target_y, across, down}),
                           Filter::Nearest,
                           {0.0F, 0.0F, 0.0F, 204.0F / 255.0F}});
    };
    darken(10.0F, 0.0F, place.width - 20.0F, place.height - 10.0F);
    darken(0.0F, 10.0F, 10.0F, place.height - 30.0F);
    darken(place.width - 10.0F, 10.0F, 10.0F, place.height - 30.0F);

    put({15.0F, 9.0F, 13.0F, 14.0F}, -3.0F, -4.0F);
    put({41.0F, 9.0F, 13.0F, 14.0F}, place.width - 10.0F, -4.0F);
    put({15.0F, 25.0F, 13.0F, 14.0F}, -3.0F, place.height - 20.0F);
    put({41.0F, 25.0F, 13.0F, 14.0F}, place.width - 10.0F, place.height - 20.0F);
    repeat(place.width - 20.0F, 208.0F, [&](float at, float length) {
        put({2.0F, 2.0F, length, 5.0F}, 10.0F + at, -4.0F);
        put({2.0F, 2.0F, length, 5.0F}, 10.0F + at, place.height - 11.0F);
    });
    repeat(place.height - 30.0F, 208.0F, [&](float at, float length) {
        put({2.0F, 9.0F, 5.0F, length}, -3.0F, 10.0F + at);
        put({9.0F, 9.0F, 5.0F, length}, place.width - 2.0F, 10.0F + at);
    });
    // The ornament of the lower edge, without the 3 texels at its ends, and those of the lower corners.
    repeat(place.width - 20.0F, 114.0F, [&](float at, float length) {
        put({34.0F, 126.0F, length, 11.0F}, 10.0F + at, place.height - 13.0F);
    });
    put({22.0F, 151.0F, 67.0F, 66.0F}, -9.0F, place.height - 68.0F);
    put({96.0F, 151.0F, 68.0F, 66.0F}, place.width - 58.0F, place.height - 68.0F);
}

void SteamItemFrame::add(std::vector<Sprite>& sprites, std::span<const FrameLine> lines, float x, float y,
                         float screen_width, float screen_height) const {
    constexpr float inset = 8.0F;
    constexpr float title_step = 24.0F;
    if (lines.empty()) {
        return;
    }
    const SteamLayout layout(screen_width, screen_height);
    std::vector<std::string> texts;
    texts.reserve(lines.size());
    float longest = 0.0F;
    for (const auto& line : lines) {
        texts.push_back(line.is_verbatim ? std::string(line.text) : PlayerFrame::shown_name(line.text));
        longest = std::max(longest, width_of(fonts[line.style], texts.back()));
    }
    const float width = longest + 42.0F;
    const float height = title_step + line_step * static_cast<float>(lines.size() - 1) + 36.0F;
    const float left =
        std::max(std::min(x < 0.0F ? -x - width : x, SteamLayout::width - inset - width), inset);
    const float top =
        std::max(std::min(y < 0.0F ? -y - height : y, SteamLayout::height - inset - height), inset);

    add_steam_frame(sprites, layout, texture, white, {left, top, width, height});

    float line_top = 25.0F;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        add_text(sprites, fonts[lines[i].style], texts[i], (left + 13.0F) * layout.across + layout.margin,
                 (top + line_top) * layout.down, {1.0F, 1.0F, 1.0F, 1.0F}, {layout.across, layout.down});
        line_top += i == 0 ? title_step : line_step;
    }
}

} // namespace odl::ui
