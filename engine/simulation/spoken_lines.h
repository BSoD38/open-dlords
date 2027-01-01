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

    void say(Line line);
    // During a conversation the lines over heads are heard but not shown, and hold nobody up.
    void advance(float seconds, bool in_a_conversation);
    // The recordings that begin with the last `advance`.
    std::span<const std::filesystem::path> started() const { return started_; }

    // The line that is shown now, for 2 seconds more than it takes unless another follows. Null when there is none.
    const Line* overhead() const;
    // How many lines over the head of a speaker are not over yet.
    std::size_t overhead_of(std::size_t speaker) const;
    // Takes back all but the last `count` of them. One that is being spoken is still heard to its end.
    void keep_overhead(std::size_t speaker, std::size_t count);
    void clear_overhead() {
        overhead_.clear();
        over_.reset();
    }

    // Cuts everybody off.
    void silence();
    // How often `silence` was called.
    std::size_t times_silenced() const { return times_silenced_; }

private:
    struct Spoken {
        std::size_t speaker = 0;
        std::int32_t script = 0;
        // Empty once it has started.
        std::filesystem::path file;
        // In seconds from now.
        float starts_in = 0;
        float ends_in = 0;
    };
    struct Shown {
        Line line;
        // Nothing before its turn.
        std::optional<float> seconds_left{};
    };

    // Has the recording of a line follow what its speaker says already. Returns the seconds until the line is over.
    float speak(const Line& line);

    std::vector<Spoken> spoken_;
    std::deque<Shown> overhead_;
    // The last line that is over, while it is still shown.
    std::optional<Shown> over_;
    std::vector<std::filesystem::path> started_;
    std::size_t times_silenced_ = 0;
};

} // namespace odl::simulation
