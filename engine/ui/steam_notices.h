#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace odl::ui {

// The notices of the Steam version, lines of text that show one at a time: the great ones near the top of the screen,
// the others low on it (steam `0056ab10`): docs/systems/ui/notices.md.
class SteamNotices {
public:
    enum class Kind : std::uint8_t { Everyday, Failure, Great };
    static constexpr std::size_t kind_count = 3;
    // The numbers of the atlas fonts, by kind.
    static constexpr std::array<std::size_t, kind_count> font_numbers{28, 29, 27};
    // The great notices wait in a queue of their own. Each queue holds this many, with the one that shows.
    static constexpr std::size_t max_held = 10;

    // By kind.
    std::array<Font, kind_count> fonts;

    // `text` is in UTF-8. It is dropped when its queue is full.
    void push(Kind kind, std::string text);
    void clear() {
        for (auto* queue : {&everyday_, &great_}) {
            queue->notices.clear();
            queue->seconds_shown = queue->pause_left = 0;
        }
    }
    // To be called once a frame, with the seconds since the last call.
    void advance(float seconds);
    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels.
    void add(std::vector<Sprite>& sprites, float screen_width, float screen_height) const;

private:
    struct Notice {
        Kind kind;
        std::string text;
    };
    struct Queue {
        // Where the text stands, in pixels of Steam's layout.
        float line;
        float seconds_each;
        float seconds_between;
        // With more than this many, each shows for half as long.
        std::size_t unhurried;
        std::deque<Notice> notices{};
        float seconds_shown = 0;
        float pause_left = 0;

        void advance(float seconds);
    };

    Queue everyday_{.line = 888.0F, .seconds_each = 2.0F, .seconds_between = 0.2F, .unhurried = 2};
    Queue great_{.line = 262.0F, .seconds_each = 3.5F, .seconds_between = 0.5F, .unhurried = max_held};
};

} // namespace odl::ui
