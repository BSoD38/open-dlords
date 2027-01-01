#include "engine/ui/steam_quest_log.h"

#include "engine/ui/marked_text.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

#include <algorithm>

namespace odl::ui {

namespace {

using Kind = SteamQuestLog::Spot::Kind;

constexpr std::size_t rows = 16;

// The pieces in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect window{0.0F, 0.0F, 612.0F, 557.0F};
constexpr Rect lit_cross{5.0F, 608.0F, 17.0F, 17.0F};
constexpr Rect page_plate{359.0F, 600.0F, 213.0F, 25.0F};
constexpr Rect arrow_back{187.0F, 651.0F, 22.0F, 16.0F};
constexpr Rect arrow_on{217.0F, 651.0F, 22.0F, 16.0F};
constexpr Rect lit_arrow_back{270.0F, 649.0F, 25.0F, 19.0F};
constexpr Rect lit_arrow_on{299.0F, 649.0F, 25.0F, 19.0F};
constexpr Rect cross_place{572.0F, 174.0F, lit_cross.width, lit_cross.height};
constexpr Rect back_place{362.0F, 665.0F, arrow_back.width, arrow_back.height};
constexpr Rect on_place{534.0F, 665.0F, arrow_on.width, arrow_on.height};
constexpr float list_middle = 457.0F;
constexpr float title_line = 238.0F;
constexpr float first_name_line = 270.0F;
constexpr float name_step = 22.0F;
constexpr float page_line = 677.0F;
constexpr float chosen_middle = 169.0F;
constexpr float chosen_line = 250.0F;
constexpr float task_left = 58.0F;
constexpr float task_width = 240.0F;
constexpr float first_task_line = 282.0F;
constexpr float task_step = 20.0F;

// What is behind a lit name, and the one part of the name that a press counts on. `line` is that of the text.
Rect place_of_a_name(const Font& font, std::string_view name, float line) {
    return {list_middle - SteamCanvas::half_of(font, name), line - 14.0F, width_of(font, name), 20.0F};
}

// Calls `use` with the index, the worded name and the line of each quest on the page.
template <typename Use>
void for_each_name(const SteamQuestLog::State& state, Use use) {
    const std::size_t first = state.page * rows;
    for (std::size_t i = first; i < std::min(state.names.size(), first + rows); ++i) {
        use(i, PlayerFrame::shown_name(state.names[i]), first_name_line + name_step * static_cast<float>(i - first));
    }
}

} // namespace

std::size_t SteamQuestLog::page_count(std::size_t quests) {
    return std::max((quests + rows - 1) / rows, std::size_t{1});
}

void SteamQuestLog::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
                        float screen_width, float screen_height) const {
    const SteamLayout layout(screen_width, screen_height);
    const SteamCanvas canvas(sprites, layout);
    // Steam `004a2210`: a capital at the start of each word.
    const auto& worded = PlayerFrame::shown_name;
    canvas.put(texture.number, window, 16.0F, 152.0F);
    canvas.write_centred(title_font, worded(title), list_middle, title_line);

    for_each_name(state, [&](std::size_t i, const std::string& name, float line) {
        if (lit != Spot{Kind::Quest, i}) {
            canvas.write_centred(name_font, name, list_middle, line);
            return;
        }
        sprites.push_back({white.number,
                           {0.0F, 0.0F, 1.0F, 1.0F},
                           layout.on_screen(place_of_a_name(lit_name_font, name, line)),
                           Filter::Nearest,
                           {0.0F, 0.0F, 0.0F, 165.0F / 255.0F}});
        canvas.write_centred(lit_name_font, name, list_middle, line);
    });
    if (state.chosen && *state.chosen < state.names.size()) {
        canvas.write_centred(chosen_name_font, worded(state.names[*state.chosen]), chosen_middle, chosen_line);
        float y = first_task_line;
        for (const auto& line : lines_of(task_font, state.task, task_width)) {
            canvas.write(task_font, line.text, task_left, y);
            y += task_step;
        }
    }

    canvas.put(texture.number, page_plate, 353.0F, 661.0F);
    const auto page =
        page_word + ' ' + std::to_string(state.page + 1) + '/' + std::to_string(page_count(state.names.size()));
    canvas.write_centred(name_font, worded(page), list_middle, page_line);
    canvas.put(texture.number, arrow_back, back_place.x, back_place.y);
    if (lit == Spot{Kind::PageBack}) {
        canvas.put(texture.number, lit_arrow_back, 361.0F, 663.0F);
    }
    canvas.put(texture.number, arrow_on, on_place.x, on_place.y);
    if (lit == Spot{Kind::PageOn}) {
        canvas.put(texture.number, lit_arrow_on, 532.0F, 663.0F);
    }
    if (lit == Spot{Kind::Cross}) {
        canvas.put(texture.number, lit_cross, cross_place.x, cross_place.y);
    }
}

std::optional<SteamQuestLog::Spot> SteamQuestLog::pressed(const State& state, float x, float y, float screen_width,
                                                          float screen_height) const {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    std::optional<Spot> found;
    for_each_name(state, [&](std::size_t i, const std::string& name, float line) {
        if (contains(place_of_a_name(name_font, name, line), across, down)) {
            found = Spot{Kind::Quest, i};
        }
    });
    if (contains(back_place, across, down)) {
        found = Spot{Kind::PageBack};
    } else if (contains(on_place, across, down)) {
        found = Spot{Kind::PageOn};
    } else if (contains(cross_place, across, down)) {
        found = Spot{Kind::Cross};
    }
    return found;
}

} // namespace odl::ui
