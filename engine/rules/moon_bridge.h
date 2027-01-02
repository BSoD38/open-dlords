#pragma once

#include "engine/data/character.h"
#include "engine/data/scene_rules.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace odl::rules {

// The choice of a player at a Moon Bridge, which the page of either version plays (docs/systems/moon-bridge.md;
// 1.5C `004ea740`, Steam `0050c740`). A bridge is a row of `bridges`. The page says when the player departs: that of
// the Collector's Edition with the third rune, that of Steam with its button ACTIVATE.
class MoonBridgeChoice {
public:
    // The byte of `Character::quests` that has a bit for each bridge that the player knows.
    static constexpr std::size_t known_bridges_quest = 122;
    static constexpr std::size_t runes_to_pick = 3;
    static constexpr float departure_seconds = 3;
    // The second sound of a departure starts once less than this is left of it.
    static constexpr float second_sound_seconds = 1;
    // Of D6STRING.DAT: the name of the first bridge, with those of the others after it.
    static constexpr std::uint32_t first_name_string = 8900;

    enum class Event : std::uint8_t { SecondSound, Departed };
    // What a departure comes to. Only `Travels` moves the player; `Unknown` and `Blocked` have a message each.
    enum class Outcome : std::uint8_t { Nothing, Unknown, Blocked, Travels };

    // `at` is the bridge that the player used. The character learns it, and each bridge whose item it carries.
    // `bridges` has to outlive the choice.
    MoonBridgeChoice(std::span<const data::MoonBridge> bridges, std::size_t at, data::Character& character);

    std::span<const data::MoonBridge> bridges() const { return bridges_; }
    std::size_t at() const { return at_; }
    // The bridge whose name and runes the page shows as a destination: `at` until the player turns to another.
    std::size_t shown() const { return shown_; }
    bool knows(std::size_t bridge) const { return (known_ >> bridge & 1U) != 0; }
    // Whether a bridge that the player knows has the rune. The page offers only these runes.
    bool is_rune_known(std::uint8_t rune) const;
    bool is_rune_picked(std::uint8_t rune) const;
    // In the order of the picks.
    std::span<const std::uint8_t> picked() const { return std::span(picked_).first(picked_count_); }
    // Nothing that the player does counts during a departure.
    bool is_departing() const { return is_departing_; }
    // With three runes picked.
    bool can_activate() const { return !is_departing_ && picked_count_ == runes_to_pick; }

    // Shows the next bridge that the player knows, or with `step` -1 the one before.
    void show_next(int step);
    // False for a rune that cannot be picked: each rune once, and three at most.
    bool pick(std::uint8_t rune);
    // Takes every pick back.
    void clear();
    // Starts the departure, when `can_activate`.
    void activate();
    std::optional<Event> advance(float seconds);

    // The bridge that has the picked runes in their order.
    std::optional<std::size_t> chosen() const;
    // After `Event::Departed`. `is_blocked`: the blocking flag of the chosen bridge is set.
    Outcome outcome(bool is_blocked) const;

private:
    std::span<const data::MoonBridge> bridges_;
    std::size_t at_;
    std::size_t shown_;
    // One bit for each bridge.
    std::uint8_t known_ = 0;
    std::array<std::uint8_t, runes_to_pick> picked_{};
    std::size_t picked_count_ = 0;
    bool is_departing_ = false;
    bool has_second_sounded_ = false;
    float seconds_left_ = 0;
};

} // namespace odl::rules
