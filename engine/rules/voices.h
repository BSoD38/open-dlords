#pragma once

#include "engine/data/character.h"
#include "engine/formats/data_tables.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <span>

// The voices of the creatures and of the player, by numbers of MONSOUND.DAT, where 0 is none. docs/systems/audio.md
// says when each is heard.
namespace odl::rules {

class CreatureVoices {
public:
    // The groups of D6MONSND.DAT.
    enum Group : std::size_t { Walks, Calls, Hurt, Dies, Attacks, Casts, Breathes = 8, BreathesOtherwise };

    // `sets` are the records of D6MONSND.DAT from number 1 on. They have to outlive this object.
    explicit CreatureVoices(std::span<const formats::MonsterSoundRecord> sets) : sets_(sets) {}

    // One of the sounds of a group at random.
    std::int32_t any_of(std::int16_t sound_set, std::size_t group, std::minstd_rand& random) const;

    // `Walks`, `Calls` and `Hurt` have a cooldown, which all creatures of one monster kind share (1.5C `00497eb0` and
    // `00497ef0`). Each of them passes the time of it in its own update, so that it is over sooner when they are many.
    void pass_time(std::size_t monster, float seconds);
    bool is_ready(std::size_t monster, Group group) const;
    void start_cooldown(std::size_t monster, std::int16_t sound_set, Group group, std::minstd_rand& random);

    // What a creature is heard with as it starts a cast with this action (1.5C `00423d9f`, Steam `004350d4`). Empty for
    // a silenced one, unless it breathes.
    static std::optional<Group> of_a_cast(std::optional<std::size_t> action, bool silenced);

private:
    const formats::MonsterSoundRecord::Group* find(std::int16_t sound_set, std::size_t group) const;

    std::span<const formats::MonsterSoundRecord> sets_;
    // In seconds, by the number of the monster record.
    std::map<std::size_t, std::array<float, 3>> cooldowns_;
};

// The player (1.5C `004176c0`, Steam `0041d440`).
std::int32_t cry_of_pain(const data::Character& character, std::minstd_rand& random);
std::int32_t cry_of_death(const data::Character& character);
// Heard beside the cry each time that a player without breath is hurt (1.5C `00496ac0`, Steam `004ac530`).
std::int32_t sound_of_drowning(const data::Character& character);
// A player who is ill coughs at once, and again and again (1.5C `00496db0`, Steam `004ac830`).
std::int32_t cough(const data::Character& character, std::minstd_rand& random);
float seconds_to_the_next_cough(std::minstd_rand& random);

} // namespace odl::rules
