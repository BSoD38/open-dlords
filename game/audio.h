#pragma once

#include "play.h"
#include "surrounding_sounds.h"

#include "engine/assets/sound_library.h"
#include "engine/audio/mixer.h"
#include "engine/formats/configuration.h"
#include "engine/rules/music.h"
#include "engine/simulation/spoken_lines.h"

#include <cstddef>
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string_view>
#include <vector>

// Plays what is heard of a game. Without an audio device it reports that, and the game is silent.
class GameAudio {
public:
    // Reads the sound effects on other threads. `game` has to outlive this object.
    explicit GameAudio(const Game& game);

    void set_volumes(const odl::formats::GameOptions& options);
    // Plays what `play` has come to since the last call, `seconds` ago, as heard from its camera. To be called once a
    // frame. `in_the_menu`: nothing of `play` is heard, and the music is that of the main menu.
    void advance(float seconds, Play& play, bool in_the_menu);
    // Plays a sound effect without a place, by its number in MONSOUND.DAT.
    void play_sound(std::int32_t number, odl::audio::Bus bus);
    // Stops the play and the music for a film. The music starts again with the next call of `advance`.
    void fall_silent();

private:
    // A sound that stays with a creature, given by its number.
    struct Follower {
        odl::audio::Mixer::VoiceId voice;
        std::uint32_t creature = 0;
    };

    // Stops what is heard of the play, but for the music.
    void silence_the_play();
    void start(const odl::simulation::Simulation::SoundStart& started);
    void follow(const Play& play);
    void speak(const odl::simulation::SpokenLines& lines);

    struct MusicPlayer {
        odl::rules::Music music;
        std::minstd_rand random{std::random_device{}()};
        // The gain of the volumes.
        float gain = 1;
        odl::audio::Mixer::VoiceId heard{};
        // The paused track that a fight has interrupted.
        odl::audio::Mixer::VoiceId interrupted{};
        // The tracks that are missing or broken, which are reported once.
        std::set<std::string_view> unplayable{};
    };

    void play_music(float seconds, const Play& play, bool in_the_menu);
    // Starts a file of the folder `music`. The id of no sound when it is missing or broken.
    odl::audio::Mixer::VoiceId start_track(std::string_view file);
    // Null when there is no such sound. Waits for the sounds that are still being read.
    const odl::audio::Sound* sound(std::int32_t number);

    const Game& game_;
    std::future<odl::assets::SoundLibrary> reading_;
    std::optional<odl::assets::SoundLibrary> sounds_;
    // Destroyed before the sounds that it plays.
    std::unique_ptr<odl::audio::Mixer> mixer_;
    std::vector<Follower> followers_;
    // The last sound of each door, by the door's id.
    std::map<std::uint32_t, odl::audio::Mixer::VoiceId> door_voices_;
    // The last line of each speaker, by its index among the actors.
    std::map<std::size_t, odl::audio::Mixer::VoiceId> speech_;
    // Of the last call of `advance`. `loads_` is that of `Play::loads`.
    bool in_the_menu_ = false;
    std::uint32_t loads_ = 0;
    MusicPlayer music_;
    SurroundingSounds surrounding_sounds_;
};
