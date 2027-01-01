#include "engine/ui/steam_loot_window.h"

#include "engine/ui/marked_text.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

#include <algorithm>

namespace odl::ui {

namespace {

using Kind = SteamLootWindow::Spot::Kind;

// The pieces in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect panel{0.0F, 0.0F, 247.0F, 315.0F};
constexpr Rect lit_cross{109.0F, 339.0F, 17.0F, 17.0F};
constexpr Rect lit_arrow_back{172.0F, 337.0F, 24.0F, 17.0F};
constexpr Rect lit_arrow_on{200.0F, 337.0F, 24.0F, 17.0F};
constexpr Rect button{20.0F, 393.0F, 123.0F, 24.0F};
constexpr Rect lit_button{20.0F, 364.0F, 123.0F, 24.0F};
constexpr Rect window{837.0F, 355.0F, panel.width, panel.height};
constexpr Rect cross_place{window.x + 209.0F, window.y + 9.0F, lit_cross.width, lit_cross.height};
constexpr Rect back_place{window.x + 172.0F, window.y + 287.0F, lit_arrow_back.width, lit_arrow_back.height};
constexpr Rect on_place{window.x + 200.0F, window.y + 287.0F, lit_arrow_on.width, lit_arrow_on.height};
constexpr Rect button_place{window.x + 21.0F, window.y + 284.0F, button.width, button.height};
constexpr Rect first_item{window.x + 22.0F, window.y + 34.0F, 52.0F, 52.0F};
constexpr float row_step = 60.0F;
// Of the texture of the highlights, 1 pixel inside the slot.
constexpr Rect lit_square{90.0F, 63.0F, 50.0F, 50.0F};
constexpr float text_left = window.x + 78.0F;
constexpr float name_width = 146.0F;
// Below the top of the icon.
constexpr float name_line = 13.0F;
constexpr float second_name_line = 27.0F;
constexpr float value_line = 46.0F;

// Calls `use` with the index and the place of each item on the page.
template <typename Use>
void for_each_item(const SteamLootWindow::State& state, Use use) {
    const std::size_t first = state.page * SteamLootWindow::rows_on_a_page;
    for (std::size_t i = first; i < std::min(state.rows.size(), first + SteamLootWindow::rows_on_a_page); ++i) {
        if (state.rows[i]) {
            use(i, SteamLootWindow::item_place(i - first));
        }
    }
}

} // namespace

std::size_t SteamLootWindow::page_count(std::size_t rows) { return (rows + rows_on_a_page - 1) / rows_on_a_page; }

Rect SteamLootWindow::item_place(std::size_t row) {
    return {first_item.x, first_item.y + row_step * static_cast<float>(row), first_item.width, first_item.height};
}

void SteamLootWindow::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
                          float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    // Steam `004a2210`: a capital at the start of each word.
    const auto& worded = PlayerFrame::shown_name;
    canvas.put(texture.number, panel, window.x, window.y);
    canvas.write_centred(title_font, worded(state.name), window.x + 114.0F, window.y + 18.0F);

    for_each_item(state, [&](std::size_t i, const Rect& place) {
        const auto& item = *state.rows[i];
        if (item.icon) {
            canvas.put(item.icon->texture, item.icon->source, place.x, place.y);
        }
        if (lit == Spot{Kind::Item, i}) {
            canvas.put(highlight.number, lit_square, place.x + 1.0F, place.y + 1.0F);
        }
        const auto name = worded(item.name);
        const auto lines = wrapped(name_font, name, name_width);
        if (!lines.empty()) {
            canvas.write(name_font, lines.front(), text_left, place.y + name_line);
        }
        if (lines.size() > 1) {
            // However long the rest is, it is one line.
            const auto rest = static_cast<std::size_t>(lines[1].data() - name.data());
            canvas.write(name_font, std::string_view(name).substr(rest), text_left, place.y + second_name_line);
        }
        if (item.value) {
            canvas.write(value_font, std::to_string(*item.value) + ' ' + worded(gold_word), text_left,
                         place.y + value_line);
        }
    });

    if (lit == Spot{Kind::PageBack}) {
        canvas.put(texture.number, lit_arrow_back, back_place.x, back_place.y);
    } else if (lit == Spot{Kind::PageOn}) {
        canvas.put(texture.number, lit_arrow_on, on_place.x, on_place.y);
    } else if (lit == Spot{Kind::Cross}) {
        canvas.put(texture.number, lit_cross, cross_place.x, cross_place.y);
    }
    const bool is_button_lit = lit == Spot{Kind::TakeAll};
    canvas.put(texture.number, is_button_lit ? lit_button : button, button_place.x, button_place.y);
    canvas.write_centred(is_button_lit ? name_font : title_font, worded(take_all_word), window.x + 82.0F,
                         window.y + 300.0F);
}

std::optional<SteamLootWindow::Spot> SteamLootWindow::pressed(const State& state, float x, float y, float screen_width,
                                                              float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    if (!contains(window, across, down)) {
        return std::nullopt;
    }
    Spot found{Kind::Window};
    for_each_item(state, [&](std::size_t i, const Rect& place) {
        if (contains(place, across, down)) {
            found = {Kind::Item, i};
        }
    });
    if (contains(back_place, across, down)) {
        found = {Kind::PageBack};
    } else if (contains(on_place, across, down)) {
        found = {Kind::PageOn};
    } else if (contains(button_place, across, down)) {
        found = {Kind::TakeAll};
    } else if (contains(cross_place, across, down)) {
        found = {Kind::Cross};
    }
    return found;
}

} // namespace odl::ui
