#include "engine/ui/text_page.h"

#include "engine/ui/collectors_canvas.h"
#include "engine/ui/marked_text.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string_view>

namespace odl::ui {

namespace {

constexpr float line_step = 15.0F;
// With the title.
constexpr std::size_t max_lines = 28;
// The game lets a longer page run off the lower edge of the screen.
constexpr float max_room = 503.0F;
constexpr float frame_top = 64.0F;
constexpr float first_line = 80.0F;
// How far the frame reaches past the rectangle that `ItemFrame::add_frame` gets, to the right and down.
constexpr float border = 24.0F;

struct Layout {
    std::vector<MarkedLine> lines;
    // What a line that starts a paragraph has above it.
    float above_a_paragraph;
    // Of the lines below the title.
    float room = 0;
    Rect frame;
    float middle;
    float alpha;

    float height_of(const MarkedLine& line) const {
        return line_step + (line.starts_paragraph ? above_a_paragraph : 0.0F);
    }
};

Layout layout_of(const TextPage& page, const TextPage::State& state, const CollectorsLayout& screen) {
    const float middle = std::trunc(screen.width / 2.0F);
    Layout layout =
        state.of_item
            ? Layout{{}, 15.0F, 0.0F, {middle - 216.0F, frame_top, 400.0F, 0.0F}, middle, 1.0F}
            : Layout{{}, 8.0F, 0.0F, {middle - 264.0F, frame_top, 496.0F, 0.0F}, middle, 128.0F / 255.0F};
    const auto& measures = state.of_item ? page.text_font : page.giver_font;
    for (const auto& text : state.texts) {
        std::ranges::move(lines_of(measures, text, layout.frame.width - 16.0F), std::back_inserter(layout.lines));
    }
    for (std::size_t i = 1; i < std::min(layout.lines.size(), max_lines); ++i) {
        const float room = layout.room + layout.height_of(layout.lines[i]);
        if (room > max_room) {
            break;
        }
        layout.room = room;
    }
    layout.frame.height = layout.room + 3.0F;
    return layout;
}

Rect place_of_the_cross(const Texture& cross, const Rect& frame) {
    return {frame.x + frame.width + border - cross.width, frame.y + frame.height + border - cross.height, cross.width,
            cross.height};
}

} // namespace

void TextPage::add(std::vector<Sprite>& sprites, const State& state, const ItemFrame& frame, float pointer_x,
                   float pointer_y, float screen_width, float screen_height) const {
    const CollectorsLayout screen(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, screen);
    const auto layout = layout_of(*this, state, screen);
    if (layout.lines.empty()) {
        return;
    }
    frame.add_frame(canvas, layout.frame, layout.lines.front().text, layout.alpha);

    const float left = layout.frame.x + border;
    float top = first_line;
    for (std::size_t i = 1 + state.scrolled; i < layout.lines.size(); ++i) {
        const auto& line = layout.lines[i];
        const float bottom = top + layout.height_of(line);
        if (bottom > first_line + layout.room) {
            break;
        }
        const float y = bottom - line_step;
        if (line.is_title) {
            canvas.write_centred(text_font, line.text, layout.middle, y);
        } else {
            const auto colon = state.of_item ? std::string_view::npos : line.text.find(':');
            const auto giver = line.text.substr(0, colon != std::string_view::npos ? colon + 1 : 0);
            canvas.write(giver_font, giver, left, y);
            canvas.write(text_font, line.text.substr(giver.size()), left + width_of(giver_font, giver), y);
        }
        top = bottom;
    }

    const auto place = place_of_the_cross(cross, layout.frame);
    canvas.put(cross, place.x, place.y);
    if (is_on_the_cross(state, pointer_x, pointer_y, screen_width, screen_height)) {
        canvas.put(lit_cross, place.x, place.y);
    }
}

Rect TextPage::cross_place(const State& state, float screen_width, float screen_height) const {
    const CollectorsLayout screen(screen_width, screen_height);
    const auto place = place_of_the_cross(cross, layout_of(*this, state, screen).frame);
    return {place.x * screen.scale, place.y * screen.scale, place.width * screen.scale, place.height * screen.scale};
}

bool TextPage::is_on_the_cross(const State& state, float x, float y, float screen_width, float screen_height) const {
    return contains(cross_place(state, screen_width, screen_height), x, y);
}

std::size_t TextPage::max_scroll(const State& state) const {
    const auto layout = layout_of(*this, state, {CollectorsLayout::height, CollectorsLayout::height});
    std::size_t first = layout.lines.size();
    for (float left = layout.room; first > 1; --first) {
        left -= layout.height_of(layout.lines[first - 1]);
        if (left < 0.0F) {
            break;
        }
    }
    return first > 0 ? first - 1 : 0;
}

} // namespace odl::ui
