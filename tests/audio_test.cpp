#include "temporary_directory.h"
#include "wav_file.h"

#include "engine/audio/mixer.h"
#include "engine/audio/sound.h"
#include "engine/formats/io.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

using namespace odl;
using namespace odl::audio;
using doctest::Approx;

namespace {

constexpr std::uint32_t rate = 48000;
constexpr float tone = 0.5F;

// A constant level, so that what is heard is the gain.
Sound constant(std::size_t samples = rate) {
    return {std::vector<std::int16_t>(samples, static_cast<std::int16_t>(tone * 32768)), rate};
}

// The gain on each side once the fades are over, after `seconds`.
Levels heard(Mixer& mixer, float seconds = 0.1F) {
    std::vector<float> stereo(static_cast<std::size_t>(seconds * static_cast<float>(rate)) * 2);
    mixer.mix(stereo);
    return {stereo[stereo.size() - 2] / tone, stereo.back() / tone};
}

Place at(const formats::Vec3& position) { return {position, 1000, 8000}; }

} // namespace

TEST_CASE("audio: a file is decoded into one channel at its own rate") {
    const auto mono = decode(wav_file({100, -200, 300}, 11025));
    CHECK(mono.samples == std::vector<std::int16_t>{100, -200, 300});
    CHECK(mono.rate == 11025);
    CHECK(decode(wav_file({1000, 3000, -500, -1500}, 22050, 2)).samples == std::vector<std::int16_t>{2000, -1000});
    CHECK_THROWS_AS(decode(ByteBuilder().text("no sound at all").bytes), std::runtime_error);
    CHECK_THROWS_AS(decode({}), std::runtime_error);
}

TEST_CASE("audio: the volumes of a bus") {
    const Volumes half{0.5F, 0.5F, 0.5F, 1, 0};
    CHECK(gain_of(Bus::Music, half) == Approx(0.25F));
    CHECK(gain_of(Bus::Speech, half) == Approx(std::pow(0.25F, 5.0F / 3.0F)));
    CHECK(gain_of(Bus::Effects, half) == Approx(std::pow(0.5F, 5.0F / 3.0F)));
    CHECK(gain_of(Bus::Interface, half) == Approx(std::pow(0.5F, 5.0F / 3.0F)));
    CHECK(gain_of(Bus::Ambient, half) == 0.0F);
    CHECK(gain_of(Bus::Effects, {5, 1, 1, 5, 1}) == 1.0F);
}

TEST_CASE("audio: the levels of a sound by where it is from the listener") {
    // +X is to the right of a listener who looks along +Z.
    const Listener listener{{10, 0, 0}, {0, 0, 1}};
    const auto check = [&](const formats::Vec3& from_listener, float left, float right) {
        const auto levels = levels_at(at(from_listener + listener.position), listener);
        CAPTURE(from_listener.x);
        CAPTURE(from_listener.z);
        CHECK(levels.left == Approx(left));
        CHECK(levels.right == Approx(right));
    };
    check({0, 0, 0}, 0.5F, 0.5F);
    check({0, 0, 1000}, 0.5F, 0.5F);
    check({0, 0, 4000}, 0.125F, 0.125F);
    check({0, 0, -4000}, 0.75F * 0.125F, 0.75F * 0.125F);
    check({500, 0, 0}, 0, 1);
    check({-500, 0, 0}, 1, 0);
    check({500, 0, 500}, 0.25F, 0.75F);
    check({8001, 0, 0}, 0, 0);
    // Straight up there is no right.
    const auto above = levels_at(at({0, 500, 0}), {{}, {0, 1, 0}});
    CHECK(above.left == Approx(0.5F));
    CHECK(above.right == Approx(0.5F));
}

TEST_CASE("audio: the mixer plays at the levels of the place and the volumes") {
    const auto sound = constant();
    Mixer mixer(Output::Null);
    const auto check = [&](float left, float right) {
        const auto levels = heard(mixer);
        CHECK(levels.left == Approx(left).epsilon(0.001));
        CHECK(levels.right == Approx(right).epsilon(0.001));
    };
    const auto voice = mixer.play(sound, Bus::Effects, at({2000, 0, 2000}));
    REQUIRE(voice);
    const float gain = 1000 / std::hypot(2000.0F, 2000.0F);
    check(0.25F * gain, 0.75F * gain);
    mixer.move(*voice, {-500, 0, 0});
    check(1, 0);
    mixer.set_listener({{-500, 0, -4000}, {0, 0, 1}});
    check(0.125F, 0.125F);
    mixer.set_volumes({0.5F, 1, 1, 0.5F, 1});
    check(0.125F * std::pow(0.25F, 5.0F / 3.0F), 0.125F * std::pow(0.25F, 5.0F / 3.0F));

    mixer.stop(*voice);
    CHECK(!mixer.is_playing(*voice));
    check(0, 0);
}

TEST_CASE("audio: a sound lasts by its own rate, and its voice is known no more once it has ended") {
    auto sound = constant(1000);
    sound.rate = rate / 4;
    Mixer mixer(Output::Null);
    const auto first = mixer.play(sound, Bus::Interface);
    REQUIRE(first);
    CHECK(heard(mixer, 0.08F).left == Approx(0.5F));
    CHECK(mixer.is_playing(*first));
    heard(mixer);
    CHECK(!mixer.is_playing(*first));

    const auto second = mixer.play(sound, Bus::Interface);
    REQUIRE(second);
    mixer.stop(*first);
    CHECK(mixer.is_playing(*second));
    CHECK(!mixer.play({}, Bus::Interface));
}

TEST_CASE("audio: a sound plays eight times at most, and the quietest makes room for a louder one") {
    const std::vector<Sound> sounds(Mixer::max_voices / Mixer::max_voices_of_a_sound + 1, constant());
    Mixer mixer(Output::Null);
    std::optional<Mixer::VoiceId> quietest;
    for (std::size_t i = 0; i < Mixer::max_voices; ++i) {
        const float distance = i == 5 ? 7000.0F : 2000.0F;
        const auto voice = mixer.play(sounds[i / Mixer::max_voices_of_a_sound], Bus::Effects, at({0, 0, distance}));
        REQUIRE(voice);
        if (i == 5) {
            quietest = voice;
        }
    }
    CHECK(!mixer.play(sounds.front(), Bus::Effects));
    CHECK(!mixer.play(sounds.back(), Bus::Effects, at({0, 0, 7500})));
    CHECK(mixer.is_playing(*quietest));
    CHECK(mixer.play(sounds.back(), Bus::Effects, at({0, 0, 3000})));
    CHECK(!mixer.is_playing(*quietest));
}

TEST_CASE("audio: a loop goes on for as long as it is stated, at the place it is stated at") {
    const auto sound = constant(1000);
    Mixer mixer(Output::Null);
    mixer.set_loops({{1, &sound, Bus::Effects, at({0, 0, 1000})}});
    CHECK(heard(mixer).left == Approx(0.5F).epsilon(0.001));
    mixer.set_loops({{1, &sound, Bus::Effects, at({-4000, 0, 0})}});
    const auto levels = heard(mixer);
    CHECK(levels.left == Approx(0.25F).epsilon(0.001));
    CHECK(levels.right == Approx(0.0F));
    mixer.set_loops({{1, &sound, Bus::Effects, at({0, 0, 1000})}, {2, &sound, Bus::Effects, at({0, 0, 1000})}});
    CHECK(heard(mixer).left == Approx(1.0F).epsilon(0.001));
    mixer.set_loops({});
    CHECK(heard(mixer).left == 0.0F);
}

TEST_CASE("audio: all sounds of a bus stop together, and a loop that is still stated starts again") {
    const auto sound = constant(1000);
    Mixer mixer(Output::Null);
    const std::vector<Mixer::Loop> loops{{1, &sound, Bus::Ambient, at({0, 0, 1000})}};
    mixer.set_loops(loops);
    const auto effect = mixer.play(sound, Bus::Effects, at({0, 0, 1000}));
    const auto other = mixer.play(sound, Bus::Effects, at({0, 0, 1000}));
    REQUIRE(effect);
    REQUIRE(other);
    mixer.stop(Bus::Effects);
    CHECK(!mixer.is_playing(*effect));
    CHECK(!mixer.is_playing(*other));
    heard(mixer);
    CHECK(heard(mixer).left == Approx(0.5F).epsilon(0.001));
    mixer.stop(Bus::Ambient);
    heard(mixer);
    CHECK(heard(mixer).left == 0.0F);
    mixer.set_loops(loops);
    CHECK(heard(mixer).left == Approx(0.5F).epsilon(0.001));
}

TEST_CASE("audio: of a sound with many loops the eight loudest are heard, wherever the listener goes") {
    const auto sound = constant(1000);
    Mixer mixer(Output::Null);
    std::vector<Mixer::Loop> loops;
    for (std::uint64_t key = 0; key < 10; ++key) {
        const bool is_near = key < 8;
        loops.push_back({key, &sound, Bus::Effects, at({is_near ? -100.0F : -100000.0F, 0, 0})});
    }
    // The far ones are stated first.
    std::ranges::reverse(loops);
    mixer.set_loops(loops);
    CHECK(heard(mixer).left == Approx(8).epsilon(0.001));
    mixer.set_listener({{-100000, 0, 0}, {0, 0, 1}});
    mixer.set_loops(loops);
    // The voices of those that are given up are free once they have faded out.
    heard(mixer);
    mixer.set_loops(loops);
    CHECK(heard(mixer).left == Approx(2 * 0.5F).epsilon(0.001));
}

TEST_CASE("audio: a loop that gave its voice to louder sounds is heard again once there is room") {
    const std::vector<Sound> louder(Mixer::max_voices / Mixer::max_voices_of_a_sound, constant(1000));
    const auto sound = constant(1000);
    Mixer mixer(Output::Null);
    const std::vector<Mixer::Loop> loops{{1, &sound, Bus::Effects, at({-4000, 0, 0})}};
    mixer.set_loops(loops);
    for (std::size_t i = 0; i < Mixer::max_voices; ++i) {
        REQUIRE(mixer.play(louder[i / Mixer::max_voices_of_a_sound], Bus::Effects, at({500, 0, 0})));
    }
    mixer.set_loops(loops);
    CHECK(heard(mixer, 0.01F).left == Approx(0.0F));
    heard(mixer);
    mixer.set_loops(loops);
    CHECK(heard(mixer).left == Approx(0.25F).epsilon(0.001));
}

TEST_CASE("audio: a file is streamed, music at the full level of its channels") {
    const TemporaryDirectory folder;
    std::vector<std::int16_t> music;
    for (std::size_t i = 0; i < rate / 2; ++i) {
        music.push_back(16384);
        music.push_back(8192);
    }
    formats::write_file(folder.path / "music.wav", wav_file(music, rate, 2));
    formats::write_file(folder.path / "line.wav", wav_file(constant(rate / 2).samples, rate));
    Mixer mixer(Output::Null);
    mixer.set_volumes({0.5F, 1, 0.5F, 1, 1});
    const auto theme = mixer.stream(folder.path / "music.wav", Bus::Music);
    auto levels = heard(mixer);
    CHECK(levels.left == Approx(0.5F).epsilon(0.001));
    CHECK(levels.right == Approx(0.25F).epsilon(0.001));
    mixer.stop(theme);
    heard(mixer);
    const auto line = mixer.stream(folder.path / "line.wav", Bus::Speech, at({500, 0, 0}));
    levels = heard(mixer);
    CHECK(levels.left == Approx(0.0F));
    CHECK(levels.right == Approx(std::pow(0.25F, 5.0F / 3.0F)).epsilon(0.001));
    CHECK(mixer.is_playing(line));
    heard(mixer, 0.6F);
    CHECK(!mixer.is_playing(line));
    CHECK_THROWS_AS(mixer.stream(folder.path / "gone.wav", Bus::Speech), std::runtime_error);
}

TEST_CASE("audio: a paused stream keeps its voice, and goes on where it stopped") {
    const TemporaryDirectory folder;
    // One second at the full level, and then half of it. miniaudio reads the first two seconds at once, and what
    // follows on another thread, which a test would have to wait for.
    std::vector<std::int16_t> music(rate, 16384);
    music.insert(music.end(), rate / 2, 8192);
    formats::write_file(folder.path / "music.wav", wav_file(music, rate));
    Mixer mixer(Output::Null);
    const auto theme = mixer.stream(folder.path / "music.wav", Bus::Music);
    CHECK(heard(mixer, 0.5F).left == Approx(1.0F).epsilon(0.001));
    mixer.pause(theme, 0.2F);
    CHECK(heard(mixer).left == Approx(0.5F).epsilon(0.01));
    CHECK(mixer.is_playing(theme));
    CHECK(heard(mixer, 0.2F).left == Approx(0.0F));
    CHECK(!mixer.is_playing(theme));
    heard(mixer, 3);

    const std::vector<Sound> sounds(Mixer::max_voices / Mixer::max_voices_of_a_sound + 1, constant());
    for (std::size_t i = 0; i < Mixer::max_voices + 1; ++i) {
        mixer.play(sounds[i / Mixer::max_voices_of_a_sound], Bus::Ambient);
    }
    mixer.set_volumes({1, 1, 1, 1, 0});
    mixer.resume(theme, 0.2F);
    CHECK(heard(mixer).left == Approx(0.5F).epsilon(0.01));
    CHECK(heard(mixer).left == Approx(1.0F).epsilon(0.01));
    CHECK(mixer.is_playing(theme));
    CHECK(heard(mixer, 0.2F).left == Approx(0.5F).epsilon(0.01));
    heard(mixer, 1);
    CHECK(!mixer.is_playing(theme));
}

TEST_CASE("audio: a stream that fades out is resumed at once, and stopped for good") {
    const TemporaryDirectory folder;
    formats::write_file(folder.path / "music.wav", wav_file(constant(rate * 4).samples, rate));
    Mixer mixer(Output::Null);
    const auto theme = mixer.stream(folder.path / "music.wav", Bus::Music);
    heard(mixer);
    mixer.pause(theme, 0.4F);
    CHECK(heard(mixer, 0.2F).left == Approx(0.5F).epsilon(0.01));
    mixer.resume(theme, 0.2F);
    CHECK(heard(mixer).left == Approx(0.75F).epsilon(0.01));
    CHECK(heard(mixer, 0.5F).left == Approx(1.0F).epsilon(0.01));
    mixer.stop(theme, 0.4F);
    CHECK(!mixer.is_playing(theme));
    CHECK(heard(mixer, 0.2F).left == Approx(0.5F).epsilon(0.01));
    mixer.resume(theme);
    CHECK(heard(mixer, 0.3F).left == Approx(0.0F));

    const auto paused = mixer.stream(folder.path / "music.wav", Bus::Music);
    mixer.pause(paused);
    heard(mixer);
    mixer.stop(paused);
    mixer.resume(paused);
    CHECK(heard(mixer).left == Approx(0.0F));
}
