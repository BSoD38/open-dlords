#include "engine/ui/status_bar.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace odl::ui {

namespace {

// The height of the screen that the Collector's Edition lays its interface out on.
constexpr float layout_height = 600.0F;
constexpr double seconds_per_frame = 0.076;
// A full bar, without the two pixels that even the shortest one has.
constexpr int full_bar = 124;
constexpr float bar_x = 47.0F;
constexpr float bar_y = 26.0F;

} // namespace

std::string StatusBar::hit_point_frame_file(std::size_t frame) {
    std::array<char, 48> name{};
    std::snprintf(name.data(), name.size(), "interface/Bar_HAnim_v2/Bar_HAnim%04zu.bmp", frame);
    return name.data();
}

void StatusBar::add(std::vector<Sprite>& sprites, int points, int most_points, double seconds,
                    float screen_height) const {
    const float scale = screen_height / layout_height;
    const auto filter = scale == std::floor(scale) ? Filter::Nearest : Filter::Linear;
    // The left `width` texels of a texture, with its top left corner at `x`, `y` of the layout.
    const auto put = [&](const Texture& texture, float width, float x, float y) {
        sprites.push_back({texture.number,
                           {0.0F, 0.0F, width, texture.height},
                           {x * scale, y * scale, width * scale, texture.height * scale},
                           filter});
    };
    put(background, background.width, 0.0F, 0.0F);
    const int filled = most_points > 0 ? std::min(points * full_bar / most_points, full_bar) : 0;
    if (filled > 0) {
        const auto frame = static_cast<std::size_t>(std::max(seconds, 0.0) / seconds_per_frame) % hit_point_frames;
        put(hit_points[frame], static_cast<float>(filled + 2), bar_x, bar_y);
    }
}

} // namespace odl::ui
