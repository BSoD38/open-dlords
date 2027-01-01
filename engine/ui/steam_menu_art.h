#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/steam_canvas.h"
#include "engine/ui/steam_layout.h"

#include <array>
#include <cstddef>
#include <vector>

namespace odl::ui {

// For what is not available.
inline constexpr Colour steam_grey{0.45F, 0.45F, 0.45F, 1.0F};

// The piece of the button that is at `row` of a menu of the Steam version, in texels of `SteamGameMenu::button_file`.
constexpr Rect steam_button_piece(std::size_t row, bool is_lit) {
    constexpr std::array tops{43.0F, 100.0F, 156.0F, 212.0F, 268.0F, 324.0F};
    return {is_lit ? 436.0F : 256.0F, tops.at(row), 169.0F, 52.0F};
}

// The backdrop of the main menu, with black strips at its sides on a wide screen. `white` is one opaque white texel.
inline void add_steam_backdrop(std::vector<Sprite>& sprites, const Texture& backdrop, const Texture& white,
                               float screen_width, float screen_height) {
    sprites.push_back({.texture = white.number,
                       .source = {0.0F, 0.0F, 1.0F, 1.0F},
                       .target = {0.0F, 0.0F, screen_width, screen_height},
                       .colour = {0.0F, 0.0F, 0.0F, 1.0F}});
    SteamCanvas(sprites, {screen_width, screen_height})
        .put(backdrop.number, {0.0F, 0.0F, SteamLayout::width, SteamLayout::height}, 0.0F, 0.0F);
}

} // namespace odl::ui
