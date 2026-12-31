#include "engine/ui/pack_page.h"

#include <algorithm>

namespace odl::ui {

namespace {

constexpr float from_the_right_edge = 355.0F;
constexpr float page_y = 32.0F;
constexpr float icons_x = 104.0F;
constexpr float icons_y = 90.0F;
constexpr float icon_step = 71.0F;
constexpr float tabs_x = 9.0F;
constexpr float tabs_y = 95.0F;
constexpr float tab_step = 27.0F;
// TRADE, which leaves its row empty.
constexpr std::size_t tab_never_shown = 5;
constexpr Rect cross{315.0F, 48.0F, 26.0F, 22.0F};
constexpr float arrows_x = 318.0F;
constexpr float up_y = 87.0F;
constexpr float down_y = 431.0F;
constexpr float skull_x = 323.0F;
constexpr float track_y = 103.0F;
constexpr int track = 311;
constexpr float lit_seconds = 0.2F;

int max_row(std::size_t count) {
    constexpr int shown = static_cast<int>(PackPage::shown_at_once);
    const int over = static_cast<int>(count) - shown;
    return over > 0 ? (over - 1) / static_cast<int>(PackPage::icons_in_a_row) + 1 : 0;
}

// The length of the track that is of one row.
int row_length(int last_row) { return last_row > 0 ? std::max(track / last_row, 1) : 0; }

float left_edge(const CollectorsLayout& layout) { return layout.width - from_the_right_edge; }

template <typename Use>
void each_tab(const PackPage& page, float left, Use use) {
    for (std::size_t number = 0; number < PackPage::tab_count; ++number) {
        if (number != tab_never_shown) {
            use(number, Rect{left + tabs_x, tabs_y + tab_step * static_cast<float>(number), page.tab.width,
                             page.tab.height});
        }
    }
}

// Calls `use` with the index of each icon that shows, and with its place.
template <typename Use>
void each_icon(const PackPage::State& state, float left, Use use) {
    const std::size_t first = static_cast<std::size_t>(std::max(state.scroll.row, 0)) * PackPage::icons_in_a_row;
    const std::size_t end = std::min(first + PackPage::shown_at_once, state.icons.size());
    for (std::size_t index = first; index < end; ++index) {
        const auto column = static_cast<float>((index - first) % PackPage::icons_in_a_row);
        const auto row = static_cast<float>((index - first) / PackPage::icons_in_a_row);
        const auto& icon = state.icons[index];
        use(index, Rect{left + icons_x + icon_step * column, icons_y + icon_step * row, icon.width(), icon.height()});
    }
}

} // namespace

void PackScroll::fit(std::size_t count) {
    const int last = max_row(count);
    row = std::clamp(row, 0, last);
    const int length = row_length(last);
    const int end = last == 0 ? 0 : row == last ? track + 1 : (row + 1) * length;
    if (skull < row * length || skull >= end) {
        skull = std::min(row * length, track);
    }
}

void PackScroll::up(std::size_t count) {
    up_lit = lit_seconds;
    turn_the_wheel(1, count);
}

void PackScroll::down(std::size_t count) {
    down_lit = lit_seconds;
    turn_the_wheel(-1, count);
}

void PackScroll::turn_the_wheel(int steps, std::size_t count) {
    row -= steps;
    fit(count);
}

void PackScroll::drag(float y, std::size_t count) {
    if (const int last = max_row(count); last > 0) {
        skull = static_cast<int>(std::clamp(y - track_y, 0.0F, static_cast<float>(track)));
        row = skull / row_length(last);
        fit(count);
    }
}

void PackScroll::advance(float seconds) {
    up_lit = std::max(up_lit - seconds, 0.0F);
    down_lit = std::max(down_lit - seconds, 0.0F);
}

std::optional<PackPage::Spot> PackPage::under(const State& state, float x, float y, float screen_width,
                                              float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const float left = left_edge(layout);
    const float across = x / layout.scale;
    const float down_the_page = y / layout.scale;
    std::optional<Spot> found;
    const auto look = [&](Spot::Kind kind, std::size_t index, const Rect& place) {
        if (!found && contains(place, across, down_the_page)) {
            found = Spot{kind, index};
        }
    };
    if (state.is_covered) {
        return found;
    }
    const auto along = static_cast<float>(state.scroll.skull);
    look(Spot::Kind::Cross, 0, {left + cross.x, cross.y, cross.width, cross.height});
    look(Spot::Kind::Skull, 0, {left + arrows_x + 3.0F, track_y - 1.0F + along, 14.0F, 15.0F});
    look(Spot::Kind::Up, 0, {left + arrows_x, up_y, up.width, up.height + along});
    look(Spot::Kind::Down, 0,
         {left + arrows_x, track_y + 15.0F + along, down.width, down.height + static_cast<float>(track + 2) - along});
    if (!state.for_a_lock) {
        each_tab(*this, left, [&](std::size_t number, const Rect& place) { look(Spot::Kind::Tab, number, place); });
    }
    each_icon(state, left, [&](std::size_t index, const Rect& place) { look(Spot::Kind::Icon, index, place); });
    return found;
}

void PackPage::add(std::vector<Sprite>& sprites, const State& state, float x, float y, float screen_width,
                   float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float left = left_edge(layout);
    canvas.put(page, left, page_y);
    canvas.write(label_font, gold_word, left + 135.0F, 458.0F);
    canvas.write_ending(value_font, std::to_string(state.gold), left + 280.0F, 458.0F);
    canvas.write_centred(value_font, titles.at(state.tab), left + 208.0F, 65.0F);
    each_tab(*this, left, [&](std::size_t number, const Rect& place) {
        canvas.put(number == state.tab ? open_tab : tab, place.x, place.y);
        canvas.write_centred(value_font, captions[number], place.x + std::trunc(place.width / 2.0F), place.y + 6.0F);
    });
    each_icon(state, left, [&](std::size_t index, const Rect& place) {
        state.icons[index].add(canvas, white, place.x, place.y);
    });
    if (state.scroll.up_lit > 0.0F) {
        canvas.put(up, left + arrows_x, up_y);
    }
    if (state.scroll.down_lit > 0.0F) {
        canvas.put(down, left + arrows_x, down_y);
    }
    canvas.put(skull, left + skull_x, track_y + static_cast<float>(state.scroll.skull));
    if (under(state, x, y, screen_width, screen_height) == Spot{Spot::Kind::Cross}) {
        canvas.put(lit_cross, left + cross.x + 2.0F, cross.y + 1.0F);
    }
}

Rect PackPage::place_of(const State& state, std::size_t index, float screen_width, float screen_height) {
    Rect found;
    each_icon(state, left_edge(CollectorsLayout(screen_width, screen_height)),
              [&](std::size_t shown, const Rect& place) { found = shown == index ? place : found; });
    return found;
}

} // namespace odl::ui
