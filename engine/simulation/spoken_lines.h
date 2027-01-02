#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::simulation {

// Has the lines of the NPCs heard one after the other, and shown over their heads: docs/systems/audio.md, "Speech". A
// speaker is known by its index among the actors.
class SpokenLines {
public:
    struct Recording {
        std::filesystem::path file;
        float seconds = 0;
    };
    struct Line {
        std::size_t speaker = 0;
        // The number of its script.
        std::int32_t script = 0;
        std::string text;
        bool overhead = false;
        std::optional<Recording> recording;
    };
    struct Started {
        std::size_t speaker = 0;
        std::filesystem::path file;
    };

    void say(Line line);
    // Cuts off all that was said in the conversation with this speaker, and the speaker's remarks. For a player who
    // picks a reply or a topic, or leaves.
    void cut_off_conversation(std::size_t speaker);
    // During a conversation the lines over heads are heard but not shown, and hold nobody up.
    void advance(float seconds, bool is_in_conversation);
    // The recordings that begin with the last `advance`.
    std::span<const Started> started() const { return started_; }
    // The speakers whose recordings were cut off before those began.
    std::span<const std::size_t> cut_off() const { return cut_off_; }

    // The line that is shown now, for 2 seconds more than it takes unless another follows. Null when there is none.
    const Line* overhead() const;
    // How many lines over the head of a speaker are not over yet.
    std::size_t overhead_of(std::size_t speaker) const;
    // Takes back all but the last `count` of them. One that is being spoken is still heard, until its
    // speaker says something else.
    void keep_overhead(std::size_t speaker, std::size_t count);
    void clear_overhead() {
        overhead_.clear();
        ended_line_.reset();
    }

    // Cuts everybody off.
    void silence();

private:
    struct Spoken {
        std::size_t speaker = 0;
        std::int32_t script = 0;
        // Empty once it has started.
        std::filesystem::path file;
        // In seconds from now.
        float starts_in = 0;
        float ends_in = 0;
        bool overhead = false;
    };
    struct Shown {
        Line line;
        // Nothing before its turn.
        std::optional<float> seconds_left{};
    };

    // Has the recording of a line follow what its speaker says already. Returns the seconds until the line is over.
    float speak(const Line& line);
    template <typename Condition>
    void cut_off_if(Condition condition);

    std::vector<Spoken> spoken_;
    std::deque<Shown> overhead_;
    // The last line that is over, while it is still shown.
    std::optional<Shown> ended_line_;
    std::vector<Started> started_;
    std::vector<std::size_t> cut_off_;
    // Since the last `advance`.
    std::vector<std::size_t> newly_cut_off_;
};

} // namespace odl::simulation
