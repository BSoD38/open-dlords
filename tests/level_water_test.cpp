#include "engine/formats/byte_reader.h"
#include "engine/level/water.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <vector>

using namespace odl;

TEST_CASE("a wave picture holds how the heights fall to the right and downwards, going round at the edges") {
    const formats::IndexedPicture heights{3, 3, {10, 20, 40, 30, 60, 90, 100, 250, 0}};

    const auto waves = level::WavePicture::from_heights(heights);

    CHECK(waves.width == 3);
    CHECK(waves.height == 3);
    // A difference past what a signed byte holds comes round: 190 as -66, -230 as 26.
    CHECK(waves.slopes == std::vector<std::int8_t>{20, 70,  -30, -66, 10,  -90, 30,   -90, -60,
                                                   26, 30,  40,  6,   20,  100, 40,  -106, 50});
}

TEST_CASE("a wave picture of one height is level") {
    const auto waves = level::WavePicture::from_heights({1, 1, {77}});
    CHECK(waves.slopes == std::vector<std::int8_t>{0, 0});
    CHECK(level::WavePicture::from_heights({2, 1, {77, 200}}).slopes == std::vector<std::int8_t>{0, 0, 0, 0});
}

TEST_CASE("a wave picture refuses heights that do not fit their size") {
    using formats::FormatError;
    CHECK_THROWS_AS(level::WavePicture::from_heights({0, 1, {}}), FormatError);
    CHECK_THROWS_AS(level::WavePicture::from_heights({1, 0, {}}), FormatError);
    CHECK_THROWS_AS(level::WavePicture::from_heights({2, 2, {1, 2, 3}}), FormatError);
    CHECK_THROWS_AS(level::WavePicture::from_heights({2, 1, {1, 2, 3}}), FormatError);
    CHECK_THROWS_AS(level::WavePicture::from_heights({level::WavePicture::max_side + 1, 1, {}}), FormatError);
}

TEST_CASE("water slides its waves and turns them with the clock") {
    const auto still = level::WaterMotion::at(0.0);
    CHECK(still.slide == std::array{0.0F, 0.0F});
    CHECK(still.turn == std::array{1.0F, 0.0F});
    CHECK(level::WaterMotion{}.slide == still.slide);
    CHECK(level::WaterMotion{}.turn == still.turn);

    // 0.024 and 0.03 of the picture a second, and 7 radians.
    const auto later = level::WaterMotion::at(10.5);
    CHECK(later.slide[0] == doctest::Approx(0.252F));
    CHECK(later.slide[1] == doctest::Approx(0.315F));
    CHECK(later.turn[0] == doctest::Approx(std::cos(73.5)));
    CHECK(later.turn[1] == doctest::Approx(std::sin(73.5)));

    // Only the part of a side counts, however long the clock has run.
    const auto much_later = level::WaterMotion::at(360000.5);
    CHECK(much_later.slide[0] == doctest::Approx(0.012F).epsilon(0.001));
    CHECK(much_later.slide[1] == doctest::Approx(0.015F).epsilon(0.001));
    CHECK(much_later.turn[0] * much_later.turn[0] + much_later.turn[1] * much_later.turn[1] == doctest::Approx(1.0F));
    CHECK(much_later.turn[0] == doctest::Approx(std::cos(std::fmod(2520003.5, 2.0 * 3.14159265358979323846))));
}
