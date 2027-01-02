#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/steam_canvas.h"
#include "engine/ui/steam_layout.h"

#include <algorithm>
#include <cstdint>

// What the frames of the player and of its target have in common, which one routine draws (steam `00503a90`). Their
// pieces are in texels of `PlayerFrame::texture_file`.
namespace odl::ui::steam_frame {

// The lines that the glyphs of the two texts stand on, in the layout.
inline constexpr float name_line = 61.0F;
inline constexpr float level_line = 125.0F;

// Both frames stay at the left edge of a wide screen.
inline SteamLayout left_aligned_layout(float screen_width, float screen_height) {
    SteamLayout layout(screen_width, screen_height);
    layout.margin = 0.0F;
    return layout;
}

// As much of `piece`, from its left edge, as `part` is of `all`.
inline void put_bar(const SteamCanvas& canvas, const Texture& texture, Rect piece, float x, float y, std::int64_t part,
                    std::int64_t all) {
    const auto full = static_cast<std::int64_t>(piece.width);
    piece.width = static_cast<float>(all > 0 ? std::min(full * part / all, full) : 0);
    if (piece.width > 0.0F) {
        canvas.put(texture.number, piece, x, y);
    }
}

// The drop of a poisoned creature, and to its left the skull of one that is afraid, in a row that ends at `end`.
inline void put_icons(const SteamCanvas& canvas, const Texture& texture, float end, bool poisoned, bool afraid) {
    constexpr Rect drop{455.0F, 160.0F, 13.0F, 18.0F};
    constexpr Rect skull{410.0F, 160.0F, 17.0F, 17.0F};
    constexpr float top = 73.0F;
    constexpr float gap = 3.0F;
    if (poisoned) {
        canvas.put(texture.number, drop, end - drop.width, top);
        end -= drop.width + gap;
    }
    if (afraid) {
        canvas.put(texture.number, skull, end - skull.width, top);
    }
}

} // namespace odl::ui::steam_frame
