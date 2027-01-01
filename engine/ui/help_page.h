#pragma once

#include "engine/ui/item_frame.h"
#include "engine/ui/sprite.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace odl::ui {

// The help of the Collector's Edition (1.5C `004e8750`): docs/systems/ui/options.md#the-help-page.
struct HelpPage {
    struct Texts {
        std::uint32_t first;
        std::uint32_t count;
    };
    // Texts of D6STRING.DAT that every page begins with, and those of each page.
    static constexpr Texts head{6000, 2};
    static constexpr std::array<Texts, 10> pages{{{6002, 12},
                                                  {6015, 11},
                                                  {6026, 10},
                                                  {6036, 13},
                                                  {6049, 11},
                                                  {6060, 12},
                                                  {6072, 10},
                                                  {6082, 6},
                                                  {6088, 12},
                                                  {6100, 9}}};

    // Adds the sprites of a page with `lines`, in UTF-8, for a screen of `screen_width` by `screen_height` pixels.
    static void add(std::vector<Sprite>& sprites, const ItemFrame& frame, std::span<const std::string> lines,
                    float screen_width, float screen_height);
};

} // namespace odl::ui
