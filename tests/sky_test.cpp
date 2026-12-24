#include "engine/sky/sky.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <set>
#include <span>
#include <vector>

using namespace odl;
using sky::Clouds;
using sky::Random;

namespace {

constexpr double red_sky_east = 393216.0;
constexpr double red_sky_north = 786432.0;
constexpr float turn = 2.0F * std::numbers::pi_v<float>;

float length_of(const formats::Vec3& v) {
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

constexpr std::array<sky::CloudPicture, 2> cloud_pictures{{{512, 512}, {256, 256}}};

// What `Random(12345)` gives the 24 clouds: the first four, and the heights and kinds of all.
constexpr std::array<std::array<float, 3>, 4> first_clouds{
    {{-1240.0F, 1951.0F, 2036.0F}, {-515.0F, 1115.0F, -26.0F}, {-899.0F, 1456.0F, -2837.0F}, {-962.0F, 1599.0F, 862.0F}}};
constexpr std::array<std::size_t, 24> cloud_kinds{1, 0, 1, 1, 1, 1, 0, 1, 1, 1, 0, 0, 0, 0, 1, 1, 0, 1, 1, 1, 0, 0, 1, 0};
// Clouds 2 and 18 are as high as each other, and so are 17 and 19.
constexpr std::array<std::size_t, 24> drawing_order{12, 15, 5,  0,  13, 22, 10, 21, 16, 20, 9, 3,
                                                    18, 2,  14, 19, 17, 23, 11, 4,  1,  7,  6, 8};

// `order` is of all the clouds, of which a frame draws those that are near enough to show.
void check_drawn_in(const Clouds& clouds, std::span<const std::size_t> order) {
    const auto all = clouds.all();
    const auto quads = clouds.quads();
    std::vector<std::size_t> shown;
    for (const auto number : order) {
        if (std::abs(all[number].z) <= 3040.0F) {
            shown.push_back(number);
        }
    }
    REQUIRE(quads.size() == shown.size());
    for (std::size_t i = 0; i < quads.size(); ++i) {
        CHECK(quads[i].corners[0].x == all[shown[i]].x);
        CHECK(quads[i].corners[1].z == all[shown[i]].z);
        CHECK(quads[i].picture == all[shown[i]].picture);
    }
}

data::SegmentTable segments_with_skies() {
    data::SegmentTable table;
    table.segments.resize(data::SegmentTable::segment_count);
    const auto with_fog = [](std::uint8_t rule) {
        data::SegmentSettings settings;
        settings.fog_colour = rule;
        return settings;
    };
    table.segments[0].settings = with_fog(1);
    table.segments[0].settings->terrain = true;
    table.segments[5].settings = with_fog(2);
    table.segments[15].settings = with_fog(1);
    table.segments[46].settings = with_fog(1);
    return table;
}

} // namespace

TEST_CASE("the game's random numbers come by one multiplication, and are cut to the limit asked for") {
    Random random(1);
    CHECK(random.below(65536) == 479);
    CHECK(random.below(65536) == 5939);
    CHECK(random.below(65536) == 19323);
    CHECK(random.below(65536) == 46751);

    Random other(12345);
    CHECK(other.below(1024) == 305);
    CHECK(other.below(1024) == 851);
    CHECK(other.below(256) == 231);

    Random many(77);
    for (int i = 0; i < 1000; ++i) {
        CHECK(many.below(8) < 8);
    }
}

TEST_CASE("the stars are scattered by two angles, each with a brightness of its own") {
    Random random(12345);
    const auto stars = sky::stars(random);
    REQUIRE(stars.size() == 1024);
    CHECK(sky::star_count == 1024);

    SUBCASE("the first angle lifts a star towards north or south, the second turns it about that axis") {
        const float first = 305.0F / 1024.0F * turn;
        const float second = 851.0F / 1024.0F * turn;
        CHECK(stars[0].direction.x == doctest::Approx(std::cos(first) * std::cos(second)).epsilon(1e-5));
        CHECK(stars[0].direction.y == doctest::Approx(std::cos(first) * std::sin(second)).epsilon(1e-5));
        CHECK(stars[0].direction.z == doctest::Approx(std::sin(first)).epsilon(1e-5));
        CHECK(stars[0].brightness == 231);

        const float next_first = 539.0F / 1024.0F * turn;
        CHECK(stars[1].direction.z == doctest::Approx(std::sin(next_first)).epsilon(1e-5));
        CHECK(stars[1].brightness == 126);
    }
    SUBCASE("the brightness goes from none to all of it") {
        const auto with = [&](std::uint8_t brightness) {
            return std::count_if(stars.begin(), stars.end(),
                                 [&](const sky::Star& star) { return star.brightness == brightness; });
        };
        CHECK(with(0) == 7);
        CHECK(with(255) == 3);
        std::uint32_t sum = 0;
        for (const auto& star : stars) {
            sum += star.brightness;
        }
        CHECK(sum == 130769);
    }
    SUBCASE("every star is one unit from the eye") {
        for (const auto& star : stars) {
            CHECK(length_of(star.direction) == doctest::Approx(1.0F).epsilon(1e-5));
        }
    }
    SUBCASE("they crowd towards north and south, and as many are under the horizon as over it") {
        const auto count = [&](auto&& which) { return std::count_if(stars.begin(), stars.end(), which); };
        const auto north_or_south = count([](const sky::Star& star) { return std::abs(star.direction.z) > 0.9F; });
        const auto east_or_west = count([](const sky::Star& star) { return std::abs(star.direction.x) > 0.9F; });
        const auto overhead_or_below = count([](const sky::Star& star) { return std::abs(star.direction.y) > 0.9F; });
        CHECK(north_or_south > 2 * east_or_west);
        CHECK(north_or_south > 2 * overhead_or_below);
        const auto above = count([](const sky::Star& star) { return star.direction.y > 0.0F; });
        CHECK(above > 400);
        CHECK(above < 624);
    }
    SUBCASE("the same numbers give the same stars, and others give others") {
        Random again(12345);
        CHECK(sky::stars(again) == stars);
        Random another(54321);
        CHECK(sky::stars(another) != stars);
    }
    SUBCASE("each star takes three numbers") {
        Random counted(12345);
        for (std::size_t i = 0; i < sky::star_count * 3; ++i) {
            counted.below(2);
        }
        CHECK(counted.below(65536) == random.below(65536));
    }
}

TEST_CASE("the daylight takes the stars away, all of them from four fifths of it on") {
    CHECK(sky::star_strength(0.0F) == doctest::Approx(0.8F));
    CHECK(sky::star_strength(0.25F) == doctest::Approx(0.55F));
    CHECK(sky::star_strength(0.75F) == doctest::Approx(0.05F));
    CHECK(sky::star_strength(0.8F) == 0.0F);
    CHECK(sky::star_strength(1.0F) == 0.0F);
}

TEST_CASE("a star is a grey of its brightness, mixed with the colour of the fog") {
    const std::array<std::uint8_t, 3> night{11, 15, 24};

    SUBCASE("by how strongly the stars show, cut to whole numbers") {
        CHECK(sky::star_colour(200, 0, night, 0.8F) == std::array<std::uint8_t, 3>{162, 163, 164});
        CHECK(sky::star_colour(200, 0, night, 0.5F) == std::array<std::uint8_t, 3>{105, 107, 112});
        CHECK(sky::star_colour(200, 0, night, 0.0F) == night);
        CHECK(sky::star_colour(200, 0, night, 1.0F) == std::array<std::uint8_t, 3>{200, 200, 200});
    }
    SUBCASE("a star darker than the fog is darker than the fog") {
        CHECK(sky::star_colour(0, 0, {48, 108, 120}, 0.5F) == std::array<std::uint8_t, 3>{24, 54, 60});
    }
    SUBCASE("a twinkle changes the brightness, which stays within a byte") {
        CHECK(sky::star_colour(200, 26, night, 1.0F) == std::array<std::uint8_t, 3>{226, 226, 226});
        CHECK(sky::star_colour(200, -16, night, 1.0F) == std::array<std::uint8_t, 3>{184, 184, 184});
        CHECK(sky::star_colour(250, 26, night, 1.0F) == std::array<std::uint8_t, 3>{255, 255, 255});
        CHECK(sky::star_colour(5, -16, night, 1.0F) == std::array<std::uint8_t, 3>{0, 0, 0});
        CHECK(sky::star_colour(5, -16, night, 0.8F) == std::array<std::uint8_t, 3>{2, 3, 4});
    }
}

TEST_CASE("a star twinkles by one of eight steps, six apart, more of them up than down") {
    CHECK(sky::star_twinkle_chances == 8);
    CHECK(sky::star_twinkle(0) == -16);
    CHECK(sky::star_twinkle(1) == -10);
    CHECK(sky::star_twinkle(2) == -4);
    CHECK(sky::star_twinkle(3) == 2);
    CHECK(sky::star_twinkle(7) == 26);
}

TEST_CASE("which way a star twinkles goes by the star and the clock") {
    CHECK(sky::scrambled(0) == 0);
    CHECK(sky::scrambled(1) == 0x688990C0);
    CHECK(sky::scrambled(2) == 0xD1132181);
    CHECK(sky::scrambled(1023) == 0x8A4E59C5);

    SUBCASE("stars at one time of the clock have chances of their own") {
        const std::array<std::uint32_t, 8> at_the_start{0, 2, 1, 3, 4, 6, 0, 2};
        for (std::uint32_t star = 0; star < at_the_start.size(); ++star) {
            CHECK(sky::star_chance(star, 0) == at_the_start[star]);
        }
    }
    SUBCASE("a star keeps its chance for 256 parts of the clock, from a moment of its own") {
        // Star 5 is 62 parts ahead of the clock and star 6 is 187.
        for (std::uint32_t clock = 0; clock < 256 - 62; ++clock) {
            CHECK(sky::star_chance(5, clock) == 6);
        }
        CHECK(sky::star_chance(5, 255) == 6);
        CHECK(sky::star_chance(5, 256 + 255 - 62) == 6);
        CHECK(sky::star_chance(5, 512) == 1);
        CHECK(sky::star_chance(5, 100000) == 2);
        CHECK(sky::star_chance(6, 256 - 187 - 1) == sky::star_chance(6, 0));
        CHECK(sky::star_chance(6, 256 - 187) == sky::star_chance(6, 256));
    }
    SUBCASE("every chance comes up about as often as the others") {
        std::array<int, 8> seen{};
        for (std::uint32_t star = 0; star < sky::star_count; ++star) {
            for (std::uint32_t twinkle = 0; twinkle < 16; ++twinkle) {
                const auto chance = sky::star_chance(star, twinkle * 256);
                REQUIRE(chance < sky::star_twinkle_chances);
                ++seen[chance];
            }
        }
        for (const int times : seen) {
            CHECK(times > 1800);
            CHECK(times < 2300);
        }
    }
}

TEST_CASE("the moon goes over the sky from east to west in the night") {
    const auto at = [](float hour) { return sky::moon_direction(hour); };

    SUBCASE("it is overhead at midnight") {
        CHECK(at(0.0F).x == doctest::Approx(0.0F).epsilon(1e-5));
        CHECK(at(0.0F).y == doctest::Approx(1.0F));
        CHECK(at(24.0F).y == doctest::Approx(1.0F));
    }
    SUBCASE("it never leaves the plane that stands east to west") {
        for (float hour = 0.0F; hour < 24.0F; hour += 0.37F) {
            CHECK(at(hour).z == 0.0F);
            CHECK(length_of(at(hour)) == doctest::Approx(1.0F).epsilon(1e-5));
        }
    }
    SUBCASE("it turns by two thirds of an angle unit a minute, and rises at 17:36 and sets at 6:24") {
        CHECK(at(17.6F).x == doctest::Approx(1.0F));
        CHECK(at(17.6F).y == doctest::Approx(0.0F).epsilon(1e-4));
        CHECK(at(6.4F).x == doctest::Approx(-1.0F));
        CHECK(at(6.4F).y == doctest::Approx(0.0F).epsilon(1e-4));
        // At six in the evening it has turned by 16 angle units.
        CHECK(at(18.0F).x == doctest::Approx(std::cos(16.0F / 1024.0F * turn)));
        CHECK(at(18.0F).y == doctest::Approx(std::sin(16.0F / 1024.0F * turn)));
        CHECK(at(21.0F).x > 0.0F);
        CHECK(at(3.0F).x < 0.0F);
        CHECK(at(3.0F).x == doctest::Approx(-at(21.0F).x));
        CHECK(at(3.0F).y == doctest::Approx(at(21.0F).y));
    }
    SUBCASE("by day it is under the horizon, lowest a little after noon") {
        CHECK(at(12.0F).y < -0.9F);
        CHECK(at(9.0F).y < 0.0F);
        CHECK(at(15.0F).y < 0.0F);
        // The turn of a day is 960 angle units and not the full 1024: the moon jumps at noon.
        CHECK(at(11.99F).x == doctest::Approx(std::cos(736.0F / 1024.0F * turn)).epsilon(0.01));
        CHECK(at(12.0F).x == doctest::Approx(std::cos(-224.0F / 1024.0F * turn)).epsilon(0.01));
    }
}

TEST_CASE("the moon's picture faces the camera's plane, the other way round from left to right") {
    const formats::Vec3 ahead{0.0F, 0.0F, 1.0F};
    const formats::Vec3 right{1.0F, 0.0F, 0.0F};
    const formats::Vec3 up{0.0F, 1.0F, 0.0F};
    const auto corners = sky::moon_corners(ahead, right, up, 128, 64);

    // Twelve units to a pixel.
    CHECK(corners[0] == formats::Vec3{-768.0F, 384.0F, 16384.0F});
    CHECK(corners[1] == formats::Vec3{768.0F, 384.0F, 16384.0F});
    CHECK(corners[2] == formats::Vec3{768.0F, -384.0F, 16384.0F});
    CHECK(corners[3] == formats::Vec3{-768.0F, -384.0F, 16384.0F});
    // The corner on the camera's left at the top shows the picture's right at the top.
    CHECK(sky::picture_corners[0] == std::array<float, 2>{1.0F, 0.0F});
    CHECK(sky::picture_corners[1] == std::array<float, 2>{0.0F, 0.0F});
    CHECK(sky::picture_corners[2] == std::array<float, 2>{0.0F, 1.0F});
    CHECK(sky::picture_corners[3] == std::array<float, 2>{1.0F, 1.0F});

    SUBCASE("it stands by the camera's axes wherever it is in the sky") {
        const formats::Vec3 east{1.0F, 0.0F, 0.0F};
        const formats::Vec3 south{0.0F, 0.0F, -1.0F};
        const auto in_the_east = sky::moon_corners(east, south, up, 128, 128);
        CHECK(in_the_east[0] == formats::Vec3{16384.0F, 768.0F, 768.0F});
        CHECK(in_the_east[2] == formats::Vec3{16384.0F, -768.0F, -768.0F});
    }
}

TEST_CASE("the red sky takes the moon and the stars away, in the Collector's Edition on every level too") {
    const double inside_x = red_sky_east - 1.0;
    const double inside_z = red_sky_north - 1.0;

    SUBCASE("on the overworld's first segment in both releases") {
        for (const auto& rules : {sky::collectors_rules, sky::steam_rules}) {
            CHECK(sky::under_red_sky(rules, 0, inside_x, inside_z));
            CHECK_FALSE(sky::under_red_sky(rules, 0, red_sky_east, inside_z));
            CHECK_FALSE(sky::under_red_sky(rules, 0, inside_x, red_sky_north));
        }
    }
    SUBCASE("in any other segment in the Collector's Edition alone") {
        CHECK(sky::under_red_sky(sky::collectors_rules, 1, inside_x, inside_z));
        CHECK(sky::under_red_sky(sky::collectors_rules, 15, 18688.0, -48800.0));
        CHECK_FALSE(sky::under_red_sky(sky::collectors_rules, 15, red_sky_east, 0.0));
        CHECK_FALSE(sky::under_red_sky(sky::steam_rules, 1, inside_x, inside_z));
        CHECK_FALSE(sky::under_red_sky(sky::steam_rules, 15, 18688.0, -48800.0));
    }
    SUBCASE("the clouds are the red sky's own on the first segment alone") {
        CHECK(sky::clouds_of_the_red_sky(0, inside_x, inside_z));
        CHECK_FALSE(sky::clouds_of_the_red_sky(0, red_sky_east, inside_z));
        CHECK_FALSE(sky::clouds_of_the_red_sky(0, inside_x, red_sky_north));
        CHECK_FALSE(sky::clouds_of_the_red_sky(1, inside_x, inside_z));
        CHECK_FALSE(sky::clouds_of_the_red_sky(15, 0.0, 0.0));
    }
}

TEST_CASE("a level is under the sky in the segments whose fog goes by the day") {
    const auto segments = segments_with_skies();

    CHECK(sky::over_level(segments, 15, 1));
    CHECK(sky::over_level(segments, 15, 2));
    CHECK(sky::over_level(segments, 15, 9));
    SUBCASE("not in a closed segment, nor on the overworld, which has a sky of its own") {
        CHECK_FALSE(sky::over_level(segments, 5, 1));
        CHECK_FALSE(sky::over_level(segments, 0, 1));
    }
    SUBCASE("not in a segment without settings, nor in one the table does not have") {
        CHECK_FALSE(sky::over_level(segments, 16, 1));
        CHECK_FALSE(sky::over_level(segments, data::SegmentTable::segment_count, 1));
    }
    SUBCASE("segment 46 has it on its first level alone") {
        CHECK(sky::over_level(segments, 46, 1));
        CHECK_FALSE(sky::over_level(segments, 46, 2));
        CHECK_FALSE(sky::over_level(segments, 46, 3));
    }
}

TEST_CASE("the clouds are scattered over a field round the eye") {
    const Clouds clouds(Random(12345), cloud_pictures);
    const auto all = clouds.all();
    REQUIRE(all.size() == Clouds::count);
    REQUIRE(Clouds::count == 24);

    SUBCASE("each by four numbers: east, north, height and picture") {
        for (std::size_t i = 0; i < first_clouds.size(); ++i) {
            CHECK(all[i].x == first_clouds[i][0]);
            CHECK(all[i].y == first_clouds[i][1]);
            CHECK(all[i].z == first_clouds[i][2]);
        }
        for (std::size_t i = 0; i < all.size(); ++i) {
            CHECK(all[i].picture == cloud_kinds[i]);
        }
    }
    SUBCASE("within 3,072 units east and north, and from 1,024 to 2,047 high") {
        for (const auto& cloud : all) {
            CHECK(cloud.x >= -Clouds::field);
            CHECK(cloud.x < Clouds::field);
            CHECK(cloud.z >= -Clouds::field);
            CHECK(cloud.z < Clouds::field);
            CHECK(cloud.y >= 1024.0F);
            CHECK(cloud.y < 2048.0F);
        }
    }
    SUBCASE("eight units to a pixel of its picture") {
        for (const auto& cloud : all) {
            CHECK(cloud.width == (cloud.picture == 0 ? 4096.0F : 2048.0F));
            CHECK(cloud.depth == cloud.width);
        }
        const Clouds others(Random(12345), {{{100, 50}, {30, 20}}});
        for (const auto& cloud : others.all()) {
            CHECK(cloud.width == (cloud.picture == 0 ? 800.0F : 240.0F));
            CHECK(cloud.depth == (cloud.picture == 0 ? 400.0F : 160.0F));
        }
    }
}

TEST_CASE("the clouds drift north, and one that has gone comes anew in the south") {
    Clouds clouds(Random(12345), cloud_pictures);
    const std::vector<sky::Cloud> before(clouds.all().begin(), clouds.all().end());

    SUBCASE("by 16 units a second") {
        clouds.advance(2.5F);
        for (std::size_t i = 0; i < before.size(); ++i) {
            CHECK(clouds.all()[i].z == doctest::Approx(before[i].z + 40.0F));
            CHECK(clouds.all()[i].x == before[i].x);
            CHECK(clouds.all()[i].y == before[i].y);
            CHECK(clouds.all()[i].picture == before[i].picture);
        }
    }
    SUBCASE("at 3,072 units north it is placed anew, its far edge where the field begins") {
        // Cloud 17 is the farthest north, at 2,916: 156 units short. A sixteenth of a second
        // is one unit, to the last bit.
        for (int unit = 0; unit < 155; ++unit) {
            clouds.advance(1.0F / 16.0F);
        }
        CHECK(clouds.all()[17].z == 3071.0F);
        CHECK(clouds.all()[17].x == before[17].x);
        clouds.advance(1.0F / 16.0F);
        const auto& anew = clouds.all()[17];
        // The next three numbers after those of the 24 clouds.
        CHECK(anew.x == 2427.0F);
        CHECK(anew.y == 1336.0F);
        CHECK(anew.picture == 0);
        CHECK(anew.width == 4096.0F);
        CHECK(anew.z == -3072.0F - 4096.0F);
        // No other has gone.
        for (std::size_t i = 0; i < before.size(); ++i) {
            if (i != 17) {
                CHECK(clouds.all()[i].x == before[i].x);
                CHECK(clouds.all()[i].z == before[i].z + 156.0F);
            }
        }
    }
    SUBCASE("for as long as it goes on") {
        for (int i = 0; i < 4000; ++i) {
            clouds.advance(0.05F);
        }
        for (const auto& cloud : clouds.all()) {
            CHECK(cloud.z < Clouds::field);
            CHECK(cloud.z >= -Clouds::field - cloud.depth);
        }
    }
    SUBCASE("a long time passes in steps of a tenth of a second, so that the clouds do not come anew together") {
        // Long enough for every cloud to cross the field.
        clouds.advance(1000.0F);
        std::set<long> places;
        for (const auto& cloud : clouds.all()) {
            CHECK(cloud.z < Clouds::field);
            CHECK(cloud.z >= -Clouds::field - cloud.depth);
            places.insert(std::lround(cloud.z / 16.0F));
        }
        CHECK(places.size() > Clouds::count / 2);

        Clouds stepped(Random(12345), cloud_pictures);
        for (int i = 0; i < 10000; ++i) {
            stepped.advance(0.1F);
        }
        for (std::size_t i = 0; i < Clouds::count; ++i) {
            CHECK(stepped.all()[i].x == clouds.all()[i].x);
            CHECK(stepped.all()[i].z == doctest::Approx(clouds.all()[i].z).epsilon(0.01));
        }
    }
    SUBCASE("no time and time that goes back change nothing") {
        clouds.advance(0.0F);
        clouds.advance(-3.0F);
        for (std::size_t i = 0; i < before.size(); ++i) {
            CHECK(clouds.all()[i] == before[i]);
        }
    }
}

TEST_CASE("a frame draws the clouds from the highest down") {
    Clouds clouds(Random(12345), cloud_pictures);
    const auto quads = clouds.quads();

    SUBCASE("those of one height in the order the game's sorting leaves them in") {
        check_drawn_in(clouds, drawing_order);
        for (std::size_t i = 1; i < quads.size(); ++i) {
            const auto height = [](const sky::CloudQuad& quad) {
                return std::max(quad.corners[0].y, quad.corners[2].y);
            };
            CHECK(height(quads[i - 1]) >= height(quads[i]));
        }
    }
    SUBCASE("the sorting changes two clouds about for a higher one alone, not for one as high") {
        // What `Random(11)` gives, of which clouds 4 and 15 are as high as each other.
        constexpr std::array<std::size_t, 24> order{10, 1,  12, 9, 8,  18, 17, 4, 15, 7,  5,  11,
                                                    23, 3,  21, 14, 6, 0,  20, 22, 13, 19, 2,  16};
        const Clouds others(Random(11), cloud_pictures);
        CHECK(others.all()[4].y == others.all()[15].y);
        check_drawn_in(others, order);
    }
    SUBCASE("and again after the clouds have come anew at other heights and drifted into sight") {
        const std::vector<sky::Cloud> before(clouds.all().begin(), clouds.all().end());
        clouds.advance(400.0F);
        for (std::size_t i = 0; i < before.size(); ++i) {
            CHECK(clouds.all()[i] != before[i]);
        }
        const auto after = clouds.quads();
        CHECK(after.size() == 10);
        std::set<float> heights;
        float last = 4096.0F;
        for (const auto& quad : after) {
            const float height = std::max(quad.corners[0].y, quad.corners[2].y);
            CHECK(height <= last);
            last = height;
            heights.insert(height);
        }
        CHECK(heights.size() == 10);
    }
}

TEST_CASE("a cloud lies level, its edge that is farther from the eye hanging lower") {
    // One cloud alone decides what the others are: a field of pictures of one size.
    const std::array<sky::CloudPicture, 2> same{{{512, 512}, {512, 512}}};
    const Clouds clouds(Random(12345), same);
    const auto all = clouds.all();

    // Cloud 3 lies 862 units north, cloud 1 a little south and cloud 4 far south.
    const auto quad_of = [&](std::size_t number) {
        for (const auto& quad : clouds.quads()) {
            if (quad.corners[0].x == all[number].x && quad.corners[0].z == all[number].z) {
                return quad;
            }
        }
        FAIL("the cloud is not drawn");
        return sky::CloudQuad{};
    };

    SUBCASE("its corners go round from the south-west by the south-east") {
        const auto quad = quad_of(3);
        CHECK(quad.corners[0].x == -962.0F);
        CHECK(quad.corners[1].x == -962.0F + 4096.0F);
        CHECK(quad.corners[2].x == -962.0F + 4096.0F);
        CHECK(quad.corners[3].x == -962.0F);
        CHECK(quad.corners[0].z == 862.0F);
        CHECK(quad.corners[1].z == 862.0F);
        CHECK(quad.corners[2].z == 862.0F + 4096.0F);
        CHECK(quad.corners[3].z == 862.0F + 4096.0F);
    }
    SUBCASE("north of the eye its north edge hangs, by half a pixel's worth of its picture at the field's end") {
        const auto quad = quad_of(3);
        CHECK(quad.corners[0].y == 1599.0F);
        CHECK(quad.corners[1].y == 1599.0F);
        // 862 of 3,072 units north, and 256 units at the end.
        const float hanging = 1599.0F - 862.0F / 3072.0F * 256.0F;
        CHECK(quad.corners[2].y == doctest::Approx(hanging));
        CHECK(quad.corners[3].y == doctest::Approx(hanging));
    }
    SUBCASE("south of the eye its south edge hangs") {
        const auto quad = quad_of(4);
        const float hanging = 1144.0F - 2190.0F / 3072.0F * 256.0F;
        CHECK(quad.corners[0].y == doctest::Approx(hanging));
        CHECK(quad.corners[1].y == doctest::Approx(hanging));
        CHECK(quad.corners[2].y == 1144.0F);
        CHECK(quad.corners[3].y == 1144.0F);
    }
    SUBCASE("a smaller picture hangs less") {
        const Clouds small(Random(12345), {{{512, 128}, {512, 128}}});
        for (const auto& quad : small.quads()) {
            if (quad.corners[0].z == 862.0F) {
                CHECK(quad.corners[2].y == doctest::Approx(1599.0F - 862.0F / 3072.0F * 64.0F));
            }
        }
    }
}

TEST_CASE("a cloud is drawn faintly, and fades out over the far half of the field") {
    const Clouds clouds(Random(12345), cloud_pictures);
    const auto all = clouds.all();
    const auto opacity_of = [&](std::size_t number) -> int {
        for (const auto& quad : clouds.quads()) {
            if (quad.corners[0].x == all[number].x && quad.corners[0].z == all[number].z) {
                return quad.opacity;
            }
        }
        return 0;
    };

    CHECK(Clouds::full_opacity == 48);
    SUBCASE("48 of 255 within 1,536 units north or south") {
        CHECK(opacity_of(1) == 48);  // 26 south
        CHECK(opacity_of(3) == 48);  // 862 north
        CHECK(opacity_of(9) == 48);  // 1,443 south
        CHECK(opacity_of(12) == 48); // 1,231 north
    }
    SUBCASE("one less for every 32 units beyond, cut to a whole number") {
        CHECK(opacity_of(6) == 45);  // 1,618 north: 82 beyond
        CHECK(opacity_of(0) == 32);  // 2,036 north: 500 beyond
        CHECK(opacity_of(4) == 27);  // 2,190 south: 654 beyond
        CHECK(opacity_of(14) == 10); // 2,749 north
        CHECK(opacity_of(2) == 7);   // 2,837 south
        CHECK(opacity_of(17) == 4);  // 2,916 north
    }
    SUBCASE("and not at all from where it would be 0") {
        Clouds drifting(Random(12345), cloud_pictures);
        // Cloud 17 comes to 3,040 units north, 1,504 beyond: 1 of 255. One unit on it is less.
        for (int unit = 0; unit < 124; ++unit) {
            drifting.advance(1.0F / 16.0F);
        }
        CHECK(drifting.all()[17].z == 3040.0F);
        CHECK(drifting.quads().size() == clouds.quads().size());
        drifting.advance(1.0F / 16.0F);
        CHECK(drifting.all()[17].z == 3041.0F);
        for (const auto& quad : drifting.quads()) {
            CHECK(quad.corners[0].z != 3041.0F);
            CHECK(quad.opacity > 0);
            CHECK(quad.opacity <= 48);
        }
        CHECK(drifting.quads().size() == clouds.quads().size() - 1);
    }
}
