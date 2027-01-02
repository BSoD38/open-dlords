#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"
#include "engine/data/scene_rules.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>

namespace odl::rules {

// The attempt of a player at a lock or a trap, which the screen of either version plays (docs/systems/scene-logic.md;
// 1.5C `0043f9c0`, Steam `004530d0`). Leaving has no outcome.
class LockAttempt {
public:
    static constexpr std::size_t places = 7;
    static constexpr std::size_t max_wanted_symbols = 5;
    static constexpr float countdown_seconds = 3;

    // By the numbers that the game gives them. `Missed` and a `BashFailed` at a lock change nothing.
    enum class Outcome : std::uint8_t { Solved, Missed, Failed, BashFailed, Bashed };

    struct WantedSymbol {
        std::uint8_t symbol = 0;
        bool found = false;
    };
    // The numbers of the skills that a version goes by. Only Steam has Bash.
    struct Skills {
        int pick_locks = 0;
        int inspect = 0;
        int disarm_trap = 0;
        int bash = 0;
    };
    static constexpr Skills skills(bool steam_version) {
        return steam_version ? Skills{29, 28, 30, 36} : Skills{23, 24, 25, 0};
    }

    static bool is_lockpick(const data::ItemRecord& item) {
        return item.category == data::ItemRecord::Tool && item.kind == 0;
    }

    // `skills` are those of the version that the character is of, which need not be the one whose rules it goes by.
    // `effect` is 0 for a lock, and the effect of a trap otherwise.
    LockAttempt(bool steam_version, const Skills& skills, const data::Character& character, int effect, int level,
                bool jammed, const data::SceneRules& rules, std::minstd_rand& random);

    bool is_steam_version() const { return steam_version_; }

    // Whether the player may start or bash: not during the countdown or the run, and not at a jammed lock.
    bool can_start() const { return !ended_ && !running_ && countdown_ <= 0 && !(lock_ && jammed_); }
    // Begins the countdown, after which the pointer runs along the ring.
    void start();
    // The button BASH. Under the rules of the Collector's Edition the player tries by itself from then on. Under
    // Steam's each press adds to the progress, and a press that fails leaves the attempt open.
    std::optional<Outcome> bash(std::minstd_rand& random);
    // The item that the player chose to help, null for none; it counts until the pointer runs. Under the rules of the
    // Collector's Edition an item that is no lockpick leaves the chance as it is.
    void choose(const data::ItemRecord* item);
    // A click on the symbol `index` of `wanted_symbols`, which counts while the pointer runs and the player plays.
    std::optional<Outcome> pick(std::size_t index, std::minstd_rand& random);
    std::optional<Outcome> advance(float seconds, std::minstd_rand& random);

    const std::array<std::uint8_t, places>& ring() const { return ring_; }
    std::span<const WantedSymbol> wanted_symbols() const { return std::span(wanted_symbols_).first(count_); }
    // Where the pointer is, in places of the ring from its start.
    float position() const { return position_; }
    float countdown() const { return countdown_; }
    bool running() const { return running_; }
    bool automatic() const { return automatic_; }
    bool ended() const { return ended_; }
    bool jammed() const { return jammed_; }
    // In percent.
    int chance() const { return chance_; }
    // How well the player sees the symbols of the ring before the pointer runs, in percent.
    int inspect_chance() const { return inspect_chance_; }
    int bash_chance() const { return bash_chance_; }
    // Steam's rules: what the presses have added up to. Above 75 a press can succeed.
    int bash_progress() const { return bash_progress_; }

private:
    float speed() const;
    bool all_found() const;
    Outcome failed(bool by_bash, std::minstd_rand& random);
    Outcome end(Outcome outcome);

    bool steam_version_;
    bool lock_;
    int level_;
    bool jammed_;
    // The chance before a lockpick and before its limits.
    int base_ = 0;
    int chance_ = 0;
    int inspect_chance_ = 0;
    int bash_chance_ = 0;
    int bash_progress_ = 0;
    std::array<std::uint8_t, places> ring_{};
    std::array<WantedSymbol, max_wanted_symbols> wanted_symbols_{};
    std::size_t count_ = 0;
    float position_ = 0;
    float countdown_ = 0;
    // How many places of the ring the player has tried by itself.
    std::size_t tried_places_ = 0;
    bool running_ = false;
    bool automatic_ = false;
    bool ended_ = false;
};

} // namespace odl::rules
