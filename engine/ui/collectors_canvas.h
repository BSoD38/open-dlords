#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

namespace odl::ui {

// How the Collector's Edition puts the layout of its pages on a screen: it is 600 high, and as wide as the screen has
// room for.
struct CollectorsLayout {
    static constexpr float height = 600.0F;

    // The pixels of the screen that a pixel of the layout takes.
    float scale;
    // Of the screen, in pixels of the layout.
    float width;

    CollectorsLayout(float screen_width, float screen_height)
        : scale(screen_height / height), width(std::trunc(screen_width / scale)) {}
};

// Where the layout of 800 by 600 of the menus is that cover the game: whole, and in the middle of the screen.
struct CollectorsScreen {
    static constexpr float layout_width = 800.0F;

    // The size of the screen and the corner of the layout, in pixels of the screen.
    float width;
    float height;
    float scale;
    float left;
    float top;

    CollectorsScreen(float screen_width, float screen_height)
        : width(screen_width), height(screen_height),
          scale(std::min(screen_width / layout_width, screen_height / CollectorsLayout::height)),
          left(std::floor((screen_width - layout_width * scale) / 2.0F)),
          top(std::floor((screen_height - CollectorsLayout::height * scale) / 2.0F)) {}

    // From pixels of the screen to those of the layout.
    float across(float x) const { return (x - left) / scale; }
    float down(float y) const { return (y - top) / scale; }
};

inline constexpr Colour white_text{1.0F, 1.0F, 1.0F, 1.0F};
// The text of something in those menus that is not available.
inline constexpr Colour grey_text{0.5F, 0.5F, 0.5F, 1.0F};

// Adds sprites at places in pixels of such a layout.
class CollectorsCanvas {
public:
    CollectorsCanvas(std::vector<Sprite>& sprites, const CollectorsLayout& layout)
        : CollectorsCanvas(sprites, layout.scale, 0.0F, 0.0F) {}
    static CollectorsCanvas on(std::vector<Sprite>& sprites, const CollectorsScreen& screen) {
        return {sprites, screen.scale, screen.left, screen.top};
    }

    void put(const Region& region, float x, float y) const {
        const auto& source = region.source;
        sprites_->push_back({region.texture, source, on_screen({x, y, source.width, source.height}), filter_});
    }
    void put(const Texture& texture, float x, float y) const {
        put(Region{texture.number, {0.0F, 0.0F, texture.width, texture.height}}, x, y);
    }
    // All of the texture over `place`, whatever its size.
    void stretch(const Texture& texture, const Rect& place) const {
        sprites_->push_back({texture.number, {0.0F, 0.0F, texture.width, texture.height}, on_screen(place),
                             Filter::Linear});
    }
    // `white` is a texture of one opaque white texel.
    void fill(const Texture& white, const Rect& place, const Colour& colour) const {
        sprites_->push_back({white.number, {0.0F, 0.0F, 1.0F, 1.0F}, on_screen(place), Filter::Nearest, colour});
    }
    // The edge of `place`, `thickness` wide, on the inside.
    void outline(const Texture& white, const Rect& place, float thickness, const Colour& colour) const {
        const auto& [x, y, width, height] = place;
        fill(white, {x, y, width, thickness}, colour);
        fill(white, {x, y + height - thickness, width, thickness}, colour);
        fill(white, {x, y, thickness, height}, colour);
        fill(white, {x + width - thickness, y, thickness, height}, colour);
    }
    void write(const Font& font, std::string_view text, float x, float y, const Colour& colour = white_text) const {
        add_text(*sprites_, font, text, left_ + x * scale_, top_ + y * scale_, colour, {scale_, scale_});
    }
    // With its middle at `x`, by a half of its width that is a whole number.
    void write_centred(const Font& font, std::string_view text, float x, float y,
                       const Colour& colour = white_text) const {
        write(font, text, x - std::trunc(width_of(font, text) / 2.0F), y, colour);
    }
    // A name that the player types, centred at `x`, with the cursor after it.
    void write_typed(const Font& font, std::string_view name, bool shows_cursor, float x, float y) const {
        // The glyph of this character code is the cursor.
        constexpr std::string_view cursor = "\x03";
        write_centred(font, name, x, y);
        if (shows_cursor) {
            const float width = width_of(font, name);
            write(font, cursor, x - std::trunc(width / 2.0F) + width + 1.0F, y);
        }
    }
    void write_ending(const Font& font, std::string_view text, float x, float y,
                      const Colour& colour = white_text) const {
        write(font, text, x - width_of(font, text), y, colour);
    }

private:
    CollectorsCanvas(std::vector<Sprite>& sprites, float scale, float left, float top)
        : sprites_(&sprites), scale_(scale), left_(left), top_(top),
          filter_(scale == std::floor(scale) ? Filter::Nearest : Filter::Linear) {}

    Rect on_screen(const Rect& place) const {
        return {left_ + place.x * scale_, top_ + place.y * scale_, place.width * scale_, place.height * scale_};
    }

    std::vector<Sprite>* sprites_;
    float scale_;
    // Where the layout starts, in pixels of the screen.
    float left_;
    float top_;
    Filter filter_;
};

// The backdrop of a menu that covers the game, with black beside it. `white` is a texture of one opaque white texel.
inline void add_backdrop(std::vector<Sprite>& sprites, const CollectorsScreen& screen, const Texture& white,
                         const Texture& backdrop) {
    sprites.push_back({.texture = white.number,
                       .source = {0.0F, 0.0F, 1.0F, 1.0F},
                       .target = {0.0F, 0.0F, screen.width, screen.height},
                       .colour = {0.0F, 0.0F, 0.0F, 1.0F}});
    CollectorsCanvas::on(sprites, screen).put(backdrop, 0.0F, 0.0F);
}

} // namespace odl::ui
