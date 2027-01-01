#pragma once

#include "engine/audio/sound.h"
#include "engine/formats/vec3.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace odl::audio {

// What a sound is part of, which says the volumes that apply to it.
enum class Bus : std::uint8_t { Music, Speech, Effects, Ambient, Interface };
inline constexpr std::size_t bus_count = 5;

// The volumes that the player sets, each from 0 to 1. The interface has the master volume alone.
struct Volumes {
    float master = 1;
    float music = 1;
    float speech = 1;
    float effects = 1;
    float ambient = 1;
};

float gain_of(Bus bus, const Volumes& volumes);

struct Listener {
    formats::Vec3 position;
    // Of length 1.
    formats::Vec3 ahead{0, 0, 1};
};

// Where a sound comes from, in world units.
struct Place {
    formats::Vec3 position;
    // The sound is at its loudest up to this distance, and cannot be heard beyond the other.
    float full_within = 0;
    float silent_beyond = 0;
};

struct Levels {
    float left = 0.5F;
    float right = 0.5F;
};

// docs/systems/audio.md, "Volume, direction and rate".
Levels levels_at(const Place& place, const Listener& listener);

// Null plays to nothing, and `Mixer::mix` gives what would be heard.
enum class Output : std::uint8_t { Device, Null };

// Plays sounds on the audio device, from a thread of its own. The functions are for one thread only.
class Mixer {
public:
    static constexpr std::size_t max_voices = 128;
    // The game's own limit. A sound that already plays this often is not started again.
    static constexpr std::size_t max_voices_of_a_sound = 8;

    // A sound that was started. It may have ended since.
    struct VoiceId {
        std::size_t slot = 0;
        std::uint32_t generation = 0;
    };

    // Throws when the device cannot be opened.
    explicit Mixer(Output output);
    ~Mixer();
    Mixer(const Mixer&) = delete;
    Mixer& operator=(const Mixer&) = delete;

    void set_volumes(const Volumes& volumes);
    void set_listener(const Listener& listener);

    // Starts `sound`, which has to outlive the mixer. A sound without a place is heard in the middle. When every voice
    // is taken, the quietest makes room, and the result is empty if that is the new one. A streamed one never does.
    std::optional<VoiceId> play(const Sound& sound, Bus bus, const std::optional<Place>& place = std::nullopt);
    // Starts an MP3 or WAV file, which is read from the disk while it plays, in place of the quietest effect when every
    // voice is taken. Without a place, music is heard at the full level of its two channels and the rest in the middle.
    // Throws when the file cannot be played.
    VoiceId stream(const std::filesystem::path& file, Bus bus, const std::optional<Place>& place = std::nullopt);
    // These do nothing with a sound that has ended.
    void move(VoiceId id, const formats::Vec3& position);
    // The fades of these three take at least 10 milliseconds, against clicks. A sound that is stopped is not playing
    // from now on, and one that is paused from the end of its fade. That one keeps its voice until it is stopped.
    void stop(VoiceId id, float fade_seconds = 0);
    void pause(VoiceId id, float fade_seconds = 0);
    void resume(VoiceId id, float fade_seconds = 0);
    // Stops every sound of `bus`.
    void stop(Bus bus);
    bool is_playing(VoiceId id) const;

    // A sound that starts again each time it ends.
    struct Loop {
        // The same for the same loop from one call to the next.
        std::uint64_t key = 0;
        // It has to outlive the mixer.
        const Sound* sound = nullptr;
        Bus bus{};
        Place place;
    };
    // Has these loops play, moves those that play already, and fades out every other. To be called once a frame: a loop
    // that finds no voice, or loses it, gets one as soon as there is room. Of a sound with more loops than
    // `max_voices_of_a_sound`, the loudest play.
    void set_loops(std::vector<Loop> loops);

    // Fills `stereo` with the next samples, left and right in turn. For `Output::Null` only.
    void mix(std::span<float> stereo);

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace odl::audio
