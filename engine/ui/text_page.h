#pragma once

#include "engine/ui/item_frame.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace odl::ui {

// The page of the Collector's Edition for the quest log (1.5C `004e7940`) and for the text of an item (1.5C
// `004e7260`): docs/systems/ui/quests.md.
struct TextPage {
    // From the folder of the game. The pixels of pure green show nothing.
    static constexpr const char* cross_file = "interface/REDXBUTTON.bmp";
    static constexpr const char* lit_cross_file = "interface/REDXBUTTON_GLOW.bmp";
    // The slots of the bitmap fonts. That of the giver is also the one of `ItemFrame`.
    static constexpr std::size_t giver_font_slot = ItemFrame::text_font_slot;
    static constexpr std::size_t text_font_slot = 11;

    struct State {
        // In UTF-8, with their markers. Each starts on a line of its own, and the first line of all is the title.
        std::span<const std::string> texts;
        // The text of an item, and not the quest log.
        bool of_item = false;
        // How many lines below the title have left the page at its upper end.
        std::size_t scrolled = 0;
    };

    Texture cross;
    Texture lit_cross;
    Font giver_font;
    Font text_font;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels, with the pointer at `pointer_x`,
    // `pointer_y` of it.
    void add(std::vector<Sprite>& sprites, const State& state, const ItemFrame& frame, float pointer_x,
             float pointer_y, float screen_width, float screen_height) const;
    // In pixels of that screen.
    Rect cross_place(const State& state, float screen_width, float screen_height) const;
    bool is_on_the_cross(const State& state, float x, float y, float screen_width, float screen_height) const;
    // The highest `State::scrolled`, with the last line at the lower end of the page.
    std::size_t max_scroll(const State& state) const;
};

} // namespace odl::ui
