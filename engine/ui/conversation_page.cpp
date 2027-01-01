#include "engine/ui/conversation_page.h"

#include "engine/ui/collectors_canvas.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string_view>

namespace odl::ui {

namespace {

using Kind = TalkSpot::Kind;

constexpr float from_the_right_edge = 353.0F;
constexpr float page_y = 307.0F;
// These are from the upper left corner of the page.
constexpr float rows_x = 29.0F;
constexpr float first_row = 74.0F;
constexpr float topic_step = 12.0F;
constexpr float reply_step = 20.0F;
constexpr float row_width = 277.0F;
constexpr float text_width = 273.0F;
constexpr float more_middle = 162.0F;
constexpr float bar_x = 303.0F;
constexpr float bar_y = 65.0F;
constexpr float track_y = 81.0F;
constexpr Colour half_black{0.0F, 0.0F, 0.0F, 128.0F / 255.0F};

struct Row {
    TalkSpot spot;
    std::string_view text;
    // What answers the pointer, in pixels of the layout.
    Rect place;
};

// The replies or the topics in view.
std::vector<Row> rows_of(const Conversation& shown, float left) {
    std::vector<Row> rows;
    const float top = page_y + first_row;
    if (!shown.replies.empty()) {
        for (std::size_t i = 0; i < std::min(shown.replies.size(), TopicScroll::shown_at_once); ++i) {
            rows.push_back({{Kind::Reply, i},
                            shown.replies[i],
                            {left + rows_x, top + reply_step * static_cast<float>(i), row_width, reply_step - 1.0F}});
        }
        return rows;
    }
    const auto first = shown.scroll.first_of(shown.topics.size());
    for (std::size_t i = first; i < std::min(shown.topics.size(), first + TopicScroll::shown_at_once); ++i) {
        if (shown.topics[i].kind != TalkTopic::Kind::Gap) {
            rows.push_back({{Kind::Topic, i},
                            shown.topics[i].text,
                            {left + rows_x, top + topic_step * static_cast<float>(i - first), row_width,
                             topic_step - 1.0F}});
        }
    }
    return rows;
}

// The words that say that there are topics above and below those in view.
std::vector<Row> words_of(const ConversationPage& page, const Conversation& shown, float left) {
    std::vector<Row> words;
    if (!shown.replies.empty() || shown.scroll.is_dragged()) {
        return words;
    }
    const auto add = [&](Kind kind, std::string_view text, float y) {
        const float width = width_of(page.plain_font, text);
        words.push_back(
            {{kind}, text, {left + more_middle - std::trunc(width / 2.0F), page_y + y, width + 22.0F, 11.0F}});
    };
    const auto first = shown.scroll.first_of(shown.topics.size());
    if (first > 0) {
        add(Kind::Up, page.more_above, 62.0F);
    }
    if (const auto end = first + TopicScroll::shown_at_once; end < shown.topics.size()) {
        const bool has_new = std::any_of(shown.topics.begin() + static_cast<std::ptrdiff_t>(end), shown.topics.end(),
                                         [](const TalkTopic& topic) { return topic.kind == TalkTopic::Kind::New; });
        add(Kind::Down, has_new ? page.new_below : page.more_below, 250.0F);
    }
    return words;
}

} // namespace

void ConversationPage::add(std::vector<Sprite>& sprites, const Conversation& shown, const ItemFrame& frame,
                           const std::optional<TalkSpot>& lit, float screen_width, float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float left = layout.width - from_the_right_edge;
    canvas.fill(frame.white, {left + 19.0F, page_y + 61.0F, 308.0F, 211.0F}, half_black);
    canvas.put(page, left, page_y);
    canvas.write_centred(plain_font, with_ascii_capitals(shown.name), left + 173.0F, page_y + 33.0F);

    const auto font_of = [&](const TalkSpot& spot) -> const Font& {
        if (lit == spot) {
            return lit_font;
        }
        const auto kind = spot.kind == Kind::Topic ? shown.topics[spot.index].kind : TalkTopic::Kind::New;
        return kind == TalkTopic::Kind::Offered ? offered_font
               : kind == TalkTopic::Kind::Asked ? asked_font
                                                : plain_font;
    };
    for (const auto& row : rows_of(shown, left)) {
        const auto& font = font_of(row.spot);
        const auto text = with_ascii_capitals(std::string(row.text));
        canvas.write(font, std::string_view(text).substr(0, count_fitting(font, text, text_width)), row.place.x,
                     row.place.y);
    }
    for (const auto& word : words_of(*this, shown, left)) {
        canvas.write(plain_font, word.text, word.place.x, word.place.y);
    }

    canvas.put(bar, left + bar_x, page_y + bar_y);
    if (shown.scroll.up_is_lit()) {
        canvas.put(up, left + bar_x, page_y + bar_y);
    }
    canvas.put(skull, left + 309.0F, page_y + track_y + shown.scroll.thumb(shown.topics.size()));
    if (shown.scroll.down_is_lit()) {
        canvas.put(down, left + bar_x, page_y + 255.0F);
    }
    if (lit == TalkSpot{Kind::Cross}) {
        canvas.put(lit_cross, left + 311.0F, page_y + 17.0F);
    }
}

void ConversationPage::add_said(std::vector<Sprite>& sprites, const Conversation& shown, const ItemFrame& frame,
                                float screen_width, float screen_height) const {
    constexpr float text_x = 31.0F;
    constexpr SaidPlace place{.width = 391.0F, .newest = 555.0F, .oldest = 373.0F, .step = 14.0F, .gap = 4.0F};
    const CollectorsCanvas canvas(sprites, {screen_width, screen_height});
    frame.add_frame(canvas, {12.0F, 360.0F, 397.0F, 191.0F}, {}, half_black.back());
    for (const auto& row : said_rows(plain_font, shown.said, place)) {
        float x = text_x;
        for (const auto& [kind, text] : row.parts) {
            using Part = SaidRow::Part::Kind;
            const auto& font = kind == Part::Player ? offered_font
                               : row.is_old         ? asked_font
                               : kind == Part::Name ? plain_font
                                                    : lit_font;
            canvas.write(font, text, x, row.y);
            x += width_of(font, text);
        }
    }
}

std::optional<TalkSpot> ConversationPage::under(const Conversation& shown, float x, float y, float screen_width,
                                                float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const float left = layout.width - from_the_right_edge;
    const float along = shown.scroll.thumb(shown.topics.size());
    std::vector<Row> rows = rows_of(shown, left);
    std::ranges::copy(words_of(*this, shown, left), std::back_inserter(rows));
    const auto add = [&](Kind kind, float from_x, float from_y, float width, float height) {
        rows.push_back({{kind}, {}, {left + from_x, page_y + from_y, width, height}});
    };
    add(Kind::Cross, 309.0F, 16.0F, 26.0F, 22.0F);
    add(Kind::Thumb, 307.0F, track_y + along, 14.0F, 14.0F);
    add(Kind::Up, bar_x, bar_y, up.width, up.height + along);
    add(Kind::Down, bar_x, 94.0F + along, down.width, down.height + 161.0F - along);
    const auto found = std::ranges::find_if(
        rows, [&](const Row& row) { return contains(row.place, x / layout.scale, y / layout.scale); });
    return found != rows.end() ? std::optional(found->spot) : std::nullopt;
}

float ConversationPage::along_the_track(float y, float screen_height) {
    return y * CollectorsLayout::height / screen_height - page_y - track_y;
}

} // namespace odl::ui
