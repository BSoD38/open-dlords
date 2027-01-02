#include "engine/ui/conversation.h"

#include "engine/ui/marked_text.h"

#include <algorithm>
#include <cstdlib>
#include <ranges>
#include <string_view>

namespace odl::ui {

namespace {

constexpr float lit_seconds = 0.2F;
constexpr int track = 159;

std::size_t last_first(std::size_t count) { return count - std::min(count, TopicScroll::shown_at_once); }

// The length of the track that is of one topic (1.5C `0043de70`).
int step_of(std::size_t count) { return std::max(track / static_cast<int>(last_first(count) + 1), 1); }

bool is_gap(const TalkTopic& topic) { return topic.kind == TalkTopic::Kind::Gap; }

} // namespace

std::size_t TopicScroll::first_of(std::size_t count) const { return std::min(first_, last_first(count)); }

// 1.5C `0043e300`, steam `0044ca60`.
void TopicScroll::keep_in_step(std::span<const TalkTopic> topics) {
    if (topics.size() <= count_) {
        return;
    }
    const auto offered =
        static_cast<std::size_t>(std::ranges::count(topics, TalkTopic::Kind::Offered, &TalkTopic::kind));
    if (offered > offered_) {
        first_ = offered_ - std::min(offered_, shown_at_once - 1);
    }
    offered_ = offered;
    count_ = topics.size();
}

void TopicScroll::turn(int rows, std::span<const TalkTopic> topics) {
    const auto end = last_first(topics.size());
    if (end == 0) {
        return;
    }
    first_ = first_of(topics.size());
    for (int i = 0; i < std::abs(rows); ++i) {
        if (rows > 0) {
            first_ -= first_ > 0 ? 1U : 0U;
            first_ -= first_ > 0 && is_gap(topics[first_]) ? 1U : 0U;
        } else {
            first_ += first_ < end ? 1U : 0U;
            first_ += first_ < end && is_gap(topics[first_ + shown_at_once - 1]) ? 1U : 0U;
        }
    }
}

void TopicScroll::up(std::span<const TalkTopic> topics) {
    up_lit_ = lit_seconds;
    turn(1, topics);
}

void TopicScroll::down(std::span<const TalkTopic> topics) {
    down_lit_ = lit_seconds;
    turn(-1, topics);
}

void TopicScroll::advance(float seconds) {
    up_lit_ = std::max(up_lit_ - seconds, 0.0F);
    down_lit_ = std::max(down_lit_ - seconds, 0.0F);
}

void TopicScroll::drag(float along, std::size_t count) {
    dragged_ = static_cast<int>(std::clamp(along, 0.0F, static_cast<float>(track)));
    first_ = std::min(static_cast<std::size_t>(*dragged_ / step_of(count)), last_first(count));
}

float TopicScroll::thumb(std::size_t count) const {
    return static_cast<float>(
        dragged_.value_or(std::min(static_cast<int>(first_of(count)) * step_of(count), track)));
}

std::vector<SaidRow> said_rows(const Font& font, std::span<const SaidLine> lines, const SaidPlace& place) {
    using Kind = SaidRow::Part::Kind;
    std::vector<SaidRow> rows;
    bool is_old = false;
    float y = place.newest;
    for (const auto& line : lines | std::views::reverse) {
        if (line.text.empty()) {
            continue;
        }
        const bool is_game_line = line.kind == SaidLine::Kind::Game;
        const bool is_player_line = line.kind == SaidLine::Kind::Player;
        is_old = is_old || is_player_line;
        const std::string before = is_game_line ? "^ " : line.name + ": ";
        const std::string text = before + line.text + (is_game_line ? " ^" : "");
        const std::size_t after = before.size() + line.text.size();
        y -= place.gap;
        for (const auto shown : wrapped(font, text, place.width) | std::views::reverse) {
            if (y < place.oldest) {
                return rows;
            }
            SaidRow row{.parts = {}, .is_old = is_old, .y = y};
            const auto start = static_cast<std::size_t>(shown.data() - text.data());
            const auto add = [&](std::size_t from, std::size_t to, Kind kind) {
                from = std::max(from, start);
                to = std::min(to, start + shown.size());
                if (from < to) {
                    row.parts.push_back({is_player_line ? Kind::Player : kind, text.substr(from, to - from)});
                }
            };
            add(0, before.size(), Kind::Name);
            add(before.size(), after, Kind::Text);
            add(after, text.size(), Kind::Name);
            rows.push_back(std::move(row));
            y -= place.step;
        }
    }
    return rows;
}

} // namespace odl::ui
