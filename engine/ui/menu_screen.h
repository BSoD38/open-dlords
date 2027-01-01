#pragma once

#include "engine/ui/collectors_canvas.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace odl::ui {

// The buttons that the menus of the Collector's Edition have in the middle, one below the other. `middle` is that of
// the screen, across, in pixels of the layout.
inline Rect menu_button_place(std::size_t button, float middle = CollectorsScreen::layout_width / 2.0F) {
    return {middle - 43.0F, 302.0F + 30.0F * static_cast<float>(button), 93.0F, 23.0F};
}

inline void add_menu_button(const CollectorsCanvas& canvas, const Rect& place, const Texture& button, const Font& font,
                            std::string_view word) {
    canvas.put(button, place.x, place.y);
    canvas.write_centred(font, word, place.x + std::trunc(place.width / 2.0F), place.y + 5.0F);
}

// The lines at the foot of a menu that covers the game, of which the first is its title. There is room for four.
inline void add_menu_lines(const CollectorsCanvas& canvas, const Font& title_font, const Font& font,
                           std::span<const std::string> lines) {
    constexpr std::array<float, 4> tops{531.0F, 557.0F, 569.0F, 581.0F};
    for (std::size_t line = 0; line < lines.size(); ++line) {
        canvas.write_centred(line == 0 ? title_font : font, lines[line], 405.0F, tops.at(line));
    }
}

} // namespace odl::ui
