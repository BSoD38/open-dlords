#pragma once

#include "engine/formats/image.h"
#include "engine/ui/sprite.h"

#include <cstddef>
#include <string>

namespace odl::ui {

// Makes the icon at `place` of `image` grey and three quarters as bright, but for 4 texels along its edges (steam
// `004195d0`).
void make_grey(formats::Image& image, const Rect& place);

// Where the Steam version has the icons of its items: on three atlases, each a grid of icons in the order of their
// numbers (steam `004f8050`). The pixels of pure green show nothing.
struct SteamItemIcons {
    static constexpr std::size_t page_count = 3;
    // The records of the items name the icons 0 to 670, as the icon table of the Collector's Edition has them.
    static constexpr std::size_t icon_count = 671;
    static constexpr std::size_t icons_on_a_page = 252;
    static constexpr std::size_t icons_in_a_row = 18;
    // From the folder of the game. `page` is from 0.
    static std::string page_file(std::size_t page) {
        return "interface_DL2012/ICONS_DL2012_MASTER_V0_Page_" + std::to_string(page + 1) + ".bmp";
    }

    struct Place {
        // From 0.
        std::size_t page = 0;
        // In texels of the page.
        Rect source;
    };
    static constexpr Place place(std::size_t icon) {
        constexpr float step = 54.0F;
        constexpr float inset = 2.0F;
        constexpr float side = 52.0F;
        const std::size_t cell = icon % icons_on_a_page;
        return {icon / icons_on_a_page,
                {static_cast<float>(cell % icons_in_a_row) * step + inset,
                 static_cast<float>(cell / icons_in_a_row) * step + inset, side, side}};
    }
    // A page with its icons in grey, for an item that is on the pointer.
    static formats::Image greyed(formats::Image page);
};

} // namespace odl::ui
