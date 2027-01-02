#include "engine/rules/moon_bridge.h"

#include <algorithm>
#include <utility>

namespace odl::rules {

MoonBridgeChoice::MoonBridgeChoice(std::span<const data::MoonBridge> bridges, std::size_t at,
                                   data::Character& character)
    : bridges_(bridges), at_(at), shown_(at) {
    auto& kept = character.quests[known_bridges_quest];
    known_ = static_cast<std::uint8_t>(kept);
    for (std::size_t bridge = 0; bridge < bridges_.size(); ++bridge) {
        const auto item = bridges_[bridge].teaching_item;
        if (bridge == at_ || (item != 0 && character.carries(item))) {
            known_ = static_cast<std::uint8_t>(known_ | 1U << bridge);
        }
    }
    kept = static_cast<std::int8_t>(known_);
}

bool MoonBridgeChoice::is_rune_known(std::uint8_t rune) const {
    for (std::size_t bridge = 0; bridge < bridges_.size(); ++bridge) {
        if (knows(bridge) && std::ranges::find(bridges_[bridge].runes, rune) != bridges_[bridge].runes.end()) {
            return true;
        }
    }
    return false;
}

bool MoonBridgeChoice::is_rune_picked(std::uint8_t rune) const {
    return std::ranges::find(picked(), rune) != picked().end();
}

// 1.5C `004ea2c0`, Steam `00506bc0`.
void MoonBridgeChoice::show_next(int step) {
    const auto count = bridges_.size();
    for (std::size_t tried = 0; tried < count && !is_departing_; ++tried) {
        shown_ = (shown_ + (step < 0 ? count - 1 : 1)) % count;
        if (knows(shown_)) {
            return;
        }
    }
}

bool MoonBridgeChoice::pick(std::uint8_t rune) {
    if (is_departing_ || picked_count_ == runes_to_pick || !is_rune_known(rune) || is_rune_picked(rune)) {
        return false;
    }
    picked_[picked_count_++] = rune;
    return true;
}

void MoonBridgeChoice::clear() {
    if (!is_departing_) {
        picked_count_ = 0;
    }
}

void MoonBridgeChoice::activate() {
    if (can_activate()) {
        is_departing_ = true;
        seconds_left_ = departure_seconds;
    }
}

std::optional<MoonBridgeChoice::Event> MoonBridgeChoice::advance(float seconds) {
    if (!is_departing_) {
        return std::nullopt;
    }
    seconds_left_ -= seconds;
    if (seconds_left_ <= 0.0F) {
        is_departing_ = false;
        return Event::Departed;
    }
    if (seconds_left_ < second_sound_seconds && !std::exchange(has_second_sounded_, true)) {
        return Event::SecondSound;
    }
    return std::nullopt;
}

std::optional<std::size_t> MoonBridgeChoice::chosen() const {
    const auto found = std::ranges::find_if(bridges_, [&](const data::MoonBridge& bridge) {
        return picked_count_ == runes_to_pick && std::ranges::equal(bridge.runes, picked_);
    });
    return found != bridges_.end() ? std::optional(static_cast<std::size_t>(found - bridges_.begin())) : std::nullopt;
}

// 1.5C `004ea330` and the end of `004ea740`, Steam `00506c30` and the end of `0050c740`.
MoonBridgeChoice::Outcome MoonBridgeChoice::outcome(bool is_blocked) const {
    const auto bridge = chosen();
    if (!bridge) {
        return Outcome::Nothing;
    }
    if (is_blocked) {
        return Outcome::Blocked;
    }
    if (*bridge == at_) {
        return Outcome::Nothing;
    }
    return knows(*bridge) ? Outcome::Travels : Outcome::Unknown;
}

} // namespace odl::rules
