#include "engine/ui/item_icons.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

namespace odl::ui {

formats::Image SteamItemIcons::greyed(formats::Image page) {
    constexpr std::size_t step = 54;
    constexpr std::size_t edge = 6;
    constexpr float brightness = 0.75F;
    const auto is_inside = [](std::size_t at) { return at % step >= edge && at % step < step - 4; };
    for (std::size_t pixel = 0; pixel < page.rgba.size() / 4; ++pixel) {
        if (!is_inside(pixel % page.width) || !is_inside(pixel / page.width)) {
            continue;
        }
        const auto colour = std::span(page.rgba).subspan(pixel * 4, 3);
        const int sum = std::to_integer<int>(colour[0]) + std::to_integer<int>(colour[1]) +
                        std::to_integer<int>(colour[2]);
        const float grey = std::round(static_cast<float>(sum) / 3.0F) * brightness;
        std::ranges::fill(colour, static_cast<std::byte>(std::lround(grey)));
    }
    return page;
}

} // namespace odl::ui
