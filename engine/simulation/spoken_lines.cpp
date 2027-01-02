#include "engine/simulation/spoken_lines.h"

#include <algorithm>
#include <utility>

namespace odl::simulation {

namespace {

constexpr std::size_t max_spoken = 32;
// 1.5C `0044d5c0`, Steam `00460a00`.
constexpr float finished_line_seconds = 2.0F;

// 1.5C `004c6a50`, which counts the code of the text's colour as a letter.
float reading_seconds(const std::string& text) {
    return static_cast<float>(text.size() + 41) * 0.05F;
}

// The script whose NPC another one lets finish (1.5C `0051d580`).
std::int32_t awaited_script(std::int32_t script) {
    return script == 55 || script == 59 ? script - 1 : -1;
}

} // namespace

template <typename Condition>
void SpokenLines::cut_off_if(Condition condition) {
    std::erase_if(spoken_, [&](const Spoken& spoken) {
        const bool matches = condition(spoken);
        if (matches && spoken.file.empty() && spoken.ends_in > 0.0F) {
            newly_cut_off_.push_back(spoken.speaker);
        }
        return matches;
    });
}

void SpokenLines::say(Line line) {
    if (line.overhead) {
        overhead_.push_back({std::move(line)});
    } else {
        cut_off_if([&](const Spoken& spoken) { return spoken.overhead && spoken.speaker == line.speaker; });
        speak(line);
    }
}

void SpokenLines::cut_off_conversation(std::size_t speaker) {
    cut_off_if([&](const Spoken& spoken) { return !spoken.overhead || spoken.speaker == speaker; });
}

float SpokenLines::speak(const Line& line) {
    float start_seconds = 0;
    for (const auto& other : spoken_) {
        if (other.speaker == line.speaker || other.script == awaited_script(line.script)) {
            start_seconds = std::max(start_seconds, other.ends_in);
        }
    }
    if (!line.recording || spoken_.size() == max_spoken) {
        return start_seconds + reading_seconds(line.text);
    }
    const float end_seconds = start_seconds + line.recording->seconds;
    spoken_.push_back({line.speaker, line.script, line.recording->file, start_seconds, end_seconds, line.overhead});
    return end_seconds;
}

void SpokenLines::advance(float seconds, bool is_in_conversation) {
    for (auto& spoken : spoken_) {
        spoken.starts_in -= seconds;
        spoken.ends_in -= seconds;
    }
    if (!overhead_.empty() && overhead_.front().seconds_left) {
        *overhead_.front().seconds_left -= seconds;
    }
    if (ended_line_ && (*ended_line_->seconds_left -= seconds) <= 0.0F) {
        ended_line_.reset();
    }
    while (!overhead_.empty()) {
        auto& [line, seconds_left] = overhead_.front();
        if (!seconds_left) {
            // The text is shown from now on, and the voice has to go with it.
            if (!is_in_conversation) {
                cut_off_if([&](const Spoken& spoken) { return spoken.speaker == line.speaker; });
            }
            seconds_left = speak(line);
            ended_line_.reset();
        }
        if (*seconds_left > 0.0F && !is_in_conversation) {
            break;
        }
        *seconds_left += finished_line_seconds;
        ended_line_ = std::move(overhead_.front());
        overhead_.pop_front();
    }
    if (is_in_conversation || (ended_line_ && *ended_line_->seconds_left <= 0.0F)) {
        ended_line_.reset();
    }
    cut_off_ = std::exchange(newly_cut_off_, {});
    started_.clear();
    for (auto& spoken : spoken_) {
        if (spoken.starts_in <= 0.0F && !spoken.file.empty()) {
            started_.push_back({spoken.speaker, std::exchange(spoken.file, {})});
        }
    }
    std::erase_if(spoken_, [](const Spoken& spoken) { return spoken.ends_in <= 0.0F; });
}

const SpokenLines::Line* SpokenLines::overhead() const {
    return !overhead_.empty() && overhead_.front().seconds_left ? &overhead_.front().line
           : ended_line_                                        ? &ended_line_->line
                                                                : nullptr;
}

std::size_t SpokenLines::overhead_of(std::size_t speaker) const {
    return static_cast<std::size_t>(
        std::ranges::count_if(overhead_, [&](const Shown& shown) { return shown.line.speaker == speaker; }));
}

void SpokenLines::keep_overhead(std::size_t speaker, std::size_t count) {
    for (auto extra = overhead_of(speaker); extra > count; --extra) {
        overhead_.erase(std::ranges::find(overhead_, speaker, [](const Shown& shown) { return shown.line.speaker; }));
    }
}

void SpokenLines::silence() {
    cut_off_if([](const Spoken&) { return true; });
    started_.clear();
    clear_overhead();
}

} // namespace odl::simulation
