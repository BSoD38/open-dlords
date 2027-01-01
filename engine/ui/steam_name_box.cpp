#include "engine/ui/steam_name_box.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

#include <algorithm>

namespace odl::ui {

namespace {

// The piece in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect box{0.0F, 0.0F, 572.0F, 242.0F};
constexpr float box_x = 365.0F;
constexpr float box_y = 390.0F;
constexpr Rect field{507.0F, 488.0F, 266.0F, 40.0F};
constexpr float middle = SteamLayout::width / 2.0F;
constexpr float title_line = 460.0F;
constexpr float name_line = 509.0F;
constexpr std::string_view cursor = "<";

} // namespace

bool SteamNameBox::takes(std::string_view name) {
    return std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ';
    });
}

void SteamNameBox::add(std::vector<Sprite>& sprites, const State& state, float screen_width,
                       float screen_height) const {
    const SteamLayout layout(screen_width, screen_height);
    const SteamCanvas canvas(sprites, layout);
    canvas.put(texture.number, box, box_x, box_y);
    canvas.write_centred(title_font, PlayerFrame::shown_name(title), middle, title_line);
    add_steam_frame(sprites, layout, frame, white, field);
    canvas.write_centred(name_font, state.name, middle, name_line);
    if (state.shows_cursor) {
        const float end = middle - SteamCanvas::half_of(name_font, state.name) + width_of(name_font, state.name);
        canvas.write(name_font, cursor, end + 1.0F, name_line);
    }
}

} // namespace odl::ui
