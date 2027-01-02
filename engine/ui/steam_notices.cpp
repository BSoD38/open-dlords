#include "engine/ui/steam_notices.h"

#include "engine/ui/steam_canvas.h"

#include <cmath>
#include <utility>

namespace odl::ui {

void SteamNotices::push(Kind kind, std::string text) {
    auto& notices = (kind == Kind::Great ? great_ : everyday_).notices;
    if (notices.size() < max_held) {
        notices.push_back({kind, std::move(text)});
    }
}

void SteamNotices::advance(float seconds) {
    everyday_.advance(seconds);
    great_.advance(seconds);
}

// As in the game, a frame ends one notice at the most, and what is left of its time is lost.
void SteamNotices::Queue::advance(float seconds) {
    if (seconds < pause_left) {
        pause_left -= seconds;
        return;
    }
    pause_left = 0;
    if (notices.empty()) {
        return;
    }
    seconds_shown += notices.size() > unhurried ? 2.0F * seconds : seconds;
    if (seconds_shown >= seconds_each) {
        notices.pop_front();
        seconds_shown = 0;
        pause_left = seconds_between;
    }
}

void SteamNotices::add(std::vector<Sprite>& sprites, float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    for (const auto* queue : {&everyday_, &great_}) {
        if (queue->notices.empty() || queue->pause_left > 0) {
            continue;
        }
        const auto& [kind, text] = queue->notices.front();
        const auto& font = fonts.at(static_cast<std::size_t>(kind));
        canvas.write(font, text, std::trunc((SteamLayout::width - width_of(font, text)) / 2.0F), queue->line);
    }
}

} // namespace odl::ui
