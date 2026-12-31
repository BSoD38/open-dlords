#pragma once

#include "engine/ui/sprite.h"

#include <algorithm>
#include <cmath>

namespace odl::ui {

// How the Steam version puts its layout of 1,280 by 1,024 on a screen (steam `00460ef0`, `00461030`). The layout
// covers an area that is as high as the screen and no wider than 4:3.
struct SteamLayout {
    static constexpr float width = 1280.0F;
    static constexpr float height = 1024.0F;

    // The pixels of the screen that a pixel of the layout takes, across and down.
    float across;
    float down;
    // In pixels of the screen: how far the area is from the left edge of the screen when it is in the middle. A
    // part at the left edge of the screen leaves it out.
    float margin;

    SteamLayout(float screen_width, float screen_height) {
        const float area_width = std::min(screen_width, screen_height * 4.0F / 3.0F);
        across = area_width / width;
        down = screen_height / height;
        margin = std::trunc((screen_width - area_width) / 2.0F);
    }

    // Where a rectangle of the layout is on the screen. Each of its sides is rounded by itself.
    Rect on_screen(const Rect& place) const {
        return {std::round(place.x * across) + margin, std::round(place.y * down), std::round(place.width * across),
                std::round(place.height * down)};
    }
};

} // namespace odl::ui
