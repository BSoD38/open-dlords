#include "wav_file.h"

#include "engine/audio/mixer.h"
#include "engine/audio/sound.h"

#include <doctest/doctest.h>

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
