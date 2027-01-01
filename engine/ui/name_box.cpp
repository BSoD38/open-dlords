#include "engine/ui/name_box.h"

#include "engine/ui/collectors_canvas.h"

#include <cmath>
#include <string_view>

namespace odl::ui {

namespace {

constexpr float box_y = 223.0F;
// How far the left edge of the box is from the middle of the screen.
constexpr float box_reach = 166.0F;
constexpr float title_y = box_y + 19.0F;
constexpr float name_y = box_y + 101.0F;
// The glyph of this character code is the cursor.
constexpr std::string_view cursor = "\x03";

} // namespace

void NameBox::add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float middle = std::trunc(layout.width / 2.0F);
    canvas.put(box, middle - box_reach, box_y);
    canvas.write_centred(font, title, middle, title_y);
    canvas.write_centred(font, state.name, middle, name_y);
    if (state.shows_cursor) {
        const float width = width_of(font, state.name);
        canvas.write(font, cursor, middle - std::trunc(width / 2.0F) + width + 1.0F, name_y);
    }
}

} // namespace odl::ui
