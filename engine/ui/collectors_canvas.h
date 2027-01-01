#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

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

// Adds sprites at places in pixels of that layout.
class CollectorsCanvas {
public:
    CollectorsCanvas(std::vector<Sprite>& sprites, const CollectorsLayout& layout)
        : sprites_(&sprites), scale_(layout.scale),
          filter_(layout.scale == std::floor(layout.scale) ? Filter::Nearest : Filter::Linear) {}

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
    void write(const Font& font, std::string_view text, float x, float y) const {
        add_text(*sprites_, font, text, x * scale_, y * scale_, {1.0F, 1.0F, 1.0F, 1.0F}, {scale_, scale_});
    }
    // With its middle at `x`, by a half of its width that is a whole number.
    void write_centred(const Font& font, std::string_view text, float x, float y) const {
        write(font, text, x - std::trunc(width_of(font, text) / 2.0F), y);
    }
    void write_ending(const Font& font, std::string_view text, float x, float y) const {
        write(font, text, x - width_of(font, text), y);
    }

private:
    Rect on_screen(const Rect& place) const {
        return {place.x * scale_, place.y * scale_, place.width * scale_, place.height * scale_};
    }

    std::vector<Sprite>* sprites_;
    float scale_;
    Filter filter_;
};

} // namespace odl::ui
