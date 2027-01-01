#include "engine/rules/voices.h"

#include <algorithm>

namespace odl::rules {

namespace {

int random_below(std::minstd_rand& random, int below) {
    return std::uniform_int_distribution<int>(0, below - 1)(random);
}

// For the eighth race the numbers run past the end of the list (docs/original-faults.md).
constexpr std::int32_t last_sound = 741;

std::int32_t sex_of(const data::Character& character) {
    return character.is_female ? 1 : 0;
}

} // namespace

const formats::MonsterSoundRecord::Group* CreatureVoices::find(std::int16_t sound_set, std::size_t group) const {
    if (sound_set <= 0 || static_cast<std::size_t>(sound_set) > sets_.size() ||
        group >= formats::MonsterSoundRecord::group_count) {
        return nullptr;
    }
    return &sets_[static_cast<std::size_t>(sound_set) - 1].groups[group];
}

std::int32_t CreatureVoices::any_of(std::int16_t sound_set, std::size_t group, std::minstd_rand& random) const {
    const auto* found = find(sound_set, group);
    if (found == nullptr || found->sounds.empty()) {
        return 0;
    }
    return found->sounds[static_cast<std::size_t>(random_below(random, static_cast<int>(found->sounds.size())))];
}

void CreatureVoices::pass_time(std::size_t monster, float seconds) {
    for (auto& left : cooldowns_[monster]) {
        left = std::max(left - seconds, 0.0F);
    }
}

bool CreatureVoices::is_ready(std::size_t monster, Group group) const {
    const auto found = cooldowns_.find(monster);
    return found == cooldowns_.end() || found->second.at(group) <= 0.0F;
}

void CreatureVoices::start_cooldown(std::size_t monster, std::int16_t sound_set, Group group,
                                    std::minstd_rand& random) {
    const auto* found = find(sound_set, group);
    const auto seconds = found != nullptr ? static_cast<float>(found->cooldown) : 0.0F;
    cooldowns_[monster].at(group) = seconds * std::uniform_real_distribution(1.0F, 2.0F)(random);
}

std::optional<CreatureVoices::Group> CreatureVoices::of_a_cast(std::optional<std::size_t> action, bool silenced) {
    switch (action.value_or(0)) {
    case 0x44:
    case 0x5E: return Breathes;
    case 0x7E:
    case 0xA1: return BreathesOtherwise;
    default: return silenced ? std::nullopt : std::optional(Casts);
    }
}

std::int32_t cry_of_pain(const data::Character& character, std::minstd_rand& random) {
    const int one = random_below(random, 3);
    if (random_below(random, 3) == 0) {
        return 660 + 3 * sex_of(character) + one;
    }
    const auto number = 700 + 3 * (sex_of(character) + 2 * std::int32_t{character.race}) + one;
    return number <= last_sound ? number : 0;
}

std::int32_t cry_of_death(const data::Character& character) {
    return 630 + 2 * sex_of(character) + 4 * std::int32_t{character.race};
}

std::int32_t sound_of_drowning(const data::Character& character) {
    return character.is_female ? 679 : 681;
}

std::int32_t cough(const data::Character& character, std::minstd_rand& random) {
    const bool breathes_heavily = random_below(random, 4) == 0;
    return breathes_heavily ? 662 + 3 * sex_of(character) : 667 + sex_of(character);
}

float seconds_to_the_next_cough(std::minstd_rand& random) {
    return std::uniform_real_distribution(1.0F, 3.0F)(random);
}

} // namespace odl::rules
