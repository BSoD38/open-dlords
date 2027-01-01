#include "engine/audio/mixer.h"

#include <miniaudio.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <numbers>
#include <stdexcept>
#include <string>
#include <utility>

namespace odl::audio {

namespace {

// In samples a second: that of `Output::Null`, and near that of any device.
constexpr std::uint32_t usual_rate = 48000;
// Against the clicks of a sudden change.
constexpr std::uint32_t fade_milliseconds = 10;

std::uint64_t milliseconds_of(float fade_seconds) {
    return std::max(static_cast<std::uint32_t>(fade_seconds * 1000), fade_milliseconds);
}

void check(ma_result result, const char* what) {
    if (result != MA_SUCCESS) {
        throw std::runtime_error(std::string(what) + ": " + ma_result_description(result));
    }
}

struct Engine {
    explicit Engine(Output output) {
        auto config = ma_engine_config_init();
        config.channels = 2;
        if (output == Output::Null) {
            config.noDevice = MA_TRUE;
            config.sampleRate = usual_rate;
        }
        config.defaultVolumeSmoothTimeInPCMFrames = usual_rate * fade_milliseconds / 1000;
        check(ma_engine_init(&config, &handle), "the audio device cannot be opened");
    }
    ~Engine() { ma_engine_uninit(&handle); }
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    ma_engine handle{};
};

struct Group {
    explicit Group(Engine& engine) {
        check(ma_sound_group_init(&engine.handle, MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &handle), "no sound group");
    }
    ~Group() { ma_sound_group_uninit(&handle); }
    Group(const Group&) = delete;
    Group& operator=(const Group&) = delete;

    ma_sound_group handle{};
};

struct Voice {
    Voice() = default;
    ~Voice() { release(); }
    Voice(const Voice&) = delete;
    Voice& operator=(const Voice&) = delete;

    void start(Engine& engine, Group& group, const Sound& what) {
        release();
        check(ma_audio_buffer_ref_init(ma_format_s16, 1, what.samples.data(), what.samples.size(), &source),
              "no sound source");
        source.sampleRate = what.rate;
        check(ma_sound_init_from_data_source(&engine.handle, &source, MA_SOUND_FLAG_NO_SPATIALIZATION, &group.handle,
                                             &handle),
              "no voice");
        sound = &what;
        in_use = true;
    }
    void stream(Engine& engine, Group& group, const std::filesystem::path& file) {
        release();
        // To know the length of an MP3 file, it would be read to its end first.
        constexpr ma_uint32 flags =
            MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION | MA_SOUND_FLAG_UNKNOWN_LENGTH;
#ifdef _WIN32
        const auto result = ma_sound_init_from_file_w(&engine.handle, file.c_str(), flags, &group.handle, nullptr, &handle);
#else
        const auto result = ma_sound_init_from_file(&engine.handle, file.c_str(), flags, &group.handle, nullptr, &handle);
#endif
        check(result, "a file that cannot be played");
        in_use = true;
    }
    void release() {
        ++generation;
        sound = nullptr;
        paused = false;
        if (std::exchange(in_use, false)) {
            ma_sound_uninit(&handle);
        }
    }
    bool is_playing() const { return in_use && ma_sound_is_playing(&handle) == MA_TRUE; }
    bool is_taken() const { return paused || is_playing(); }
    void set_levels(const Levels& levels) {
        loudest = std::max(levels.left, levels.right);
        ma_sound_set_volume(&handle, loudest);
        ma_sound_set_pan(&handle, loudest > 0 ? (levels.right - levels.left) / loudest : 0);
    }

    ma_audio_buffer_ref source{};
    ma_sound handle{};
    bool in_use = false;
    bool paused = false;
    // Null for a stream.
    const Sound* sound = nullptr;
    std::uint32_t generation = 0;
    Bus bus{};
    std::optional<Place> place;
    // The higher of the two levels.
    float loudest = 0;
};

} // namespace

float gain_of(Bus bus, const Volumes& volumes) {
    const auto within = [&](float volume) {
        return std::clamp(volumes.master, 0.0F, 1.0F) * std::clamp(volume, 0.0F, 1.0F);
    };
    const auto curved = [](float volume) { return std::pow(volume, 5.0F / 3.0F); };
    switch (bus) {
    case Bus::Music: return within(volumes.music);
    case Bus::Speech: return curved(within(volumes.speech));
    case Bus::Effects: return curved(within(volumes.effects));
    case Bus::Ambient: return curved(within(volumes.ambient));
    case Bus::Interface: return curved(within(1));
    }
    return 0;
}

Levels levels_at(const Place& place, const Listener& listener) {
    constexpr float behind = 0.75F;
    const auto offset = place.position - listener.position;
    const float distance = length(offset);
    if (distance > place.silent_beyond) {
        return {0, 0};
    }
    float gain = distance > place.full_within ? place.full_within / distance : 1.0F;
    const auto right = cross({0, 1, 0}, listener.ahead);
    const float reach = distance * length(right);
    float to_the_left = 0.5F;
    if (reach > 0) {
        to_the_left = std::acos(std::clamp(dot(right, offset) / reach, -1.0F, 1.0F)) / std::numbers::pi_v<float>;
    }
    if (dot(listener.ahead, offset) < 0) {
        gain *= behind;
    }
    return {gain * to_the_left, gain * (1 - to_the_left)};
}

struct Mixer::State {
    explicit State(Output output) : engine(output) { set_volumes({}); }

    void set_volumes(const Volumes& volumes) {
        for (std::size_t i = 0; i < bus_count; ++i) {
            gains[i] = gain_of(static_cast<Bus>(i), volumes);
            ma_sound_group_set_volume(&buses[i].handle, gains[i]);
        }
    }
    Levels levels_of(const std::optional<Place>& place) const { return place ? levels_at(*place, listener) : Levels{}; }
    float loudness(Bus bus, float loudest) const { return loudest * gains[static_cast<std::size_t>(bus)]; }
    float loudness(const Voice& voice) const {
        if (!voice.is_taken()) {
            return -1;
        }
        return voice.sound != nullptr ? loudness(voice.bus, voice.loudest) : std::numeric_limits<float>::max();
    }
    Voice& quietest() {
        return *std::ranges::min_element(voices, {}, [&](const Voice& voice) { return loudness(voice); });
    }
    VoiceId start(Voice& voice, Bus bus, const std::optional<Place>& place, const Levels& levels) {
        voice.bus = bus;
        voice.place = place;
        voice.set_levels(levels);
        check(ma_sound_start(&voice.handle), "a sound does not start");
        return {static_cast<std::size_t>(&voice - voices.data()), voice.generation};
    }
    Group& bus_of(Bus bus) { return buses[static_cast<std::size_t>(bus)]; }
    Voice* find(VoiceId id) {
        auto& voice = voices.at(id.slot);
        return voice.generation == id.generation && voice.is_taken() ? &voice : nullptr;
    }

    // The order of destruction matters: the voices play into the buses, and those into the engine.
    Engine engine;
    std::array<Group, bus_count> buses{Group(engine), Group(engine), Group(engine), Group(engine), Group(engine)};
    std::array<float, bus_count> gains{};
    std::array<Voice, max_voices> voices;
    std::map<std::uint64_t, VoiceId> loops;
    Listener listener;
};

Mixer::Mixer(Output output) : state_(std::make_unique<State>(output)) {}
Mixer::~Mixer() = default;

void Mixer::set_volumes(const Volumes& volumes) {
    state_->set_volumes(volumes);
}

void Mixer::set_listener(const Listener& listener) {
    state_->listener = listener;
    for (auto& voice : state_->voices) {
        if (voice.place && voice.is_taken()) {
            voice.set_levels(levels_at(*voice.place, listener));
        }
    }
}

std::optional<Mixer::VoiceId> Mixer::play(const Sound& sound, Bus bus, const std::optional<Place>& place) {
    auto& voices = state_->voices;
    const auto is_same = [&](const Voice& voice) { return voice.sound == &sound && voice.is_playing(); };
    if (sound.samples.empty() || std::ranges::count_if(voices, is_same) >= std::ptrdiff_t{max_voices_of_a_sound}) {
        return std::nullopt;
    }
    const auto levels = state_->levels_of(place);
    auto& voice = state_->quietest();
    if (state_->loudness(bus, std::max(levels.left, levels.right)) < state_->loudness(voice)) {
        return std::nullopt;
    }
    voice.start(state_->engine, state_->bus_of(bus), sound);
    return state_->start(voice, bus, place, levels);
}

Mixer::VoiceId Mixer::stream(const std::filesystem::path& file, Bus bus, const std::optional<Place>& place) {
    auto& voice = state_->quietest();
    voice.stream(state_->engine, state_->bus_of(bus), file);
    return state_->start(voice, bus, place, bus == Bus::Music ? Levels{1, 1} : state_->levels_of(place));
}

void Mixer::move(VoiceId id, const formats::Vec3& position) {
    if (auto* voice = state_->find(id); voice != nullptr && voice->place) {
        voice->place->position = position;
        voice->set_levels(state_->levels_of(voice->place));
    }
}

void Mixer::stop(VoiceId id, float fade_seconds) {
    if (auto* voice = state_->find(id)) {
        if (voice->is_playing()) {
            ma_sound_stop_with_fade_in_milliseconds(&voice->handle, milliseconds_of(fade_seconds));
        }
        voice->paused = false;
        ++voice->generation;
    }
}

void Mixer::stop(Bus bus) {
    for (std::size_t slot = 0; slot < max_voices; ++slot) {
        if (const auto& voice = state_->voices[slot]; voice.bus == bus) {
            stop(VoiceId{slot, voice.generation});
        }
    }
}

void Mixer::pause(VoiceId id, float fade_seconds) {
    if (auto* voice = state_->find(id); voice != nullptr && voice->is_playing()) {
        ma_sound_stop_with_fade_in_milliseconds(&voice->handle, milliseconds_of(fade_seconds));
        voice->paused = true;
    }
}

void Mixer::resume(VoiceId id, float fade_seconds) {
    if (auto* voice = state_->find(id); voice != nullptr && std::exchange(voice->paused, false)) {
        ma_sound_reset_stop_time(&voice->handle);
        constexpr float from_the_level_now = -1;
        ma_sound_set_fade_in_milliseconds(&voice->handle, from_the_level_now, 1, milliseconds_of(fade_seconds));
        ma_sound_start(&voice->handle);
    }
}

bool Mixer::is_playing(VoiceId id) const {
    const auto* voice = state_->find(id);
    return voice != nullptr && voice->is_playing();
}

void Mixer::set_loops(std::vector<Loop> loops) {
    std::ranges::stable_sort(loops, std::greater{}, [&](const Loop& loop) {
        const auto levels = levels_at(loop.place, state_->listener);
        return std::max(levels.left, levels.right);
    });
    std::map<const Sound*, std::size_t> loops_of;
    std::erase_if(loops, [&](const Loop& loop) { return ++loops_of[loop.sound] > max_voices_of_a_sound; });
    std::erase_if(state_->loops, [&](const auto& playing) {
        const auto& [key, voice] = playing;
        const auto wanted = std::ranges::find(loops, key, &Loop::key);
        if (wanted != loops.end() && is_playing(voice) && state_->voices.at(voice.slot).sound == wanted->sound) {
            return false;
        }
        stop(voice);
        return true;
    });
    for (const auto& loop : loops) {
        if (const auto playing = state_->loops.find(loop.key); playing != state_->loops.end()) {
            move(playing->second, loop.place.position);
        } else if (const auto voice = play(*loop.sound, loop.bus, loop.place)) {
            ma_sound_set_looping(&state_->voices.at(voice->slot).handle, MA_TRUE);
            state_->loops.emplace(loop.key, *voice);
        }
    }
}

void Mixer::mix(std::span<float> stereo) {
    check(ma_engine_read_pcm_frames(&state_->engine.handle, stereo.data(), stereo.size() / 2, nullptr),
          "the sounds cannot be mixed");
}

} // namespace odl::audio
