#include "engine/simulation/spoken_lines.h"

#include <algorithm>
#include <utility>

namespace odl::simulation {

namespace {

constexpr std::size_t max_spoken = 32;
// 1.5C `0044d5c0`, Steam `00460a00`.
constexpr float shown_when_over = 2.0F;

// 1.5C `004c6a50`, which counts the code of the text's colour as a letter.
float reading_seconds(const std::string& text) {
    return static_cast<float>(text.size() + 41) * 0.05F;
}

// The script whose NPC another one lets finish (1.5C `0051d580`).
std::int32_t waits_for(std::int32_t script) {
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
    float silent_in = 0;
    for (const auto& other : spoken_) {
        if (other.speaker == line.speaker || other.script == waits_for(line.script)) {
            silent_in = std::max(silent_in, other.ends_in);
        }
    }
    if (!line.recording || spoken_.size() == max_spoken) {
        return silent_in + reading_seconds(line.text);
    }
    const float over_in = silent_in + line.recording->seconds;
    spoken_.push_back({line.speaker, line.script, line.recording->file, silent_in, over_in, line.overhead});
    return over_in;
}

void SpokenLines::advance(float seconds, bool in_a_conversation) {
    for (auto& spoken : spoken_) {
        spoken.starts_in -= seconds;
        spoken.ends_in -= seconds;
    }
    if (!overhead_.empty() && overhead_.front().seconds_left) {
        *overhead_.front().seconds_left -= seconds;
    }
    if (over_ && (*over_->seconds_left -= seconds) <= 0.0F) {
        over_.reset();
    }
    while (!overhead_.empty()) {
        auto& [line, seconds_left] = overhead_.front();
        if (!seconds_left) {
            // The text is shown from now on, and the voice has to go with it.
            if (!in_a_conversation) {
                cut_off_if([&](const Spoken& spoken) { return spoken.speaker == line.speaker; });
            }
            seconds_left = speak(line);
            over_.reset();
        }
        if (*seconds_left > 0.0F && !in_a_conversation) {
            break;
        }
        *seconds_left += shown_when_over;
        over_ = std::move(overhead_.front());
        overhead_.pop_front();
    }
    if (in_a_conversation || (over_ && *over_->seconds_left <= 0.0F)) {
        over_.reset();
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
           : over_                                              ? &over_->line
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
