#pragma once

#include "engine/ui/collectors_canvas.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace odl::ui {

// The ten slots with saved games that the menu in play and the load screen of the Collector's Edition have (1.5C
// `0052c0e0`, `0052c1b0`): docs/systems/ui/menus.md#the-menu-of-the-collectors-edition.
struct SaveSlots {
    static constexpr std::size_t count = 10;
    // The slot of the bitmap font.
    static constexpr std::size_t font_slot = 1;

    struct SavedGame {
        // In UTF-8.
        std::string name{};
        std::string date{};
        std::string hero{};
        // Of any size. Black without one.
        Texture picture{};
    };

    // The first five are at the left. Empty for a slot without a saved game.
    std::array<std::optional<SavedGame>, count> slots{};
    std::size_t chosen = 0;

    // The slot at `x`, `y`, in pixels of the layout. `middle` is that of the screen, across.
    static std::optional<std::size_t> at(float middle, float x, float y);
    // `white` is a texture of one opaque white texel. `has_shade` puts black at half strength under the texts.
    void add(const CollectorsCanvas& canvas, const Texture& white, const Font& font, float middle,
             bool has_shade) const;
};

} // namespace odl::ui
