#include "engine/ui/status_bar.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <span>

namespace odl::ui {

namespace {

// The height of the screen that the Collector's Edition lays its interface out on.
constexpr float layout_height = 600.0F;
constexpr double seconds_per_frame = 0.076;
// A full bar, without the two pixels that even the shortest one has.
constexpr std::int64_t full_bar = 124;

std::string file_of(const char* format, std::size_t number) {
    std::array<char, 48> name{};
    std::snprintf(name.data(), name.size(), format, number);
    return name.data();
}

} // namespace

std::string StatusBar::hit_point_frame_file(std::size_t frame) {
    return file_of("interface/Bar_HAnim_v2/Bar_HAnim%04zu.bmp", frame);
}

std::string StatusBar::experience_frame_file(std::size_t frame) {
    return file_of("interface/Bar_XPAnim_v2/Bar_XPAnim%04zu.bmp", frame);
}

std::string StatusBar::portrait_file(std::size_t body_type) {
    return file_of("interface/Portrait/Port_PC%02zu.bmp", body_type);
}

void StatusBar::add(std::vector<Sprite>& sprites, const Member& member, double seconds, float screen_height) const {
    const float scale = screen_height / layout_height;
    const auto filter = scale == std::floor(scale) ? Filter::Nearest : Filter::Linear;
    // The left `width` texels of a texture, with its top left corner at `x`, `y` of the layout.
    const auto put = [&](const Texture& texture, float width, float x, float y) {
        sprites.push_back({texture.number,
                           {0.0F, 0.0F, width, texture.height},
                           {x * scale, y * scale, width * scale, texture.height * scale},
                           filter});
    };
    const auto put_full = [&](const Texture& texture, float x, float y) { put(texture, texture.width, x, y); };
    const auto frame_count = static_cast<std::size_t>(std::max(seconds, 0.0) / seconds_per_frame);
    // A bar that has `part` of `all`, with the frames of its animation.
    const auto bar = [&](std::int64_t part, std::int64_t all, std::span<const Texture> frames, float y) {
        const auto filled = all > 0 ? std::min(part * full_bar / all, full_bar) : 0;
        if (filled > 0) {
            put(frames[frame_count % frames.size()], static_cast<float>(filled + 2), 47.0F, y);
        }
    };

    put_full(background, 0.0F, 0.0F);
    if (const auto portrait = portraits.find(member.body_type); portrait != portraits.end()) {
        put_full(portrait->second, 6.0F, 6.0F);
    }
    // The name is cut to what fits in 122 pixels and centred on 114, by a half that is a whole number.
    const auto name = member.name.substr(0, count_fitting(name_font, member.name, 122.0F));
    const float name_x = 114.0F - std::trunc(width_of(name_font, name) / 2.0F);
    add_text(sprites, name_font, name, name_x * scale, 6.0F * scale, {1.0F, 1.0F, 1.0F, 1.0F}, {scale, scale});
    bar(member.hit_points, member.most_hit_points, hit_points, 26.0F);
    bar(std::int64_t{member.experience} - member.experience_of_level,
        std::int64_t{member.experience_of_next_level} - member.experience_of_level, experience, 39.0F);
    if (member.poisoned) {
        put_full(poison, 157.0F, 30.0F);
    }
}

} // namespace odl::ui
