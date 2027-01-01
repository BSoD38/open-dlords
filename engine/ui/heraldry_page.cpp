#include "engine/ui/heraldry_page.h"

#include "engine/ui/collectors_canvas.h"

#include <cstddef>

namespace odl::ui {

namespace {

// In pixels of the layout.
constexpr float from_the_right = 347.0F;
constexpr float top = 360.0F;
constexpr float frame_width = 143.0F;
constexpr float frame_height = 190.0F;
constexpr std::size_t icons_in_a_row = 5;
// From the corner of the frame.
constexpr float text_x = -6.0F;
constexpr float text_y = -95.0F;

// Calls `use` with the number of each heraldry, and with the place of its icon.
template <typename Use>
void each_icon(const HeraldryPage& page, const HeraldryPage::State& state, const CollectorsLayout& layout, Use use) {
    for (std::size_t i = 0; i < state.offered.size(); ++i) {
        const auto& icon = page.icons.at(state.offered[i]).source;
        use(state.offered[i],
            Rect{layout.width - from_the_right + 16.0F + 31.0F * static_cast<float>(i % icons_in_a_row),
                 top + 15.0F + 40.0F * static_cast<float>(i / icons_in_a_row), icon.width, icon.height});
    }
}

} // namespace

void HeraldryPage::add(std::vector<Sprite>& sprites, const State& state, std::optional<std::uint8_t> lit,
                       const ItemFrame& frame, float screen_width, float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float left = layout.width - from_the_right;
    frame.add_frame(canvas, {left, top, frame_width, frame_height}, {}, 1.0F);
    each_icon(*this, state, layout, [&](std::uint8_t number, const Rect& place) {
        canvas.put(icons[number], place.x, place.y);
    });
    if (lit) {
        std::vector<FrameLine> lines;
        for (const auto& text : about.at(*lit)) {
            lines.push_back({text});
        }
        frame.add(sprites, lines, left + text_x, top + text_y, screen_width, screen_height);
    }
}

std::optional<std::uint8_t> HeraldryPage::pressed(const State& state, float x, float y, float screen_width,
                                                  float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    std::optional<std::uint8_t> found;
    each_icon(*this, state, layout, [&](std::uint8_t number, const Rect& place) {
        if (contains(place, x / layout.scale, y / layout.scale)) {
            found = number;
        }
    });
    return found;
}

} // namespace odl::ui
