#include "engine/formats/byte_reader.h"
#include "engine/level/water.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <vector>

using namespace odl;

TEST_CASE("a wave bump map holds how the heights fall to the right and downwards, wrapping at the edges") {
    const formats::IndexedImage heights{3, 3, {10, 20, 40, 30, 60, 90, 100, 250, 0}};

    const auto waves = level::WaveBumpMap::from_heights(heights);

    CHECK(waves.width == 3);
    CHECK(waves.height == 3);
    // A difference outside the range of a signed byte wraps: 190 as -66, -230 as 26.
    CHECK(waves.slopes == std::vector<std::int8_t>{20, 70,  -30, -66, 10,  -90, 30,   -90, -60,
                                                   26, 30,  40,  6,   20,  100, 40,  -106, 50});
}

TEST_CASE("a wave bump map of constant height is flat") {
    const auto waves = level::WaveBumpMap::from_heights({1, 1, {77}});
    CHECK(waves.slopes == std::vector<std::int8_t>{0, 0});
    CHECK(level::WaveBumpMap::from_heights({2, 1, {77, 200}}).slopes == std::vector<std::int8_t>{0, 0, 0, 0});
}

TEST_CASE("a wave bump map refuses heights that do not match its dimensions") {
    using formats::FormatError;
    CHECK_THROWS_AS(level::WaveBumpMap::from_heights({0, 1, {}}), FormatError);
    CHECK_THROWS_AS(level::WaveBumpMap::from_heights({1, 0, {}}), FormatError);
    CHECK_THROWS_AS(level::WaveBumpMap::from_heights({2, 2, {1, 2, 3}}), FormatError);
    CHECK_THROWS_AS(level::WaveBumpMap::from_heights({2, 1, {1, 2, 3}}), FormatError);
    CHECK_THROWS_AS(level::WaveBumpMap::from_heights({level::WaveBumpMap::max_dimension + 1, 1, {}}), FormatError);
}

TEST_CASE("water scrolls its waves and rotates them with the clock") {
    const auto still = level::WaterMotion::at(0.0);
    CHECK(still.scroll == std::array{0.0F, 0.0F});
    CHECK(still.rotation == std::array{1.0F, 0.0F});
    CHECK(level::WaterMotion{}.scroll == still.scroll);
    CHECK(level::WaterMotion{}.rotation == still.rotation);

    // 0.024 and 0.03 of the bump map a second, and 7 radians.
    const auto later = level::WaterMotion::at(10.5);
    CHECK(later.scroll[0] == doctest::Approx(0.252F));
    CHECK(later.scroll[1] == doctest::Approx(0.315F));
    CHECK(later.rotation[0] == doctest::Approx(std::cos(73.5)));
    CHECK(later.rotation[1] == doctest::Approx(std::sin(73.5)));

    // Only the fractional part of the scroll counts, however long the clock has run.
    const auto much_later = level::WaterMotion::at(360000.5);
    CHECK(much_later.scroll[0] == doctest::Approx(0.012F).epsilon(0.001));
    CHECK(much_later.scroll[1] == doctest::Approx(0.015F).epsilon(0.001));
    CHECK(much_later.rotation[0] * much_later.rotation[0] +
          much_later.rotation[1] * much_later.rotation[1] == doctest::Approx(1.0F));
    CHECK(much_later.rotation[0] == doctest::Approx(std::cos(std::fmod(2520003.5, 2.0 * 3.14159265358979323846))));
}
