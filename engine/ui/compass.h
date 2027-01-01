#pragma once

#include "engine/ui/sprite.h"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace odl::ui {

// The compass of the Collector's Edition, at the top right of the screen (1.5C `004332e0`).
struct Compass {
    static constexpr std::size_t needle_count = 32;
    // From the folder of the game. The dial has the pixels of pure green for what shows nothing, and the needles
    // have none.
    static constexpr const char* dial_file = "compass/DLCompassDial_mask.bmp";
    static std::string needle_file(std::size_t number);

    Texture dial;
    // Clockwise from north.
    std::array<Texture, needle_count> needles{};

    // Adds its sprites for a player that faces along `heading`: 0 is north and 256 is east, 1024 being a full turn.
    void add(std::vector<Sprite>& sprites, float heading, float screen_width, float screen_height) const;
};

} // namespace odl::ui
