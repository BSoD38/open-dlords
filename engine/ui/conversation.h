#pragma once

#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

// What the windows of both versions for a conversation share: docs/systems/ui/conversation.md. All texts are in UTF-8.
namespace odl::ui {

struct TalkTopic {
    // `Gap` is the empty row after the topics that the script offers.
    enum class Kind : std::uint8_t { Offered, Gap, New, Asked };

    Kind kind = Kind::Gap;
    std::string text{};
};

// Which of the topics are in view.
class TopicScroll {
public:
    static constexpr std::size_t shown_at_once = 14;

    // The index of the first one, of `count`.
    std::size_t first_of(std::size_t count) const;
    // Brings topics that the script newly offers into view. To be called with each change of the topics.
    void keep_in_step(std::span<const TalkTopic> topics);
    // By so many rows, up for a number above 0. The gap is never the first or the last row in view.
    void turn(int rows, std::span<const TalkTopic> topics);

    // The scroll bar of the Collector's Edition. An arrow stays lit for a while after a press.
    void up(std::span<const TalkTopic> topics);
    void down(std::span<const TalkTopic> topics);
    bool up_is_lit() const { return up_lit_ > 0.0F; }
    bool down_is_lit() const { return down_lit_ > 0.0F; }
    void advance(float seconds);
    // Puts the thumb so many pixels of the layout below the upper end of its track, until `let_go`.
    void drag(float along, std::size_t count);
    void let_go() { dragged_.reset(); }
    bool is_dragged() const { return dragged_.has_value(); }
    // How far the thumb is from that end.
    float thumb(std::size_t count) const;

private:
    std::size_t first_ = 0;
    std::optional<int> dragged_;
    float up_lit_ = 0;
    float down_lit_ = 0;
    std::size_t offered_ = 0;
    std::size_t count_ = 0;
};

struct SaidLine {
    enum class Kind : std::uint8_t { Npc, Player, Game };

    Kind kind = Kind::Npc;
    // Of who says it, as the version writes a name. None for a line of the game.
    std::string name{};
    std::string text{};
};

struct Conversation {
    // Of the NPC.
    std::string name;
    std::vector<TalkTopic> topics;
    // To the question that is open. They are listed in place of the topics, and do not scroll.
    std::vector<std::string> replies;
    // The oldest first.
    std::vector<SaidLine> said;
    TopicScroll scroll;
};

// What a press in the window is on. `Up` and `Down` scroll by a row.
struct TalkSpot {
    enum class Kind : std::uint8_t { Cross, Up, Down, Thumb, Topic, Reply };

    Kind kind;
    // An index into `Conversation::topics` or `Conversation::replies`.
    std::size_t index = 0;

    bool operator==(const TalkSpot&) const = default;
};

// A row of what was said.
struct SaidRow {
    struct Part {
        // `Name` is also for the carets around a line of the game.
        enum class Kind : std::uint8_t { Text, Name, Player };

        Kind kind;
        std::string text;

        bool operator==(const Part&) const = default;
    };

    std::vector<Part> parts;
    // From before the last line of the player.
    bool is_old = false;
    float y = 0;

    bool operator==(const SaidRow&) const = default;
};

// Where the rows of what was said are, in pixels of a layout.
struct SaidPlace {
    // That a line is wrapped at.
    float width;
    // Of a row at the lower end, and of the highest row that there is room for.
    float newest;
    float oldest;
    float step;
    // What the empty row after each line takes.
    float gap;
};

// The rows of `lines` that there is room for, the newest first (1.5C `0044c940`, `0044cf90`, steam `0045f8d0`). `font`
// measures them.
std::vector<SaidRow> said_rows(const Font& font, std::span<const SaidLine> lines, const SaidPlace& place);

} // namespace odl::ui
