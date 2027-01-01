#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/steam_layout.h"
#include "engine/ui/text.h"

#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace odl::ui {

// Adds sprites at places in pixels of Steam's layout, which is in the middle of the screen.
class SteamCanvas {
public:
    SteamCanvas(std::vector<Sprite>& sprites, const SteamLayout& layout) : sprites_(&sprites), layout_(layout) {}

    void put(std::uint32_t texture, const Rect& source, float x, float y,
             const Colour& colour = {1.0F, 1.0F, 1.0F, 1.0F}) const {
        sprites_->push_back(
            {texture, source, layout_.on_screen({x, y, source.width, source.height}), Filter::Linear, colour});
    }
    // A line of text that stands on `y`.
    void write(const Font& font, std::string_view text, float x, float y,
               const Colour& colour = {1.0F, 1.0F, 1.0F, 1.0F}, float scale = 1.0F) const {
        add_text(*sprites_, font, text, x * layout_.across + layout_.margin, y * layout_.down, colour,
                 {layout_.across * scale, layout_.down * scale});
    }
    // With its middle at `x`, by a half of its width that is a whole number.
    void write_centred(const Font& font, std::string_view text, float x, float y,
                       const Colour& colour = {1.0F, 1.0F, 1.0F, 1.0F}) const {
        write(font, text, x - half_of(font, text), y, colour);
    }
    void write_ending(const Font& font, std::string_view text, float x, float y) const {
        write(font, text, x - width_of(font, text), y);
    }
    static float half_of(const Font& font, std::string_view text) { return std::trunc(width_of(font, text) / 2.0F); }

private:
    std::vector<Sprite>* sprites_;
    SteamLayout layout_;
};

} // namespace odl::ui
