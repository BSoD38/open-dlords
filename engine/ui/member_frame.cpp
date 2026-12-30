#include "engine/ui/member_frame.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace odl::ui {

namespace {

// The screen that the Steam version lays its interface out on. A screen that is wider than 4:3 keeps the layout
// 4:3, and this part at its left edge (steam `00460ef0`).
constexpr float layout_width = 1280.0F;
constexpr float layout_height = 1024.0F;
constexpr float widest = 4.0F / 3.0F;

// In texels of the texture, and where its top left corner goes in the layout.
struct Piece {
    Rect source;
    float x;
    float y;
};
constexpr Piece frame{{9.0F, 5.0F, 275.0F, 121.0F}, 12.0F, 16.0F};
constexpr Piece hit_point_bar{{328.0F, 41.0F, 152.0F, 10.0F}, 113.0F, 70.0F};
constexpr Piece mana_bar{{328.0F, 55.0F, 152.0F, 10.0F}, 113.0F, 84.0F};
constexpr Piece experience_bar{{328.0F, 158.0F, 38.0F, 11.0F}, 37.0F, 117.0F};
// The icons are in a row that ends at `icons_end`, each `between_icons` to the left of the one before.
constexpr Rect poison_icon{455.0F, 160.0F, 13.0F, 18.0F};
constexpr Rect fear_icon{410.0F, 160.0F, 17.0F, 17.0F};
constexpr float icons_end = 259.0F;
constexpr float icons_y = 73.0F;
constexpr float between_icons = 3.0F;

} // namespace

void MemberFrame::add(std::vector<Sprite>& sprites, const Member& member, float screen_width,
                      float screen_height) const {
    const float across = std::min(screen_width, screen_height * widest) / layout_width;
    const float down = screen_height / layout_height;
    // `source` with its top left corner at `x`, `y` of the layout. Each side of its rectangle on the screen is
    // rounded by itself.
    const auto put = [&](const Rect& source, float x, float y) {
        sprites.push_back({texture.number,
                           source,
                           {std::round(x * across), std::round(y * down), std::round(source.width * across),
                            std::round(source.height * down)},
                           Filter::Linear});
    };
    const auto bar = [&](const Piece& piece, std::int64_t part, std::int64_t all) {
        const auto full = static_cast<std::int64_t>(piece.source.width);
        const auto filled = all > 0 ? std::min(full * part / all, full) : 0;
        if (filled > 0) {
            put({piece.source.x, piece.source.y, static_cast<float>(filled), piece.source.height}, piece.x, piece.y);
        }
    };
    float end = icons_end;
    const auto icon = [&](const Rect& source) {
        put(source, end - source.width, icons_y);
        end -= source.width + between_icons;
    };

    put(frame.source, frame.x, frame.y);
    bar(hit_point_bar, member.hit_points, member.most_hit_points);
    bar(mana_bar, member.mana, member.most_mana);
    bar(experience_bar, std::int64_t{member.experience} - member.experience_of_level,
        std::int64_t{member.experience_of_next_level} - member.experience_of_level);
    if (member.poisoned) {
        icon(poison_icon);
    }
    if (member.afraid) {
        icon(fear_icon);
    }
}

} // namespace odl::ui
