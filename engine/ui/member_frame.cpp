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

} // namespace

void MemberFrame::add(std::vector<Sprite>& sprites, const Member& member, float screen_width,
                      float screen_height) const {
    const float across = std::min(screen_width, screen_height * widest) / layout_width;
    const float down = screen_height / layout_height;
    // The left `width` texels of a piece. Each side of its rectangle on the screen is rounded by itself.
    const auto put = [&](const Piece& piece, float width) {
        sprites.push_back({texture.number,
                           {piece.source.x, piece.source.y, width, piece.source.height},
                           {std::round(piece.x * across), std::round(piece.y * down), std::round(width * across),
                            std::round(piece.source.height * down)},
                           Filter::Linear});
    };
    const auto bar = [&](const Piece& piece, int part, int all) {
        const auto full = static_cast<std::int64_t>(piece.source.width);
        const auto filled = all > 0 ? std::min(full * part / all, full) : 0;
        if (filled > 0) {
            put(piece, static_cast<float>(filled));
        }
    };

    put(frame, frame.source.width);
    bar(hit_point_bar, member.hit_points, member.most_hit_points);
    bar(mana_bar, member.mana, member.most_mana);
}

} // namespace odl::ui
