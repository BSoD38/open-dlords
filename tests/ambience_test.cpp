#include "engine/rules/ambience.h"
#include "engine/rules/liquid_sounds.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <set>
#include <vector>

using namespace odl::rules;

namespace {

using Cues = std::set<std::int32_t>;

constexpr std::array<bool, Ambience::slots> silent{};

// Everything that each slot plays in a long time.
std::vector<Cues> heard_in(const Ambience::Surroundings& here) {
    std::minstd_rand random;
    Ambience ambience;
    std::vector<Cues> heard(Ambience::slots);
    for (int i = 0; i < 1000; ++i) {
        for (const auto& sound : ambience.advance(6, here, silent, random)) {
            heard.at(sound.slot).insert(sound.number);
        }
    }
    return heard;
}

} // namespace

TEST_CASE("ambience: a level plays the lists of its segment") {
    const Cues a{530, 531, 532, 533, 534, 535, 536, 537, 538};
    const Cues b{530, 531, 532, 536, 537, 538};
    const Cues j{559, 560, 561};
    CHECK(heard_in({.segment = 35}) == std::vector<Cues>{a, {}, {}});
    CHECK(heard_in({.segment = 9}) == std::vector<Cues>{b, {}, {}});
    CHECK(heard_in({.segment = 43}) == std::vector<Cues>{a, {539, 540, 543, 544, 545}, {}});
    CHECK(heard_in({.segment = 44}) == std::vector<Cues>{a, {554, 555, 556, 557, 558}, j});
    CHECK(heard_in({.segment = 49}) == std::vector<Cues>{b, {}, j});
    CHECK(heard_in({.segment = 0}) == std::vector<Cues>(3));
}

TEST_CASE("ambience: the overworld goes by the hour, but for the region of the red sky") {
    const std::vector<Cues> dawn{{505}, {503, 506}, {}};
    const std::vector<Cues> day{{500, 501, 502}, {504, 506}, {}};
    const std::vector<Cues> night{{507}, {508, 509, 510, 511, 512, 513}, {}};
    CHECK(heard_in({.hour = 5.9F}) == night);
    CHECK(heard_in({.hour = 6}) == dawn);
    CHECK(heard_in({.hour = 9}) == day);
    CHECK(heard_in({.hour = 17.9F}) == day);
    CHECK(heard_in({.hour = 18}) == dawn);
    CHECK(heard_in({.hour = 20}) == night);
    CHECK(heard_in({.red_sky = true, .hour = 12}) ==
          std::vector<Cues>{{554, 555, 556, 557, 558, 562, 563, 564}, {538, 542, 543, 544, 545, 547, 549}, {}});
}

TEST_CASE("ambience: a slot plays 3 to 6 seconds after its last sound, or later when that goes on") {
    std::minstd_rand random;
    Ambience ambience;
    constexpr float frame = 0.1F;
    const auto frames_until_the_next = [&](const std::array<bool, Ambience::slots>& playing, int most) {
        int frames = 1;
        while (frames < most && ambience.advance(frame, {.segment = 35}, playing, random).empty()) {
            ++frames;
        }
        return frames;
    };
    CHECK(frames_until_the_next(silent, 100) == 1);
    for (int i = 0; i < 100; ++i) {
        const int frames = frames_until_the_next(silent, 100);
        CHECK(frames >= 30);
        CHECK(frames <= 61);
    }
    CHECK(frames_until_the_next({true, false, false}, 1000) == 1000);
    CHECK(frames_until_the_next(silent, 100) <= 61);
}

TEST_CASE("ambience: a sound comes from far off, towards the high end of each axis") {
    std::minstd_rand random;
    Ambience ambience;
    for (int i = 0; i < 1000; ++i) {
        for (const auto& sound : ambience.advance(6, {.segment = 44}, silent, random)) {
            for (const float along : {sound.offset.x, sound.offset.y, sound.offset.z}) {
                CHECK(along >= 4608.0F);
                CHECK(along <= 11520.0F);
            }
        }
    }
}

TEST_CASE("the sounds of a player in a liquid") {
    using Within = LiquidSounds::Within;
    LiquidSounds sounds;
    CHECK(!sounds.advance({}).loop);
    auto heard = sounds.advance({.within = Within::Water, .fell_in = true});
    CHECK(heard.loop == 683);
    CHECK(heard.splash == 50);
    CHECK(!heard.gasp);
    CHECK(sounds.advance({.within = Within::Water, .in_a_level = true}).loop == 49);
    heard = sounds.advance({.within = Within::DeepWater});
    CHECK(heard.loop == 684);
    CHECK(!heard.splash);
    CHECK(sounds.advance({.within = Within::Water}).gasp == 662);
    CHECK(!sounds.advance({.within = Within::Water}).gasp);
    sounds.advance({.within = Within::DeepWater});
    CHECK(sounds.advance({.within = Within::Water, .is_female = true}).gasp == 665);
    CHECK(sounds.advance({.within = Within::Lava}).loop == 685);
}
