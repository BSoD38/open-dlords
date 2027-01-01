#pragma once

#include "engine/rules/dice.h"
#include "engine/rules/inventory.h"
#include "engine/rules/lock_attempt.h"
#include "engine/rules/spell_book.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

// The sounds that answer what the player does in the interface, as the game of the version in play has them: see
// "Interface" of docs/systems/audio.md. Each call tells what an action came to, and `take` returns the numbers in
// MONSOUND.DAT of the sounds to play for all of them since the last `take`.
class UiSounds {
public:
    explicit UiSounds(bool steam_version) : steam_version_(steam_version) {}

    void play(std::int32_t number) { numbers_.push_back(number); }
    std::vector<std::int32_t> take() { return std::exchange(numbers_, {}); }

    // The player drops an item, identifies one, mends one by its skill, or takes one out of the junk.
    void tried(bool worked) { play(worked ? bell : error); }
    // The player puts an item on, or moves it to another slot of its pack.
    void moved(bool worked) {
        if (steam_version_ && !worked) {
            play(error);
        }
    }
    void mended(odl::rules::Inventory::KitMend result) {
        using KitMend = odl::rules::Inventory::KitMend;
        play(result == KitMend::Failed ? error : result == KitMend::KitLeft ? kit_left : kit_used_up);
    }
    // The other refusals are silent.
    void cast(odl::rules::Refusal refusal) {
        using enum odl::rules::Refusal;
        switch (refusal) {
        case NotWorn:
        case NoCharge:
        case NoMana:
        case NoReagent:
        case NoWeapon:
        case NoTarget:
        case OutOfReach:
        case OnCooldown: play(error); break;
        default: break;
        }
    }
    void mixed(bool worked) { play_in_collectors(reagents, worked); }
    // The player raises an attribute or a skill, or has risen a level when the character page opens.
    void raised(bool worked) { play_in_collectors(skill, worked); }
    // The player picks something else for the character of a new game.
    void chose(bool changed) { play_in_collectors(skill, changed); }
    void chose_a_save() { play_in_collectors(save_button, true); }
    // Steam alone: the tag of a saved game has a character that it cannot have.
    void refused_a_tag() { play(error); }
    // Both versions have these for the message box of the Collector's Edition.
    void told() { play(bell); }
    void answered() { play(box_button); }
    // To be called before the press of BASH reaches `attempt`.
    void bash(const odl::rules::LockAttempt& attempt, std::minstd_rand& random) {
        if (attempt.is_steam_version() && attempt.can_start()) {
            play(chains_and_metal[static_cast<std::size_t>(odl::rules::below(random, 4))]);
            play(glances_and_wood[static_cast<std::size_t>(odl::rules::below(random, 4))]);
        }
    }

private:
    static constexpr std::int32_t error = 22;
    static constexpr std::int32_t box_button = 24;
    static constexpr std::int32_t bell = 25;
    static constexpr std::int32_t save_button = 26;
    static constexpr std::int32_t skill = 27;
    static constexpr std::int32_t reagents = 53;
    static constexpr std::int32_t kit_used_up = 421;
    static constexpr std::int32_t kit_left = 431;
    // Steam `007556f8`.
    static constexpr std::array<std::int32_t, 4> chains_and_metal{419, 420, 421, 422};
    static constexpr std::array<std::int32_t, 4> glances_and_wood{460, 485, 486, 487};

    void play_in_collectors(std::int32_t number, bool worked) {
        if (!steam_version_ && worked) {
            play(number);
        }
    }

    bool steam_version_;
    std::vector<std::int32_t> numbers_;
};
