#include "engine/ui/item_icons.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace odl::ui {

void make_grey(formats::Image& image, const Rect& place) {
    constexpr std::size_t edge = 4;
    constexpr float brightness = 0.75F;
    const auto end_of = [](float start, float length, std::size_t most) {
        return std::min(static_cast<std::size_t>(start + length) - edge, most);
    };
    const auto end_x = end_of(place.x, place.width, image.width);
    const auto end_y = end_of(place.y, place.height, image.height);
    for (std::size_t y = static_cast<std::size_t>(place.y) + edge; y < end_y; ++y) {
        for (std::size_t x = static_cast<std::size_t>(place.x) + edge; x < end_x; ++x) {
            const auto colour = std::span(image.rgba).subspan((y * image.width + x) * 4, 3);
            const int sum = std::to_integer<int>(colour[0]) + std::to_integer<int>(colour[1]) +
                            std::to_integer<int>(colour[2]);
            const float grey = std::round(static_cast<float>(sum) / 3.0F) * brightness;
            std::ranges::fill(colour, static_cast<std::byte>(std::lround(grey)));
        }
    }
}

formats::Image SteamItemIcons::greyed(formats::Image page) {
    for (std::size_t icon = 0; icon < icons_on_a_page; ++icon) {
        make_grey(page, place(icon).source);
    }
    return page;
}

} // namespace odl::ui
