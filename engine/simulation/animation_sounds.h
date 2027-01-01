#pragma once

#include "engine/data/animation_sound_table.h"
#include "engine/model/playback.h"

#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace odl::simulation {

// Picks the sounds and the puffs of dust that are due while creatures and players are animated:
// docs/systems/audio.md.
class AnimationSounds {
public:
    struct Creature {
        std::uint32_t number = 0;
        std::size_t body_type = 0;
        const model::Playback& playback;
        const model::AnimationSet& animations;
    };

    // The table has to outlive this object.
    AnimationSounds(const data::AnimationSoundTable& table, bool on_terrain)
        : table_(&table), on_terrain_(on_terrain) {}

    // The cues whose frames the animations of a creature have reached in the `seconds` up to `now`.
    std::vector<data::AnimationSoundTable::Cue> due(const Creature& creature, double now, float seconds,
                                                    std::minstd_rand& random);

private:
    struct Played {
        std::uint32_t creature = 0;
        std::uint16_t sound = 0;
        double at = 0;
    };

    const data::AnimationSoundTable* table_;
    bool on_terrain_ = false;
    std::vector<Played> played_;
};

} // namespace odl::simulation
