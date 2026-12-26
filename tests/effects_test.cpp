#include "engine/effects/light.h"
#include "engine/effects/effect_lives.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <optional>
#include <random>
#include <vector>

using namespace odl;
using effects::EffectKind;
using effects::EffectLives;
using effects::Flicker;
using effects::Life;
using effects::LitKind;
using formats::Vec3;

namespace {

constexpr unsigned burst_frames = 10;
constexpr Flicker least{};
constexpr Flicker most{0.999F, 0.999F, 0.999F, 0.999F};

// Stops what flies past the plane where z is `at`.
effects::Obstacle wall_at(float at) {
    return [at](const Vec3& from, const Vec3& to) -> std::optional<Vec3> {
        if (from.z > at || to.z <= at) {
            return std::nullopt;
        }
        const float share = (at - from.z) / (to.z - from.z);
        return Vec3{from.x + (to.x - from.x) * share, from.y + (to.y - from.y) * share, at};
    };
}

void check_position(const Vec3& position, const Vec3& expected) {
    CHECK(position.x == doctest::Approx(expected.x).epsilon(0.0001));
    CHECK(position.y == doctest::Approx(expected.y).epsilon(0.0001));
    CHECK(position.z == doctest::Approx(expected.z).epsilon(0.0001));
}

} // namespace

TEST_CASE("eight kinds of effect are lit") {
    std::vector<unsigned> lit;
    for (unsigned number = 0; number < 256; ++number) {
        if (const auto kind = effects::lit_kind(number)) {
            CHECK(static_cast<unsigned>(*kind) == number);
            lit.push_back(number);
        }
    }
    CHECK(lit == std::vector<unsigned>{102, 111, 115, 116, 117, 121, 126, 127});
}

TEST_CASE("the light of an effect is warm, with a green, a blue, a radius and an extra drawn for the frame") {
    for (const auto kind :
         {LitKind::Burst, LitKind::FireMissile, LitKind::Bolt, LitKind::Flare, LitKind::Orb, LitKind::Swirl}) {
        CAPTURE(static_cast<unsigned>(kind));
        CHECK(effects::light_of(kind, 1.0F, least) == effects::Light{{255.0F, 180.0F, 0.0F}, 160.0F, 16.0F});
        CHECK(effects::light_of(kind, 1.0F, most) == effects::Light{{255.0F, 211.0F, 127.0F}, 191.0F, 31.0F});
    }
    CHECK(effects::light_of(LitKind::Bolt, 1.0F, {0.5F, 0.25F, 0.75F, 0.125F}) ==
          effects::Light{{255.0F, 196.0F, 32.0F}, 184.0F, 18.0F});

    SUBCASE("and violet for the two shadow kinds, with a red drawn") {
        for (const auto kind : {LitKind::ShadowMissile, LitKind::ShadowFlare}) {
            CHECK(effects::light_of(kind, 1.0F, least) == effects::Light{{128.0F, 0.0F, 255.0F}, 160.0F, 16.0F});
            CHECK(effects::light_of(kind, 1.0F, most) == effects::Light{{255.0F, 0.0F, 255.0F}, 191.0F, 31.0F});
        }
    }
    SUBCASE("a draw of one counts as the greatest") {
        CHECK(effects::light_of(LitKind::Flare, 1.0F, {1.0F, 1.0F, 1.0F, 1.0F}) ==
              effects::light_of(LitKind::Flare, 1.0F, most));
    }
    SUBCASE("its brightness scales the colour, the radius and the extra alike") {
        const auto half = effects::light_of(LitKind::Flare, 0.5F, least);
        REQUIRE(half);
        CHECK(*half == effects::Light{{127.5F, 90.0F, 0.0F}, 80.0F, 8.0F});
        CHECK(effects::light_of(LitKind::Flare, 2.0F, least) == effects::light_of(LitKind::Flare, 1.0F, least));
    }
    SUBCASE("and at no brightness there is no light") {
        CHECK_FALSE(effects::light_of(LitKind::Flare, 0.0F, least));
        CHECK_FALSE(effects::light_of(LitKind::Flare, -1.0F, least));
    }
}

TEST_CASE("the numbers drawn for the flicker of an effect's light stay below one") {
    std::minstd_rand random(7);
    std::array<bool, 32> radii{};
    for (int i = 0; i < 2000; ++i) {
        const auto flicker = Flicker::drawn(random);
        for (const float drawn : {flicker.tint, flicker.shade, flicker.radius, flicker.extra}) {
            CHECK(drawn >= 0.0F);
            CHECK(drawn <= 1.0F);
        }
        const auto light = effects::light_of(LitKind::Bolt, 1.0F, flicker);
        REQUIRE(light);
        CHECK(light->radius >= 160.0F);
        CHECK(light->radius <= 191.0F);
        radii[static_cast<std::size_t>(light->radius - 160.0F)] = true;
    }
    for (const bool seen : radii) {
        CHECK(seen);
    }
}

TEST_CASE("the light of an effect lights the walls and the objects of a level, in level units") {
    const effects::Light light{{127.5F, 90.9F, 51.0F}, 176.0F, 24.0F};
    const Vec3 position{1600.0F, -320.0F, 48.0F};

    const auto on_walls = light.on_walls(position);
    CHECK(on_walls.position == Vec3{100.0F, -20.0F, 3.0F});
    CHECK(on_walls.radius == 176.0F);
    CHECK(on_walls.extra == 24.0F);
    CHECK(on_walls.colour[0] == doctest::Approx(0.5F));
    CHECK(on_walls.colour[1] == doctest::Approx(90.9F / 255.0F));
    CHECK(on_walls.colour[2] == doctest::Approx(0.2F));

    SUBCASE("the objects by a special light that no wall occludes, of whole numbers out of 255") {
        const auto on_objects = light.on_level_objects(position);
        CHECK(on_objects.position == Vec3{100.0F, -20.0F, 3.0F});
        CHECK(on_objects.range == 176.0F);
        CHECK(on_objects.special);
        CHECK_FALSE(on_objects.occluded_by_walls);
        CHECK(on_objects.colour[0] == doctest::Approx(127.0F / 255.0F));
        CHECK(on_objects.colour[1] == doctest::Approx(90.0F / 255.0F));
        CHECK(on_objects.colour[2] == doctest::Approx(0.2F));
    }
    SUBCASE("and over the overworld the ground and the objects, in world units") {
        const auto on_ground = light.on_ground(position);
        CHECK(on_ground.position == position);
        CHECK(on_ground.radius == 2816.0F);
        CHECK(on_ground.colour == std::array<float, 3>{127.0F, 90.0F, 51.0F});

        const auto on_objects = light.on_overworld_objects(position);
        CHECK(on_objects.position == position);
        CHECK(on_objects.range == 2816.0F);
        CHECK(on_objects.special);
        CHECK(on_objects.colour[0] == doctest::Approx(127.0F / 255.0F));
    }
}

TEST_CASE("the lives of the lit kinds of effect") {
    CHECK(effects::life_of(LitKind::FireMissile, burst_frames) ==
          effects::Life{8192.0F, std::nullopt, 0.0F, LitKind::Burst});
    CHECK(effects::life_of(LitKind::Bolt, burst_frames) == effects::Life{10240.0F, std::nullopt, 0.0F, LitKind::Flare});
    CHECK(effects::life_of(LitKind::ShadowMissile, burst_frames) ==
          effects::Life{10240.0F, std::nullopt, 0.0F, LitKind::ShadowFlare});
    CHECK(effects::life_of(LitKind::Orb, burst_frames) == effects::Life{2536.0F, 5.0F, 0.0F, LitKind::Flare});
    CHECK(effects::life_of(LitKind::Swirl, burst_frames) == effects::Life{0.0F, 3.0F, 0.0F, LitKind::Flare});
    CHECK(effects::life_of(LitKind::Flare, burst_frames) == effects::Life{0.0F, 1.35F, 1.0F, std::nullopt});
    CHECK(effects::life_of(LitKind::ShadowFlare, burst_frames) == effects::Life{0.0F, 1.35F, 1.0F, std::nullopt});

    SUBCASE("a burst lasts as long as the frames of its texture, 62 ms each, and fades over the second half") {
        const auto life = effects::life_of(LitKind::Burst, burst_frames);
        REQUIRE(life);
        REQUIRE(life->seconds);
        CHECK(*life->seconds == doctest::Approx(0.62F));
        CHECK(life->fading_seconds == doctest::Approx(0.31F));
        CHECK(life->speed == 0.0F);
        CHECK_FALSE(life->then);
        CHECK(*effects::life_of(LitKind::Burst, 18)->seconds == doctest::Approx(1.116F));
    }
}

TEST_CASE("the lives of the kinds of effect that are not lit, by the game's numbers") {
    const auto life = [](int number) {
        return effects::life_of(EffectKind{static_cast<std::uint8_t>(number)}, burst_frames, 7);
    };
    CHECK(life(23) == Life{8192.0F, std::nullopt, 0.0F, std::nullopt});
    CHECK(life(36) == Life{6144.0F, std::nullopt, 0.0F, std::nullopt});
    for (const int number : {98, 99, 100}) {
        CHECK(life(number) == Life{8192.0F, std::nullopt, 0.0F, LitKind::Burst});
    }
    for (const int number : {128, 129, 130, 131}) {
        CHECK(life(number) == Life{4096.0F, std::nullopt, 0.0F, std::nullopt});
    }
    // What these leave is put where they stop.
    CHECK(life(97) == Life{16384.0F, std::nullopt, 0.0F, LitKind::Burst, true});
    CHECK(life(101) == life(97));
    CHECK(life(106) == Life{10000.0F, std::nullopt, 0.0F, LitKind::Burst, true});
    // The models of statuses: what the game ends with the status, and what fades out at once.
    for (const int number : {1, 6, 10, 12, 18, 44, 46, 49, 77}) {
        CHECK(life(number) == Life{});
    }
    for (const int number : {2, 5, 7, 9, 11, 45, 70, 76, 78}) {
        CHECK(life(number) == Life{0.0F, 2.0F, 2.0F, std::nullopt});
    }
    for (const int number : {60, 65}) {
        CHECK(life(number) == Life{0.0F, 2.0F, 0.5F, std::nullopt});
    }
    CHECK(life(120) == Life{0.0F, 32.0F, 2.0F, std::nullopt});
    CHECK(life(123) == Life{0.0F, 3.0F, 0.0F, std::nullopt});
    for (const int number : {21, 68, 95, 96, 109, 110, 113, 114, 118, 122, 125, 132}) {
        CHECK(life(number) == Life{0.0F, 0.0F, 0.0F, std::nullopt});
    }
    // The other burst lasts as long as its own texture has frames.
    REQUIRE(life(103));
    CHECK(*life(103)->seconds == doctest::Approx(7.0F * 0.062F));
    CHECK(life(103)->fading_seconds == 0.0F);

    SUBCASE("there is none for a kind that the code does not run, and such a kind is not launched") {
        for (const int number : {0, 30, 37, 40, 43, 50, 59, 66, 79, 133, 138, 200}) {
            CHECK_FALSE(life(number));
        }
        EffectLives effects(burst_frames);
        CHECK_FALSE(effects.launch(EffectKind{43}, {}, {0.0F, 0.0F, 1.0F}));
        CHECK(effects.alive().empty());
        CHECK(effects.launch(EffectKind{98}, {}, {0.0F, 0.0F, 1.0F}));
        CHECK(effects.alive().size() == 1);
    }
}

TEST_CASE("rings stay for 3.15 seconds, one kind at its target and three where they were launched from") {
    const auto life = [](int number) {
        return effects::life_of(EffectKind{static_cast<std::uint8_t>(number)}, burst_frames);
    };
    CHECK(life(26) == Life{.seconds = 3.15F});
    for (const int number : {27, 28, 29}) {
        CHECK(life(number) == Life{.seconds = 3.15F, .at_its_source = true});
    }
    const Vec3 from{100.0F, 200.0F, 300.0F};
    const Vec3 to{100.0F, 200.0F, 5000.0F};
    EffectLives effects(burst_frames);
    const auto at_the_target = effects.launch(EffectKind{26}, from, to);
    const auto at_the_source = effects.launch(EffectKind{28}, from, to);
    REQUIRE(at_the_target);
    REQUIRE(at_the_source);
    CHECK(*at_the_source == *at_the_target + 1);
    REQUIRE(effects.alive().size() == 2);
    CHECK(effects.alive()[0].position == to);
    CHECK(effects.alive()[1].position == from);
    effects.advance(3.1F, {}, {});
    CHECK(effects.alive().size() == 2);
    effects.advance(0.1F, {}, {});
    CHECK(effects.alive().empty());
    CHECK(effects.endings().size() == 2);
}

TEST_CASE("a beam runs from where it was launched to its target, or to where something stops it before") {
    const auto life = [](int number) {
        return effects::life_of(EffectKind{static_cast<std::uint8_t>(number)}, burst_frames);
    };
    for (const int number : {88, 89, 105, 92, 93, 137}) {
        CHECK(life(number) == Life{.seconds = 2.4F, .beam = true});
    }
    CHECK(life(104) == Life{.beam = true, .beam_reach = 49152.0F});

    const Vec3 from{0.0F, 100.0F, 1000.0F};
    const Vec3 to{0.0F, 100.0F, 9000.0F};
    EffectLives effects(burst_frames);
    CHECK_FALSE(effects.launch(EffectKind{88}, from, from));
    REQUIRE(effects.launch(EffectKind{88}, from, to));
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].position == from);
    CHECK(effects.alive()[0].direction == Vec3{0.0F, 0.0F, 1.0F});
    CHECK(effects.alive()[0].end == to);

    SUBCASE("it is cut where it is stopped and stays cut, for 2.4 seconds") {
        effects.advance(0.5F, wall_at(5000.0F), {});
        REQUIRE(effects.alive().size() == 1);
        check_position(effects.alive()[0].end, {0.0F, 100.0F, 5000.0F});
        CHECK(effects.alive()[0].position == from);
        effects.advance(1.8F, {}, {});
        REQUIRE(effects.alive().size() == 1);
        check_position(effects.alive()[0].end, {0.0F, 100.0F, 5000.0F});
        effects.advance(0.2F, {}, {});
        CHECK(effects.alive().empty());
        REQUIRE(effects.endings().size() == 1);
        CHECK(effects.endings()[0].at == from);
    }
    SUBCASE("one kind reaches 49,152 units the way it was aimed, anew every time, until it is ended") {
        const auto lasting = effects.launch(EffectKind{104}, from, {0.0F, 100.0F, 1001.0F});
        REQUIRE(lasting);
        REQUIRE(effects.alive().size() == 2);
        check_position(effects.alive()[1].end, {0.0F, 100.0F, 1000.0F + 49152.0F});
        effects.advance(1.0F, wall_at(5000.0F), {});
        check_position(effects.alive()[1].end, {0.0F, 100.0F, 5000.0F});
        effects.advance(100.0F, {}, {});
        REQUIRE(effects.alive().size() == 1);
        CHECK(effects.alive()[0].id == *lasting);
        check_position(effects.alive()[0].end, {0.0F, 100.0F, 1000.0F + 49152.0F});
        effects.end(*lasting);
        CHECK(effects.alive().empty());
    }
}

TEST_CASE("a stream stays where it was launched, aimed at its target, until it is ended") {
    for (const int number : {22, 24, 25, 31, 33, 35, 41, 67, 69, 90, 91, 94, 124, 134, 135, 136}) {
        CAPTURE(number);
        CHECK(effects::life_of(EffectKind{static_cast<std::uint8_t>(number)}, burst_frames) ==
              Life{.at_its_source = true, .stream = true});
    }
    const Vec3 from{0.0F, 100.0F, 1000.0F};
    const Vec3 to{0.0F, 100.0F, 9000.0F};
    EffectLives effects(burst_frames);
    const auto stream = effects.launch(EffectKind{24}, from, to);
    REQUIRE(stream);
    // A cloud may be made where it is aimed.
    REQUIRE(effects.launch(EffectKind{33}, to, to));
    effects.advance(100.0F, wall_at(5000.0F), {});
    REQUIRE(effects.alive().size() == 2);
    CHECK(effects.alive()[0].position == from);
    CHECK(effects.alive()[0].end == to);
    CHECK(effects.endings().empty());
    effects.end(*stream);
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind.number == 33);
}

TEST_CASE("a kind that is only its emitters is over with the first step, where it was put") {
    EffectLives effects(burst_frames);
    const Vec3 at{10.0F, 20.0F, 30.0F};
    REQUIRE(effects.launch(EffectKind{96}, {}, at));
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].position == at);
    effects.advance(0.01F, {}, {});
    CHECK(effects.alive().empty());
    REQUIRE(effects.endings().size() == 1);
    CHECK(effects.endings()[0] == effects::Ending{EffectKind{96}, 1, at});
}

TEST_CASE("only what a missile leaves is put nearer the camera, and not what a row of sprites leaves") {
    const Vec3 camera{0.0F, 0.0F, -1000.0F};
    const Vec3 hit{0.0F, 0.0F, 1024.0F};
    const auto ended = [&](std::uint8_t number) {
        EffectLives effects(burst_frames);
        REQUIRE(effects.launch(EffectKind{number}, {}, {0.0F, 0.0F, 1.0F}));
        effects.advance(0.5F, wall_at(hit.z), camera);
        REQUIRE(effects.endings().size() == 1);
        return std::pair(effects.endings()[0].at, effects.alive());
    };
    SUBCASE("a missile that leaves nothing ends where it is stopped") {
        const auto [at, alive] = ended(23);
        check_position(at, hit);
        CHECK(alive.empty());
    }
    SUBCASE("one that leaves a burst ends with it 256 units nearer the camera") {
        const auto [at, alive] = ended(99);
        check_position(at, {0.0F, 0.0F, hit.z - 256.0F});
        REQUIRE(alive.size() == 1);
        CHECK(alive[0].kind == LitKind::Burst);
        check_position(alive[0].position, at);
    }
    SUBCASE("a row of sprites leaves its burst where it is stopped") {
        const auto [at, alive] = ended(97);
        check_position(at, hit);
        REQUIRE(alive.size() == 1);
        CHECK(alive[0].kind == LitKind::Burst);
        check_position(alive[0].position, hit);
    }
}

TEST_CASE("a flare is at its brightest for 0.35 s and fades over the second after") {
    EffectLives effects(burst_frames);
    effects.launch(LitKind::Flare, {1.0F, 2.0F, 3.0F}, {10.0F, 20.0F, 30.0F});
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].position == Vec3{10.0F, 20.0F, 30.0F});
    CHECK(effects.alive()[0].brightness(burst_frames) == 1.0F);

    effects.advance(0.35F, {}, {});
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].brightness(burst_frames) == doctest::Approx(1.0F));
    CHECK(effects.alive()[0].position == Vec3{10.0F, 20.0F, 30.0F});

    effects.advance(0.75F, {}, {});
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].brightness(burst_frames) == doctest::Approx(0.25F));

    effects.advance(0.26F, {}, {});
    CHECK(effects.alive().empty());

    SUBCASE("a burst for the first half of its frames, and fades over the second") {
        effects.launch(LitKind::Burst, {}, {});
        effects.advance(0.31F, {}, {});
        REQUIRE(effects.alive().size() == 1);
        CHECK(effects.alive()[0].brightness(burst_frames) == doctest::Approx(1.0F));
        effects.advance(0.155F, {}, {});
        REQUIRE(effects.alive().size() == 1);
        CHECK(effects.alive()[0].brightness(burst_frames) == doctest::Approx(0.5F));
        effects.advance(0.16F, {}, {});
        CHECK(effects.alive().empty());
    }
}

TEST_CASE("a missile flies straight at its speed and leaves what it ends in where something stops it") {
    EffectLives effects(burst_frames);
    const Vec3 camera{0.0F, 0.0F, -1000.0F};
    effects.launch(LitKind::Bolt, {0.0F, 100.0F, 0.0F}, {0.0F, 100.0F, 5.0F});
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].position == Vec3{0.0F, 100.0F, 0.0F});
    CHECK(effects.alive()[0].direction == Vec3{0.0F, 0.0F, 1.0F});
    CHECK(effects.alive()[0].brightness(burst_frames) == 1.0F);

    effects.advance(0.25F, wall_at(5120.0F), camera);
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind == LitKind::Bolt);
    check_position(effects.alive()[0].position, {0.0F, 100.0F, 2560.0F});

    // The wall is reached after half a second; the flare has then lived for a tenth of one.
    effects.advance(0.35F, wall_at(5120.0F), camera);
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind == LitKind::Flare);
    CHECK(effects.alive()[0].seconds_left == doctest::Approx(1.25F));

    SUBCASE("256 units nearer the camera") {
        const Vec3 hit{0.0F, 100.0F, 5120.0F};
        const float from_camera = std::hypot(hit.x - camera.x, hit.y - camera.y, hit.z - camera.z);
        const float share = (from_camera - 256.0F) / from_camera;
        check_position(effects.alive()[0].position, {0.0F, 100.0F * share, camera.z + (hit.z - camera.z) * share});
    }
    SUBCASE("each kind of missile ends in its own") {
        EffectLives others(burst_frames);
        others.launch(LitKind::FireMissile, {}, {0.0F, 0.0F, 1.0F});
        others.launch(LitKind::ShadowMissile, {}, {0.0F, 0.0F, 1.0F});
        others.advance(0.135F, wall_at(1024.0F), camera);
        REQUIRE(others.alive().size() == 2);
        CHECK(others.alive()[0].kind == LitKind::Burst);
        CHECK(others.alive()[0].seconds_left == doctest::Approx(0.61F));
        // The faster missile was there a fortieth of a second earlier.
        CHECK(others.alive()[1].kind == LitKind::ShadowFlare);
        CHECK(others.alive()[1].seconds_left == doctest::Approx(1.315F));
    }
    SUBCASE("in one long step as in many short ones") {
        EffectLives at_once(burst_frames);
        EffectLives by_steps(burst_frames);
        for (auto* set : {&at_once, &by_steps}) {
            set->launch(LitKind::Bolt, {0.0F, 100.0F, 0.0F}, {0.0F, 100.0F, 5.0F});
        }
        at_once.advance(1.0F, wall_at(5120.0F), camera);
        for (int step = 0; step < 100; ++step) {
            by_steps.advance(0.01F, wall_at(5120.0F), camera);
        }
        REQUIRE(at_once.alive().size() == 1);
        REQUIRE(by_steps.alive().size() == 1);
        CHECK(at_once.alive()[0].kind == by_steps.alive()[0].kind);
        check_position(at_once.alive()[0].position, by_steps.alive()[0].position);
        CHECK(at_once.alive()[0].seconds_left == doctest::Approx(by_steps.alive()[0].seconds_left).epsilon(0.001));
    }
    SUBCASE("one that nothing stops is dropped in the end") {
        EffectLives lost(burst_frames);
        lost.launch(LitKind::Bolt, {}, {0.0F, 1.0F, 0.0F});
        lost.advance(EffectLives::max_seconds_flown * 0.5F, {}, camera);
        REQUIRE(lost.alive().size() == 1);
        lost.advance(EffectLives::max_seconds_flown * 0.5F, {}, camera);
        CHECK(lost.alive().empty());
    }
    SUBCASE("and one launched at no distance is not made") {
        EffectLives none(burst_frames);
        none.launch(LitKind::Bolt, {1.0F, 2.0F, 3.0F}, {1.0F, 2.0F, 3.0F});
        CHECK(none.alive().empty());
    }
}

TEST_CASE("an orb flies for five seconds and leaves a flare where it ends") {
    EffectLives effects(burst_frames);
    const Vec3 camera{0.0F, 0.0F, -100000.0F};
    effects.launch(LitKind::Orb, {}, {0.0F, 0.0F, 1.0F});
    effects.advance(4.0F, {}, camera);
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind == LitKind::Orb);
    check_position(effects.alive()[0].position, {0.0F, 0.0F, 10144.0F});

    effects.advance(1.5F, {}, camera);
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind == LitKind::Flare);
    CHECK(effects.alive()[0].seconds_left == doctest::Approx(0.85F));
    check_position(effects.alive()[0].position, {0.0F, 0.0F, 12680.0F - 256.0F});

    SUBCASE("one that something stops stays lit there for 0.4 s beside its flare") {
        EffectLives stopped(burst_frames);
        stopped.launch(LitKind::Orb, {}, {0.0F, 0.0F, 1.0F});
        stopped.advance(1.1F, wall_at(2536.0F), camera);
        REQUIRE(stopped.alive().size() == 2);
        CHECK(stopped.alive()[0].kind == LitKind::Flare);
        check_position(stopped.alive()[0].position, {0.0F, 0.0F, 2536.0F - 256.0F});
        CHECK(stopped.alive()[1].kind == LitKind::Orb);
        CHECK(stopped.alive()[1].stopped);
        check_position(stopped.alive()[1].position, {0.0F, 0.0F, 2536.0F});
        CHECK(stopped.alive()[1].seconds_left == doctest::Approx(0.3F));
        CHECK(stopped.alive()[1].brightness(burst_frames) == 1.0F);

        stopped.advance(0.35F, wall_at(2536.0F), camera);
        REQUIRE(stopped.alive().size() == 1);
        CHECK(stopped.alive()[0].kind == LitKind::Flare);
    }
    SUBCASE("or for what it had left to fly, where that is less") {
        EffectLives late(burst_frames);
        late.launch(LitKind::Orb, {}, {0.0F, 0.0F, 1.0F});
        late.advance(4.9F, wall_at(2536.0F * 4.8F), camera);
        REQUIRE(late.alive().size() == 2);
        CHECK(late.alive()[1].kind == LitKind::Orb);
        CHECK(late.alive()[1].seconds_left == doctest::Approx(0.1F).epsilon(0.01));
    }
}

TEST_CASE("a swirl stays where it is for three seconds and leaves a flare 2,048 units above") {
    EffectLives effects(burst_frames);
    effects.launch(LitKind::Swirl, {}, {100.0F, 200.0F, 300.0F});
    effects.advance(2.5F, wall_at(0.0F), {});
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind == LitKind::Swirl);
    CHECK(effects.alive()[0].position == Vec3{100.0F, 200.0F, 300.0F});
    CHECK(effects.alive()[0].brightness(burst_frames) == 1.0F);

    effects.advance(1.0F, wall_at(0.0F), {});
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind == LitKind::Flare);
    CHECK(effects.alive()[0].position == Vec3{100.0F, 2248.0F, 300.0F});
    CHECK(effects.alive()[0].seconds_left == doctest::Approx(0.85F));

    effects.clear();
    CHECK(effects.alive().empty());
}

TEST_CASE("every effect has a number of its own, and one that ends is recorded with where it ended") {
    const Vec3 camera{0.0F, 0.0F, 0.0F};
    EffectLives effects(burst_frames);
    effects.launch(LitKind::FireMissile, {0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 1.0F});
    effects.launch(LitKind::Swirl, {}, {500.0F, 0.0F, 0.0F});
    REQUIRE(effects.alive().size() == 2);
    const auto missile = effects.alive()[0].id;
    const auto swirl = effects.alive()[1].id;
    CHECK(missile != 0);
    CHECK(swirl != missile);
    CHECK(effects.endings().empty());

    effects.advance(0.5F, wall_at(2048.0F), camera);
    // The missile ends 256 units nearer to the camera than the wall, and the burst it leaves is new.
    REQUIRE(effects.endings().size() == 1);
    CHECK(effects.endings()[0].kind == LitKind::FireMissile);
    CHECK(effects.endings()[0].id == missile);
    check_position(effects.endings()[0].at, {0.0F, 0.0F, 1792.0F});
    REQUIRE(effects.alive().size() == 2);
    CHECK(effects.alive()[0].kind == LitKind::Burst);
    CHECK(effects.alive()[0].id != missile);
    CHECK(effects.alive()[0].id != swirl);
    CHECK(effects.alive()[1].id == swirl);

    effects.advance(0.1F, wall_at(2048.0F), camera);
    CHECK(effects.endings().empty());
    effects.advance(2.6F, wall_at(2048.0F), camera);
    // The burst's time has run out, and the swirl's: it ends where it stood, under the flare it leaves.
    REQUIRE(effects.endings().size() == 2);
    CHECK(effects.endings()[0].kind == LitKind::Burst);
    CHECK(effects.endings()[1] == effects::Ending{LitKind::Swirl, swirl, {500.0F, 0.0F, 0.0F}});
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind == LitKind::Flare);
    check_position(effects.alive()[0].position, {500.0F, 2048.0F, 0.0F});

    effects.clear();
    CHECK(effects.endings().empty());
    CHECK(effects.alive().empty());
}
