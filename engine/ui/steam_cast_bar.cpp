#include "engine/ui/steam_cast_bar.h"

#include "engine/formats/text.h"
#include "engine/ui/steam_canvas.h"

#include <cmath>
#include <string>

namespace odl::ui {

namespace {

// The pieces in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect frame{2.0F, 2.0F, 232.0F, 28.0F};
constexpr Rect bar{5.0F, 36.0F, 226.0F, 22.0F};
constexpr Rect bar_end{4.0F, 63.0F, 15.0F, 32.0F};
constexpr float left = 524.0F;
constexpr float top = 869.0F;
// The bar goes this much on under its end.
constexpr float under_the_end = 6.0F;
constexpr float max_filled = 214.0F;

// Steam `004a2140`. The letters are those of the character codes of the game.
std::string with_small_letters(std::string_view text) {
    std::string small;
    while (!text.empty()) {
        const char32_t code = formats::take_code_point(text);
        const bool is_capital = (code >= 'A' && code <= 'Z') || (code >= 0xC0 && code <= 0xDE);
        formats::append_utf8(small, is_capital ? code + 0x20 : code);
    }
    return small;
}

} // namespace

void SteamCastBar::add(std::vector<Sprite>& sprites, std::string_view spell, float done, float screen_width,
                       float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    const float filled = std::trunc(max_filled * done);
    canvas.put(texture.number, frame, left, top);
    if (filled > 0.0F) {
        canvas.put(texture.number, {bar.x, bar.y, filled + under_the_end, bar.height}, left + 3.0F, top + 3.0F);
    }
    const auto name = with_small_letters(spell);
    canvas.write(name_font, name, left + std::trunc((bar.width - width_of(name_font, name)) / 2.0F), top + 15.0F);
    if (filled > 0.0F) {
        canvas.put(texture.number, bar_end, left + filled + 2.0F, top - 3.0F);
    }
}

} // namespace odl::ui
