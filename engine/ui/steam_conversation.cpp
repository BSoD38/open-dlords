#include "engine/ui/steam_conversation.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

#include <algorithm>
#include <string_view>

namespace odl::ui {

namespace {

using Kind = TalkSpot::Kind;

// The pieces in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect window{0.0F, 0.0F, 369.0F, 328.0F};
constexpr Rect thumb{225.0F, 352.0F, 22.0F, 17.0F};
constexpr Rect lit_up{178.0F, 370.0F, 20.0F, 25.0F};
constexpr Rect lit_down{116.0F, 370.0F, 20.0F, 25.0F};
constexpr Rect lit_cross{29.0F, 374.0F, 17.0F, 17.0F};
constexpr float window_x = 895.0F;
constexpr float window_y = 600.0F;
constexpr Rect up_place{window_x + 335.0F, window_y + 35.0F, lit_up.width, lit_up.height};
constexpr Rect down_place{window_x + 335.0F, window_y + 294.0F, lit_down.width, lit_down.height};
constexpr Rect cross_place{window_x + 310.0F, window_y + 8.0F, lit_cross.width, lit_cross.height};
constexpr float rows_x = window_x + 26.0F;
constexpr float first_line = window_y + 58.0F;
constexpr float row_width = 292.0F;
constexpr float text_width = 288.0F;

constexpr Colour white_text{1.0F, 1.0F, 1.0F, 1.0F};
constexpr Colour green{0.0F, 1.0F, 0.0F, 1.0F};
constexpr Colour orange{1.0F, 192.0F / 255.0F, 64.0F / 255.0F, 1.0F};
constexpr Colour brown{144.0F / 255.0F, 104.0F / 255.0F, 36.0F / 255.0F, 1.0F};
constexpr Colour light_grey{176.0F / 255.0F, 176.0F / 255.0F, 176.0F / 255.0F, 1.0F};
constexpr Colour grey{120.0F / 255.0F, 120.0F / 255.0F, 120.0F / 255.0F, 1.0F};
constexpr Colour black_panel{0.0F, 0.0F, 0.0F, 112.0F / 255.0F};

struct Row {
    TalkSpot spot;
    std::string_view text;
    Colour colour;
    // What the text stands on.
    float line;
    // What answers the pointer.
    Rect place;
};

// The replies or the topics in view.
std::vector<Row> rows_of(const Conversation& shown) {
    std::vector<Row> rows;
    if (!shown.replies.empty()) {
        for (std::size_t i = 0; i < shown.replies.size(); ++i) {
            const float line = first_line + 26.0F * static_cast<float>(i);
            rows.push_back(
                {{Kind::Reply, i}, shown.replies[i], orange, line, {rows_x, line - 23.0F, row_width, 25.0F}});
        }
        return rows;
    }
    const auto first = shown.scroll.first_of(shown.topics.size());
    for (std::size_t i = first; i < std::min(shown.topics.size(), first + TopicScroll::shown_at_once); ++i) {
        const auto& [kind, text] = shown.topics[i];
        if (kind != TalkTopic::Kind::Gap) {
            const float line = first_line + 18.0F * static_cast<float>(i - first);
            const auto& colour = kind == TalkTopic::Kind::Offered ? green
                                 : kind == TalkTopic::Kind::New   ? orange
                                                                  : brown;
            rows.push_back({{Kind::Topic, i}, text, colour, line, {rows_x, line - 15.0F, row_width, 17.0F}});
        }
    }
    return rows;
}

} // namespace

void SteamConversation::add(std::vector<Sprite>& sprites, const Conversation& shown, const std::optional<TalkSpot>& lit,
                            float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    // Steam `004a2210`: a capital at the start of each word.
    const auto& worded = PlayerFrame::shown_name;
    canvas.put(texture.number, window, window_x, window_y);
    canvas.write_centred(title_font, worded(shown.name), window_x + 164.0F, window_y + 18.0F);
    canvas.put(texture.number, thumb, window_x + 334.0F, window_y + 58.0F);
    const auto light = [&](Kind kind, const Rect& source, const Rect& place) {
        if (lit == TalkSpot{kind}) {
            canvas.put(texture.number, source, place.x, place.y);
        }
    };
    light(Kind::Up, lit_up, up_place);
    light(Kind::Down, lit_down, down_place);
    light(Kind::Cross, lit_cross, cross_place);
    for (const auto& row : rows_of(shown)) {
        const auto text = worded(row.text);
        canvas.write(text_font, std::string_view(text).substr(0, count_fitting(text_font, text, text_width)), rows_x,
                     row.line, lit == row.spot ? white_text : row.colour);
    }
}

void SteamConversation::add_said(std::vector<Sprite>& sprites, const Conversation& shown, bool with_the_equipment,
                                 float screen_width, float screen_height) const {
    constexpr float step = 22.0F;
    constexpr float newest = 895.0F;
    constexpr float lower_edge = 909.0F;
    const float rows = with_the_equipment ? 5.0F : 12.0F;
    const float panel_height = step * rows + 16.0F;
    const SteamLayout layout(screen_width, screen_height);
    const SteamCanvas canvas(sprites, layout);
    sprites.push_back({white.number,
                       {0.0F, 0.0F, 1.0F, 1.0F},
                       layout.on_screen({10.0F, lower_edge - panel_height, 875.0F, panel_height}),
                       Filter::Nearest,
                       black_panel});
    const SaidPlace place{.width = 863.0F,
                          .newest = newest,
                          .oldest = newest - step * (rows - 1.0F),
                          .step = step,
                          .gap = 7.0F};
    for (const auto& row : said_rows(text_font, shown.said, place)) {
        float x = 16.0F;
        for (const auto& [kind, text] : row.parts) {
            using Part = SaidRow::Part::Kind;
            const auto& colour = kind == Part::Player ? orange
                                 : kind == Part::Name ? (row.is_old ? grey : green)
                                 : row.is_old         ? light_grey
                                                      : white_text;
            canvas.write(text_font, text, x, row.y, colour);
            x += width_of(text_font, text);
        }
    }
}

std::optional<TalkSpot> SteamConversation::under(const Conversation& shown, float x, float y, float screen_width,
                                                 float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    if (contains(cross_place, across, down)) {
        return TalkSpot{Kind::Cross};
    }
    if (contains(up_place, across, down)) {
        return TalkSpot{Kind::Up};
    }
    if (contains(down_place, across, down)) {
        return TalkSpot{Kind::Down};
    }
    const auto rows = rows_of(shown);
    const auto found =
        std::ranges::find_if(rows, [&](const Row& row) { return contains(row.place, across, down); });
    return found != rows.end() ? std::optional(found->spot) : std::nullopt;
}

} // namespace odl::ui
