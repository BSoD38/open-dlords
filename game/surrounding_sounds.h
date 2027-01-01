#pragma once

#include "play.h"

#include "engine/audio/mixer.h"
#include "engine/formats/vec3.h"
#include "engine/rules/ambience.h"
#include "engine/rules/liquid_sounds.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <vector>

// A sound that goes on for as long as it is stated, by its number in MONSOUND.DAT.
struct StatedLoop {
    // See `odl::audio::Mixer::Loop`.
    std::uint64_t key = 0;
    std::int32_t number = 0;
    odl::audio::Place place;
};
// Those of the props, of the effects, and of what glows on hands and weapons.
std::vector<StatedLoop> loops_around_the_player(const Play& play);

// What is heard all the time around the player: the loops, the sounds of water and lava, and the ambience.
class SurroundingSounds {
public:
    // Null when there is no such sound.
    using FindSound = std::function<const odl::audio::Sound*(std::int32_t number)>;

    // To be called once a frame, with the listener of `mixer` at the camera of `play`.
    void advance(float seconds, const Play& play, const FindSound& find, odl::audio::Mixer& mixer);

private:
    void play_ambience(float seconds, const Play& play, const FindSound& find, odl::audio::Mixer& mixer);

    // What the slots of the ambience played last.
    struct Ambient {
        odl::audio::Mixer::VoiceId voice;
        odl::formats::Vec3 offset;
    };
    std::array<std::optional<Ambient>, odl::rules::Ambience::slots> ambient_;
    odl::rules::Ambience ambience_;
    odl::rules::LiquidSounds liquid_sounds_;
    std::minstd_rand random_{std::random_device{}()};
};
