#include "engine/ui/steam_heraldry_window.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

namespace odl::ui {

namespace {

using Kind = SteamHeraldryWindow::Spot::Kind;

// The pieces in texels of the textures, and the places in pixels of Steam's layout.
constexpr Rect panel{0.0F, 0.0F, 448.0F, 323.0F};
constexpr Rect window{416.0F, 241.0F, panel.width, panel.height};
constexpr Rect button_piece{256.0F, 43.0F, 169.0F, 52.0F};
constexpr Rect lit_button_piece{436.0F, 43.0F, 169.0F, 52.0F};
constexpr Rect button_place{492.0F, 491.0F, button_piece.width, button_piece.height};
constexpr float texts_middle = 568.0F;
constexpr std::size_t icons_in_a_row = 6;
constexpr float chosen_is_lower_by = 184.0F;
// Where the text of a heraldry ends, to the right and below.
constexpr float text_right = 1260.0F;
constexpr float text_bottom = 899.0F;

// Calls `use` with the number of each heraldry, and with the place of its icon.
template <typename Use>
void each_icon(const SteamHeraldryWindow::State& state, Use use) {
    for (std::size_t i = 0; i < state.offered.size(); ++i) {
        const auto icon = SteamClasses::heraldry_icon(state.offered[i]);
        use(state.offered[i], Rect{474.0F + 34.0F * static_cast<float>(i % icons_in_a_row),
                                   335.0F + 43.0F * static_cast<float>(i / icons_in_a_row), icon.width, icon.height});
    }
}

} // namespace

void SteamHeraldryWindow::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
                              const SteamItemFrame& frame, float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    const auto& worded = PlayerFrame::shown_name;
    canvas.put(texture.number, panel, window.x, window.y);
    canvas.write_centred(title_font, worded(title), texts_middle, 260.0F);
    canvas.write_centred(frame.fonts[hint_font_style], worded(hint), texts_middle, 301.0F);
    each_icon(state, [&](std::uint8_t number, const Rect& place) {
        auto icon = SteamClasses::heraldry_icon(number);
        icon.y += number == state.chosen ? chosen_is_lower_by : 0.0F;
        canvas.put(icons.number, icon, place.x, place.y);
    });

    const bool is_button_lit = lit == Spot{Kind::Done};
    canvas.put(button.number, is_button_lit ? lit_button_piece : button_piece, button_place.x, button_place.y);
    canvas.write_centred(frame.fonts[is_button_lit ? lit_word_font_style : word_font_style], worded(done_word), 575.0F,
                         517.0F);

    if (lit && lit->kind == Kind::Heraldry) {
        std::vector<FrameLine> lines;
        for (const auto& text : about.at(lit->number)) {
            lines.push_back({text, lines.empty() ? FrameLine::GoldTitle : FrameLine::Plain});
        }
        frame.add(sprites, lines, -text_right, -text_bottom, screen_width, screen_height);
    }
}

std::optional<SteamHeraldryWindow::Spot> SteamHeraldryWindow::pressed(const State& state, float x, float y,
                                                                      float screen_width, float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    if (!contains(window, across, down)) {
        return std::nullopt;
    }
    Spot found{contains(button_place, across, down) ? Kind::Done : Kind::Window};
    // The icons overlap by a pixel, which is the left one's.
    each_icon(state, [&](std::uint8_t number, const Rect& place) {
        if (found.kind == Kind::Window && contains(place, across, down)) {
            found = {Kind::Heraldry, number};
        }
    });
    return found;
}

} // namespace odl::ui
