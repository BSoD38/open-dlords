#include "engine/sky/sky_models.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <vector>

using namespace odl;
using sky::SkyModels;

namespace {

using Model = SkyModels::Model;

constexpr Model fair_day{sky::day_sky, sky::fair_weather};
constexpr Model fair_dusk{sky::dusk_sky, sky::fair_weather};
constexpr Model fair_night{sky::night_sky, sky::fair_weather};

// A quarter of the fade.
constexpr float quarter = SkyModels::fade_seconds / 4.0F;

void advance(SkyModels& models, float seconds, const Model& wanted) {
    models.advance(seconds, wanted.sky, wanted.weather);
}

// The fair day sky, with the dusk sky `quarters` quarters of the way through fading in over it.
SkyModels fading_to_dusk(int quarters) {
    SkyModels models;
    advance(models, 1.0F, fair_dusk);
    for (int i = 0; i < quarters; ++i) {
        advance(models, quarter, fair_dusk);
    }
    return models;
}

// A model of one bone at the identity, with a rigid mesh of each list of vertices bound to it.
model::Drawable shape_of(std::vector<std::vector<model::Vertex>> meshes) {
    model::Drawable drawable;
    drawable.models.push_back({"shape", {{"bone", std::nullopt, {}, model::identity}}});
    for (auto& vertices : meshes) {
        model::Mesh mesh;
        mesh.vertices = std::move(vertices);
        mesh.bones = {0};
        drawable.meshes.push_back(std::move(mesh));
    }
    return drawable;
}

constexpr data::LightFactors usual_factors{1.33F, 0.5F, 0.65F};

} // namespace

TEST_CASE("the sky is the night's before six and from eight in the evening, and the dusk's from six in the evening") {
    CHECK(sky::sky_at(0.0F, false) == sky::night_sky);
    CHECK(sky::sky_at(5.99F, false) == sky::night_sky);
    CHECK(sky::sky_at(6.0F, false) == sky::day_sky);
    CHECK(sky::sky_at(12.0F, false) == sky::day_sky);
    CHECK(sky::sky_at(17.99F, false) == sky::day_sky);
    CHECK(sky::sky_at(18.0F, false) == sky::dusk_sky);
    CHECK(sky::sky_at(19.99F, false) == sky::dusk_sky);
    CHECK(sky::sky_at(20.0F, false) == sky::night_sky);
    CHECK(sky::sky_at(24.0F, false) == sky::night_sky);

    SUBCASE("under the red sky it is the red one at every hour") {
        for (const float hour : {0.0F, 6.0F, 12.0F, 18.0F, 23.0F}) {
            CHECK(sky::sky_at(hour, true) == sky::red_sky);
        }
    }
}

TEST_CASE("one hour in twelve draws the weather anew, any of the four") {
    constexpr std::uint32_t seed = 4711;
    constexpr int hours = 6000;
    sky::Random random(seed);
    sky::Random same(seed);
    std::size_t weather = sky::fair_weather;
    int drawn = 0;
    std::set<std::size_t> seen;
    for (int hour = 0; hour < hours; ++hour) {
        const bool anew = same.below(12) == 0;
        const std::size_t expected = anew ? same.below(4) : weather;
        weather = sky::weather_after_an_hour(random, weather);
        REQUIRE(weather == expected);
        drawn += anew ? 1 : 0;
        seen.insert(weather);
    }
    CHECK(drawn > hours / 12 * 8 / 10);
    CHECK(drawn < hours / 12 * 12 / 10);
    CHECK(seen == std::set<std::size_t>{0, 1, 2, 3});
}

TEST_CASE("the fog takes the colour of its rule, and under an overcast sky a grey of the blue of a rule of the day") {
    const std::array<data::FogColour, 3> rules{{
        {{10, 20, 30}, {110, 120, 230}},
        {{0, 0, 100}, {0, 0, 255}},
        {{90, 20, 10}, {200, 40, 20}},
    }};

    SUBCASE("in every other weather it is the rule's colour at that much daylight") {
        for (const std::size_t weather : {std::size_t{0}, std::size_t{1}, std::size_t{2}}) {
            CHECK(sky::fog_colour(rules, 0, 0.5F, weather) == data::FogColour::Rgb{60, 70, 130});
            CHECK(sky::fog_colour(rules, 2, 1.0F, weather) == data::FogColour::Rgb{200, 40, 20});
        }
    }

    SUBCASE("under an overcast sky the first two rules give their blue times 0.384, 0.504 and 0.552") {
        // The blue is 130, 30 and 230.
        CHECK(sky::fog_colour(rules, 0, 0.5F, sky::overcast) == data::FogColour::Rgb{50, 66, 72});
        CHECK(sky::fog_colour(rules, 0, 0.0F, sky::overcast) == data::FogColour::Rgb{12, 15, 17});
        CHECK(sky::fog_colour(rules, 0, 1.0F, sky::overcast) == data::FogColour::Rgb{88, 116, 127});
        CHECK(sky::fog_colour(rules, 1, 1.0F, sky::overcast) == data::FogColour::Rgb{98, 129, 141});
    }

    SUBCASE("the daylight is kept between none and all of it") {
        CHECK(sky::fog_colour(rules, 0, -3.0F, sky::overcast) == sky::fog_colour(rules, 0, 0.0F, sky::overcast));
        CHECK(sky::fog_colour(rules, 0, 7.0F, sky::overcast) == sky::fog_colour(rules, 0, 1.0F, sky::overcast));
    }

    SUBCASE("the other rules keep their colour under an overcast sky") {
        CHECK(sky::fog_colour(rules, 2, 0.0F, sky::overcast) == data::FogColour::Rgb{90, 20, 10});
    }

    SUBCASE("a number without a rule gives black") {
        CHECK(sky::fog_colour(rules, 3, 1.0F, sky::fair_weather) == data::FogColour::Rgb{});
        CHECK(sky::fog_colour(rules, 3, 1.0F, sky::overcast) == data::FogColour::Rgb{});
        CHECK(sky::fog_colour({}, 0, 1.0F, sky::overcast) == data::FogColour::Rgb{});
    }
}

TEST_CASE("the sky starts as the fair one of the day and keeps a model while nothing else is wanted") {
    SkyModels models;
    CHECK(models.shown() == fair_day);
    CHECK_FALSE(models.incoming());
    CHECK(models.opacity() == 0.0F);

    advance(models, 100.0F, fair_day);
    CHECK(models.shown() == fair_day);
    CHECK_FALSE(models.incoming());

    SUBCASE("or as the model it is given") {
        const Model stormy_night{sky::night_sky, sky::overcast};
        SkyModels others(stormy_night);
        CHECK(others.shown() == stormy_night);
        CHECK_FALSE(others.incoming());
        advance(others, 1.0F, stormy_night);
        CHECK(others.shown() == stormy_night);
        CHECK_FALSE(others.incoming());
    }
}

TEST_CASE("another sky fades in over the one in place in five seconds and then takes its place") {
    SkyModels models;
    advance(models, 1.0F, fair_dusk);
    CHECK(models.shown() == fair_day);
    REQUIRE(models.incoming());
    CHECK(*models.incoming() == fair_dusk);
    // The frame that asks for it shows nothing of it yet.
    CHECK(models.opacity() == 0.0F);

    advance(models, quarter, fair_dusk);
    CHECK(models.opacity() == doctest::Approx(0.25F));
    advance(models, quarter, fair_dusk);
    advance(models, quarter, fair_dusk);
    CHECK(models.shown() == fair_day);
    CHECK(models.opacity() == doctest::Approx(0.75F));

    advance(models, quarter, fair_dusk);
    CHECK(models.shown() == fair_dusk);
    CHECK_FALSE(models.incoming());
    CHECK(models.opacity() == 0.0F);

    SUBCASE("a frame that goes backwards in time leaves the fade where it is") {
        auto fading = fading_to_dusk(1);
        advance(fading, -3.0F, fair_dusk);
        CHECK(fading.opacity() == doctest::Approx(0.25F));
    }

    SUBCASE("a frame longer than what is left of the fade ends it") {
        auto fading = fading_to_dusk(1);
        advance(fading, 60.0F, fair_dusk);
        CHECK(fading.shown() == fair_dusk);
        CHECK_FALSE(fading.incoming());
    }

    SUBCASE("the weather fades in as a sky does") {
        const Model cloudy_day{sky::day_sky, 2};
        SkyModels changing;
        advance(changing, 1.0F, cloudy_day);
        CHECK(changing.shown() == fair_day);
        REQUIRE(changing.incoming());
        CHECK(*changing.incoming() == cloudy_day);
        advance(changing, SkyModels::fade_seconds, cloudy_day);
        CHECK(changing.shown() == cloudy_day);
        CHECK_FALSE(changing.incoming());
    }
}

TEST_CASE("a sky that is wanted while another fades in starts its own fade from nothing") {
    SUBCASE("over the one in place while the other is not past half of its fade") {
        auto models = fading_to_dusk(2);
        REQUIRE(models.opacity() == doctest::Approx(0.5F));
        advance(models, 0.0F, fair_night);
        CHECK(models.shown() == fair_day);
        REQUIRE(models.incoming());
        CHECK(*models.incoming() == fair_night);
        CHECK(models.opacity() == 0.0F);
    }

    SUBCASE("over the other, which takes its place at once, when that one is past half of its fade") {
        auto models = fading_to_dusk(3);
        advance(models, 0.0F, fair_night);
        CHECK(models.shown() == fair_dusk);
        REQUIRE(models.incoming());
        CHECK(*models.incoming() == fair_night);
        CHECK(models.opacity() == 0.0F);
    }

    SUBCASE("a change of the weather drops the other however far it has faded in") {
        const Model overcast_dusk{sky::dusk_sky, sky::overcast};
        auto models = fading_to_dusk(3);
        advance(models, 0.0F, overcast_dusk);
        CHECK(models.shown() == fair_day);
        REQUIRE(models.incoming());
        CHECK(*models.incoming() == overcast_dusk);
        CHECK(models.opacity() == 0.0F);
    }

    SUBCASE("going back to the one in place ends the fade") {
        auto models = fading_to_dusk(2);
        advance(models, 0.0F, fair_day);
        CHECK(models.shown() == fair_day);
        CHECK_FALSE(models.incoming());
        CHECK(models.opacity() == 0.0F);
    }

    SUBCASE("going back past half of the fade fades the one that was in place over the other") {
        auto models = fading_to_dusk(3);
        advance(models, 0.0F, fair_day);
        CHECK(models.shown() == fair_dusk);
        REQUIRE(models.incoming());
        CHECK(*models.incoming() == fair_day);
    }

    SUBCASE("in the frame that ends a fade, the next one starts over the model that has just taken its place") {
        auto models = fading_to_dusk(3);
        advance(models, quarter, fair_night);
        CHECK(models.shown() == fair_dusk);
        REQUIRE(models.incoming());
        CHECK(*models.incoming() == fair_night);
        CHECK(models.opacity() == 0.0F);
    }
}

TEST_CASE("a model of the sky is set 1024 times as large around a point 32,768 units below the viewer") {
    // In Granny's axes, Z up.
    const auto drawable = shape_of({{
        {{0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 3.0F}, {0.25F, 0.5F}},
        {{1.0F, 2.0F, 3.0F}, {-2.0F, 0.0F, 0.0F}, {1.0F, 0.0F}},
        {{-4.0F, 0.0F, 40.0F}, {0.0F, 0.5F, 0.0F}, {0.0F, 1.0F}},
    }});
    const auto dome = sky::dome_of(drawable);

    REQUIRE(dome.vertices.size() == 3);
    // In the world's axes, Y up: Granny's Y points south.
    CHECK(dome.vertices[0].position == formats::Vec3{0.0F, -32768.0F, 0.0F});
    CHECK(dome.vertices[1].position == formats::Vec3{1024.0F, 3072.0F - 32768.0F, -2048.0F});
    CHECK(dome.vertices[2].position == formats::Vec3{-4096.0F, 40960.0F - 32768.0F, 0.0F});

    SUBCASE("its normals are turned with it and of unit length") {
        CHECK(dome.vertices[0].normal.x == doctest::Approx(0.0F));
        CHECK(dome.vertices[0].normal.y == doctest::Approx(1.0F));
        CHECK(dome.vertices[0].normal.z == doctest::Approx(0.0F));
        CHECK(dome.vertices[1].normal.x == doctest::Approx(-1.0F));
        CHECK(dome.vertices[1].normal.y == doctest::Approx(0.0F));
        CHECK(dome.vertices[2].normal.y == doctest::Approx(0.0F));
        CHECK(dome.vertices[2].normal.z == doctest::Approx(-1.0F));
    }

    SUBCASE("its texture coordinates are the file's") {
        CHECK(dome.vertices[0].texture_coordinates == std::array<float, 2>{0.25F, 0.5F});
        CHECK(dome.vertices[2].texture_coordinates == std::array<float, 2>{0.0F, 1.0F});
    }

    SUBCASE("its radius is that of the sphere around its bounding box") {
        // The box is 5,120 by 40,960 by 2,048 units.
        CHECK(dome.radius == doctest::Approx(20664.77F).epsilon(0.00001));
    }
}

TEST_CASE("the meshes of a model of the sky are drawn as one, each range of triangles with its texture") {
    auto drawable = shape_of({
        {{{0.0F, 0.0F, 1.0F}, {}, {}}, {{1.0F, 0.0F, 1.0F}, {}, {}}, {{0.0F, 1.0F, 1.0F}, {}, {}}, {{1.0F, 1.0F, 1.0F}, {}, {}}},
        {{{0.0F, 0.0F, 2.0F}, {}, {}}, {{1.0F, 0.0F, 2.0F}, {}, {}}, {{0.0F, 1.0F, 2.0F}, {}, {}}},
    });
    drawable.meshes[0].indices = {0, 1, 2, 2, 1, 3};
    drawable.meshes[0].batches = {{0, 3, 1}, {3, 3, std::nullopt}};
    drawable.meshes[1].indices = {2, 1, 0};
    drawable.meshes[1].batches = {{0, 3, 0}};
    const auto dome = sky::dome_of(drawable);

    CHECK(dome.vertices.size() == 7);
    CHECK(dome.indices == std::vector<std::uint32_t>{0, 1, 2, 2, 1, 3, 6, 5, 4});
    REQUIRE(dome.parts.size() == 3);
    CHECK(dome.parts[0] == sky::Dome::Part{0, 3, 1});
    CHECK(dome.parts[1] == sky::Dome::Part{3, 3, std::nullopt});
    CHECK(dome.parts[2] == sky::Dome::Part{6, 3, 0});

    SUBCASE("a model without a mesh gives nothing to draw") {
        const auto nothing = sky::dome_of(shape_of({}));
        CHECK(nothing.vertices.empty());
        CHECK(nothing.indices.empty());
        CHECK(nothing.parts.empty());
        CHECK(nothing.radius == 0.0F);
    }
}

TEST_CASE("a model of the sky is lit by one light at the viewer, of the square of the day's colour") {
    sky::Dome dome;
    dome.radius = 2000.0F;

    const auto noon = sky::dome_light(dome, {255.0F, 255.0F, 255.0F}, sky::fair_weather, usual_factors);
    CHECK(noon.position == formats::Vec3{});
    for (const float part : noon.colour) {
        CHECK(part == doctest::Approx(1.33F * 255.0F / 256.0F));
    }

    SUBCASE("each channel by its own square over 256") {
        const auto light = sky::dome_light(dome, {144.0F, 160.0F, 64.0F}, 1, usual_factors);
        CHECK(light.colour[0] == doctest::Approx(1.33F * 81.0F / 255.0F));
        CHECK(light.colour[1] == doctest::Approx(1.33F * 100.0F / 255.0F));
        CHECK(light.colour[2] == doctest::Approx(1.33F * 16.0F / 255.0F));
    }

    SUBCASE("it reaches 32 times as far as the model's radius") {
        CHECK(noon.range == doctest::Approx(64000.0F));
        CHECK(sky::dome_light(sky::Dome{}, {255.0F, 255.0F, 255.0F}, sky::fair_weather, usual_factors).range == 1.0F);
    }

    SUBCASE("it comes with no ambient light") {
        CHECK(noon.ambient == level::Colour{});
    }

    SUBCASE("under an overcast sky it is a grey of two fifths of the square of the day's blue") {
        const auto light = sky::dome_light(dome, {144.0F, 160.0F, 64.0F}, sky::overcast, usual_factors);
        for (const float part : light.colour) {
            CHECK(part == doctest::Approx(1.33F * 16.0F * 0.4F / 255.0F));
        }
    }

    SUBCASE("under water it is a dim green made of the fog's colour there") {
        const auto light = sky::dome_light_under_water(dome, {8, 24, 28}, usual_factors);
        CHECK(light.colour[0] == doctest::Approx(1.33F * 45.6F / 255.0F));
        CHECK(light.colour[1] == doctest::Approx(1.33F * 61.56F / 255.0F));
        CHECK(light.colour[2] == doctest::Approx(1.33F * 26.6F / 255.0F));
        CHECK(light.range == noon.range);
        CHECK(light.ambient == level::Colour{});
    }

    SUBCASE("by the factor of the diffuse light alone") {
        const auto dim = sky::dome_light(dome, {255.0F, 255.0F, 255.0F}, sky::fair_weather, {0.5F, 9.0F, 9.0F});
        CHECK(dim.colour[0] == doctest::Approx(0.5F * 255.0F / 256.0F));
    }
}
