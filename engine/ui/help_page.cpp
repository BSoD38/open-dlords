#include "engine/ui/help_page.h"

#include "engine/ui/collectors_canvas.h"

#include <cmath>

namespace odl::ui {

void HelpPage::add(std::vector<Sprite>& sprites, const ItemFrame& frame, std::span<const std::string> lines,
                   float screen_width, float screen_height) {
    constexpr float line_height = 15.0F;
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float middle = std::trunc(layout.width / 2.0F);
    frame.add_frame(canvas, {middle - 316.0F, 64.0F, 600.0F, 290.0F}, {}, 1.0F);
    float y = 80.0F;
    for (const auto& line : lines) {
        canvas.write(frame.text_font, line, middle - 300.0F, y);
        y += line_height;
    }
}

} // namespace odl::ui
