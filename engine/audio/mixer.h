#pragma once

#include "engine/audio/sound.h"
#include "engine/formats/vec3.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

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
    // is taken, the quietest makes room, and the result is empty if that is the new one.
    std::optional<VoiceId> play(const Sound& sound, Bus bus, const std::optional<Place>& place = std::nullopt);
    // These do nothing with a sound that has ended.
    void move(VoiceId id, const formats::Vec3& position);
    void stop(VoiceId id);
    bool is_playing(VoiceId id) const;

    // Fills `stereo` with the next samples, left and right in turn. For `Output::Null` only.
    void mix(std::span<float> stereo);

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace odl::audio
