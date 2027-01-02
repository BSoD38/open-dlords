#include "play.h"

// The Moon Bridge (docs/systems/moon-bridge.md; 1.5C `004ea740`, Steam `0050c740`).

using namespace odl;
using rules::MoonBridgeChoice;
using simulation::Notice;

void Play::show_next_moon_bridge(int step) {
    if (moon_bridge_) {
        moon_bridge_->show_next(step);
    }
}

void Play::pick_rune(std::uint8_t rune) {
    if (moon_bridge_) {
        moon_bridge_->pick(rune);
    }
}

void Play::clear_runes() {
    if (moon_bridge_) {
        moon_bridge_->clear();
    }
}

void Play::activate_moon_bridge() {
    if (moon_bridge_ && moon_bridge_->can_activate()) {
        moon_bridge_->activate();
        moon_bridge_sound_place_ = simulation().launch_moon_bridge_effect(moon_bridge_->at());
    }
}

void Play::leave_moon_bridge() {
    if (moon_bridge_ && !moon_bridge_->is_departing()) {
        moon_bridge_.reset();
    }
}

void Play::advance_moon_bridge(float seconds) {
    constexpr std::int32_t second_sound = 60;
    if (!moon_bridge_) {
        return;
    }
    if (player().dead()) {
        moon_bridge_.reset();
        return;
    }
    const auto event = moon_bridge_->advance(seconds);
    if (event == MoonBridgeChoice::Event::SecondSound && moon_bridge_sound_place_) {
        sounds_.push_back({.number = second_sound, .from = *moon_bridge_sound_place_});
    }
    if (event != MoonBridgeChoice::Event::Departed) {
        return;
    }
    const auto choice = *moon_bridge_;
    moon_bridge_.reset();
    const auto chosen = choice.chosen();
    const auto* bridge = chosen ? &choice.bridges()[*chosen] : nullptr;
    const bool is_blocked =
        bridge != nullptr && bridge->blocking_flag != 0 && flags_.get(0, bridge->blocking_flag) != 0;
    using enum MoonBridgeChoice::Outcome;
    switch (choice.outcome(is_blocked)) {
    case Nothing: break;
    case Unknown: notices_.push_back({.kind = Notice::Kind::MoonBridgeUnknown}); break;
    case Blocked: notices_.push_back({.kind = Notice::Kind::MoonBridgeBlocked}); break;
    case Travels: {
        notices_.push_back({.kind = Notice::Kind::MoonBridgeDestination, .amount = static_cast<std::int32_t>(*chosen)});
        const auto here = player_place();
        if (here && here->segment == bridge->segment) {
            teleport_player(
                {.creature = {}, .level = bridge->level, .position = bridge->arrival, .snaps_to_ground = true});
        } else {
            travel({.segment = bridge->segment,
                    .level = bridge->level,
                    .position = bridge->arrival,
                    .turned = {},
                    .on = false});
        }
        break;
    }
    }
}
