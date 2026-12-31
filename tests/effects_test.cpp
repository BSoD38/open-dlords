#include "engine/effects/light.h"
#include "engine/effects/active_effects.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <optional>
#include <random>
#include <vector>

using namespace odl;
using effects::ActiveEffects;
using effects::Body;
using effects::Bound;
using effects::EffectBehaviour;
using effects::EffectKind;
using effects::Flicker;
using effects::Follows;
using effects::LitKind;
using formats::Vec3;

namespace {

constexpr unsigned burst_frames = 10;
constexpr Flicker min_flicker{};
constexpr Flicker max_flicker{0.999F, 0.999F, 0.999F, 0.999F};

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
        CHECK(effects::light_of(kind, 1.0F, min_flicker) == effects::Light{{255.0F, 180.0F, 0.0F}, 160.0F, 16.0F});
        CHECK(effects::light_of(kind, 1.0F, max_flicker) == effects::Light{{255.0F, 211.0F, 127.0F}, 191.0F, 31.0F});
    }
    CHECK(effects::light_of(LitKind::Bolt, 1.0F, {0.5F, 0.25F, 0.75F, 0.125F}) ==
          effects::Light{{255.0F, 196.0F, 32.0F}, 184.0F, 18.0F});

    SUBCASE("and violet for the two shadow kinds, with a red drawn") {
        for (const auto kind : {LitKind::ShadowMissile, LitKind::ShadowFlare}) {
            CHECK(effects::light_of(kind, 1.0F, min_flicker) == effects::Light{{128.0F, 0.0F, 255.0F}, 160.0F, 16.0F});
            CHECK(effects::light_of(kind, 1.0F, max_flicker) == effects::Light{{255.0F, 0.0F, 255.0F}, 191.0F, 31.0F});
        }
    }
    SUBCASE("a draw of one counts as the greatest") {
        CHECK(effects::light_of(LitKind::Flare, 1.0F, {1.0F, 1.0F, 1.0F, 1.0F}) ==
              effects::light_of(LitKind::Flare, 1.0F, max_flicker));
    }
    SUBCASE("its brightness scales the colour, the radius and the extra alike") {
        const auto half = effects::light_of(LitKind::Flare, 0.5F, min_flicker);
        REQUIRE(half);
        CHECK(*half == effects::Light{{127.5F, 90.0F, 0.0F}, 80.0F, 8.0F});
        CHECK(effects::light_of(LitKind::Flare, 2.0F, min_flicker) ==
              effects::light_of(LitKind::Flare, 1.0F, min_flicker));
    }
    SUBCASE("and at no brightness there is no light") {
        CHECK_FALSE(effects::light_of(LitKind::Flare, 0.0F, min_flicker));
        CHECK_FALSE(effects::light_of(LitKind::Flare, -1.0F, min_flicker));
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

TEST_CASE("the behaviour of the lit kinds of effect") {
    CHECK(effects::behaviour_of(LitKind::FireMissile, burst_frames) ==
          effects::EffectBehaviour{8192.0F, std::nullopt, 0.0F, LitKind::Burst});
    CHECK(effects::behaviour_of(LitKind::Bolt, burst_frames) ==
          effects::EffectBehaviour{10240.0F, std::nullopt, 0.0F, LitKind::Flare});
    CHECK(effects::behaviour_of(LitKind::ShadowMissile, burst_frames) ==
          effects::EffectBehaviour{10240.0F, std::nullopt, 0.0F, LitKind::ShadowFlare});
    CHECK(effects::behaviour_of(LitKind::Orb, burst_frames) ==
          effects::EffectBehaviour{2536.0F, 5.0F, 0.0F, LitKind::Flare});
    CHECK(effects::behaviour_of(LitKind::Swirl, burst_frames) ==
          effects::EffectBehaviour{0.0F, 3.0F, 0.0F, LitKind::Flare});
    CHECK(effects::behaviour_of(LitKind::Flare, burst_frames) ==
          effects::EffectBehaviour{0.0F, 1.35F, 1.0F, std::nullopt});
    CHECK(effects::behaviour_of(LitKind::ShadowFlare, burst_frames) ==
          effects::EffectBehaviour{0.0F, 1.35F, 1.0F, std::nullopt});

    SUBCASE("a burst lasts as long as the frames of its texture, 62 ms each, and fades over the second half") {
        const auto behaviour = effects::behaviour_of(LitKind::Burst, burst_frames);
        REQUIRE(behaviour);
        REQUIRE(behaviour->seconds);
        CHECK(*behaviour->seconds == doctest::Approx(0.62F));
        CHECK(behaviour->fading_seconds == doctest::Approx(0.31F));
        CHECK(behaviour->speed == 0.0F);
        CHECK_FALSE(behaviour->then);
        CHECK(*effects::behaviour_of(LitKind::Burst, 18)->seconds == doctest::Approx(1.116F));
    }
}

TEST_CASE("the behaviour of the kinds of effect that are not lit, by the game's numbers") {
    const auto behaviour = [](int number) {
        return effects::behaviour_of(EffectKind{static_cast<std::uint8_t>(number)}, burst_frames, 7);
    };
    CHECK(behaviour(23) == EffectBehaviour{8192.0F, std::nullopt, 0.0F, std::nullopt});
    CHECK(behaviour(36) == EffectBehaviour{6144.0F, std::nullopt, 0.0F, std::nullopt});
    for (const int number : {98, 99, 100}) {
        CHECK(behaviour(number) == EffectBehaviour{8192.0F, std::nullopt, 0.0F, LitKind::Burst});
    }
    for (const int number : {128, 129, 130, 131}) {
        CHECK(behaviour(number) == EffectBehaviour{4096.0F, std::nullopt, 0.0F, std::nullopt});
    }
    // The effect that one of these leaves behind is placed where it stops.
    CHECK(behaviour(97) == EffectBehaviour{16384.0F, std::nullopt, 0.0F, LitKind::Burst, true});
    CHECK(behaviour(101) == behaviour(97));
    CHECK(behaviour(106) == EffectBehaviour{10000.0F, std::nullopt, 0.0F, LitKind::Burst, true});
    // Effects on a creature: those that the game ends with a status, at a socket or at foot height, and those that
    // fade out at once.
    for (const int number : {1, 6, 10, 12, 18, 37, 38, 40, 77}) {
        CHECK(behaviour(number) == EffectBehaviour{.fading_seconds = 2.0F, .follows = Follows::Socket, .held = true});
    }
    for (const int number : {30, 44, 46, 49, 50, 55}) {
        CHECK(behaviour(number) == EffectBehaviour{.fading_seconds = 2.0F, .follows = Follows::Feet, .held = true});
    }
    for (const int number : {2, 5, 7, 9, 11, 39, 45, 70, 76, 78}) {
        CHECK(behaviour(number) ==
              EffectBehaviour{.seconds = 2.0F, .fading_seconds = 2.0F, .follows = Follows::Socket});
    }
    for (const int number : {60, 65}) {
        CHECK(behaviour(number) ==
              EffectBehaviour{.seconds = 2.0F, .fading_seconds = 0.5F, .follows = Follows::Socket});
    }
    for (const int number : {32, 42}) {
        CHECK(behaviour(number) ==
              EffectBehaviour{.speed = 2048.0F, .seconds = 10.0F, .homing = true, .seconds_once_stopped = 2.0F});
    }
    CHECK(
        behaviour(34) ==
        EffectBehaviour{
            .speed = 1024.0F, .seconds = 30.0F, .homing = true, .seconds_once_stopped = 2.0F, .creeps_under = 128.0F});
    CHECK(behaviour(43) == EffectBehaviour{});
    for (const int number : {107, 108, 112}) {
        CHECK(behaviour(number) == EffectBehaviour{.follows = Follows::Apart});
    }
    CHECK(behaviour(133) == EffectBehaviour{.seconds = 3.5F, .at_its_source = true, .follows = Follows::Source});
    CHECK(behaviour(120) == EffectBehaviour{0.0F, 32.0F, 2.0F, std::nullopt});
    CHECK(behaviour(123) == EffectBehaviour{0.0F, 3.0F, 0.0F, std::nullopt});
    for (const int number : {21, 68, 95, 96, 109, 110, 113, 114, 118, 122, 125, 132}) {
        CHECK(behaviour(number) == EffectBehaviour{0.0F, 0.0F, 0.0F, std::nullopt});
    }
    // The other burst lasts as long as its own texture has frames.
    REQUIRE(behaviour(103));
    CHECK(*behaviour(103)->seconds == doctest::Approx(7.0F * 0.062F));
    CHECK(behaviour(103)->fading_seconds == 0.0F);

    SUBCASE("there is none for a kind that the code does not run, and such a kind is not launched") {
        for (const int number : {0, 19, 20, 56, 59, 66, 79, 87, 119, 138, 200}) {
            CHECK_FALSE(behaviour(number));
        }
        ActiveEffects effects(burst_frames);
        CHECK_FALSE(effects.launch(EffectKind{59}, {}, {0.0F, 0.0F, 1.0F}));
        CHECK(effects.alive().empty());
        CHECK(effects.launch(EffectKind{98}, {}, {0.0F, 0.0F, 1.0F}));
        CHECK(effects.alive().size() == 1);
    }
}

TEST_CASE("rings stay for 3.15 seconds, one kind at its target and three where they were launched from") {
    const auto behaviour = [](int number) {
        return effects::behaviour_of(EffectKind{static_cast<std::uint8_t>(number)}, burst_frames);
    };
    CHECK(behaviour(26) == EffectBehaviour{.seconds = 3.15F});
    for (const int number : {27, 28, 29}) {
        CHECK(behaviour(number) == EffectBehaviour{.seconds = 3.15F, .at_its_source = true});
    }
    const Vec3 from{100.0F, 200.0F, 300.0F};
    const Vec3 to{100.0F, 200.0F, 5000.0F};
    ActiveEffects effects(burst_frames);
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
    const auto behaviour = [](int number) {
        return effects::behaviour_of(EffectKind{static_cast<std::uint8_t>(number)}, burst_frames);
    };
    for (const int number : {88, 89, 105, 92, 93, 137}) {
        CHECK(behaviour(number) == EffectBehaviour{.seconds = 2.4F, .beam = true});
    }
    CHECK(behaviour(104) == EffectBehaviour{.beam = true, .beam_reach = 49152.0F});

    const Vec3 from{0.0F, 100.0F, 1000.0F};
    const Vec3 to{0.0F, 100.0F, 9000.0F};
    ActiveEffects effects(burst_frames);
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
    SUBCASE("one kind reaches 49,152 units in the direction it was aimed, anew every time, until it is ended") {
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
        CHECK(effects::behaviour_of(EffectKind{static_cast<std::uint8_t>(number)}, burst_frames) ==
              EffectBehaviour{.at_its_source = true, .stream = true});
    }
    const Vec3 from{0.0F, 100.0F, 1000.0F};
    const Vec3 to{0.0F, 100.0F, 9000.0F};
    ActiveEffects effects(burst_frames);
    const auto stream = effects.launch(EffectKind{24}, from, to);
    REQUIRE(stream);
    // A cloud may be launched with its target as its origin.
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
    ActiveEffects effects(burst_frames);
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
        ActiveEffects effects(burst_frames);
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
    ActiveEffects effects(burst_frames);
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
    ActiveEffects effects(burst_frames);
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
        ActiveEffects others(burst_frames);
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
        ActiveEffects at_once(burst_frames);
        ActiveEffects by_steps(burst_frames);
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
        ActiveEffects lost(burst_frames);
        lost.launch(LitKind::Bolt, {}, {0.0F, 1.0F, 0.0F});
        lost.advance(ActiveEffects::max_seconds_flown * 0.5F, {}, camera);
        REQUIRE(lost.alive().size() == 1);
        lost.advance(ActiveEffects::max_seconds_flown * 0.5F, {}, camera);
        CHECK(lost.alive().empty());
    }
    SUBCASE("and one launched at no distance is not made") {
        ActiveEffects none(burst_frames);
        none.launch(LitKind::Bolt, {1.0F, 2.0F, 3.0F}, {1.0F, 2.0F, 3.0F});
        CHECK(none.alive().empty());
    }
}

TEST_CASE("an orb flies for five seconds and leaves a flare where it ends") {
    ActiveEffects effects(burst_frames);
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
        ActiveEffects stopped(burst_frames);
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
        ActiveEffects late(burst_frames);
        late.launch(LitKind::Orb, {}, {0.0F, 0.0F, 1.0F});
        late.advance(4.9F, wall_at(2536.0F * 4.8F), camera);
        REQUIRE(late.alive().size() == 2);
        CHECK(late.alive()[1].kind == LitKind::Orb);
        CHECK(late.alive()[1].seconds_left == doctest::Approx(0.1F).epsilon(0.01));
    }
}

TEST_CASE("a swirl stays where it is for three seconds and leaves a flare 2,048 units above") {
    ActiveEffects effects(burst_frames);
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
    ActiveEffects effects(burst_frames);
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
    // The burst and the swirl have expired. The swirl ends where it stood, under the flare that it leaves.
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

namespace {

constexpr std::uint32_t creature = 9;
constexpr std::uint8_t shield_socket = 3;

// One creature, whose body has a bone for the socket of a shield alone: 300 units beside its feet
// and 900 over them.
struct OneCreature {
    Body body{{1000.0F, 50.0F, 2000.0F}, 256.0F, 1600.0F, 512.0F};
    bool there = true;

    effects::Surroundings around() const {
        effects::Surroundings around;
        around.body_of = [this](std::uint32_t number) {
            return there && number == creature ? std::optional(body) : std::nullopt;
        };
        // A line up from its feet.
        around.creature_on = [this](const Vec3&, const Vec3& to, float radius,
                                    std::optional<std::uint32_t>) -> std::optional<effects::Met> {
            const bool meets = there && std::hypot(to.x - body.position.x, to.z - body.position.z) <= radius;
            return meets ? std::optional(effects::Met{creature, to}) : std::nullopt;
        };
        around.socket_of = [this](std::uint32_t, std::uint8_t socket) -> std::optional<std::array<float, 16>> {
            if (socket != shield_socket) {
                return std::nullopt;
            }
            const Vec3 at = body.position + Vec3{300.0F, 900.0F, 0.0F};
            return std::array<float, 16>{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, at.x, -at.z, at.y, 1};
        };
        return around;
    }
};

} // namespace

TEST_CASE("an effect on a creature goes with the socket it is on, or with the creature's feet") {
    OneCreature one;
    ActiveEffects effects(burst_frames);
    const auto on = [&](int kind, std::optional<std::uint8_t> socket) {
        const auto id = effects.launch(EffectKind{static_cast<std::uint8_t>(kind)}, {}, {}, {{}, creature, socket});
        REQUIRE(id);
        return effects.alive().size() - 1;
    };
    const auto on_the_shield = on(37, shield_socket);
    const auto at_the_feet = on(1, std::nullopt);
    const auto on_a_bone_it_lacks = on(1, std::uint8_t{24});
    const auto over_a_helm_it_lacks = on(14, effects::helm_socket);
    const auto level_with_the_feet = on(50, shield_socket);
    const auto fading_at_once = on(2, shield_socket);
    for (int moves = 0; moves < 2; ++moves) {
        one.body.position.x += 700.0F;
        one.body.heading += 100.0F;
        effects.advance(0.1F, {}, {}, one.around());
        const auto& alive = effects.alive();
        REQUIRE(alive.size() == 6);
        const Vec3 feet = one.body.position;
        check_position(alive[on_the_shield].position, feet + Vec3{300.0F, 900.0F, 0.0F});
        check_position(alive[at_the_feet].position, feet);
        check_position(alive[on_a_bone_it_lacks].position, feet);
        // 256 units over the head of a body without the bone.
        check_position(alive[over_a_helm_it_lacks].position, feet + Vec3{0.0F, 1600.0F + 256.0F, 0.0F});
        check_position(alive[level_with_the_feet].position, feet + Vec3{300.0F, 0.0F, 0.0F});
        check_position(alive[fading_at_once].position, feet + Vec3{300.0F, 900.0F, 0.0F});
        CHECK(alive[on_the_shield].heading == one.body.heading);
    }
}

TEST_CASE("a kind that is held stays until it is ended or its creature is dead or gone, and fades for two seconds") {
    OneCreature one;
    ActiveEffects effects(burst_frames);
    const auto held = effects.launch(EffectKind{50}, {}, {}, {{}, creature});
    REQUIRE(held);
    effects.advance(100.0F, {}, {}, one.around());
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].brightness(burst_frames) == 1.0F);

    const auto fades_out = [&] {
        REQUIRE(effects.alive().size() == 1);
        CHECK(effects.alive()[0].ending);
        effects.advance(0.5F, {}, {}, one.around());
        REQUIRE(effects.alive().size() == 1);
        CHECK(effects.alive()[0].brightness(burst_frames) == doctest::Approx(0.75F).epsilon(0.01));
        effects.advance(1.4F, {}, {}, one.around());
        CHECK(effects.alive().size() == 1);
        effects.advance(0.2F, {}, {}, one.around());
        CHECK(effects.alive().empty());
        CHECK(effects.endings().empty());
    };
    SUBCASE("ended") {
        effects.end(*held);
        // Ending it again does not start the two seconds anew.
        effects.advance(0.0F, {}, {}, one.around());
        effects.end(*held);
        fades_out();
    }
    SUBCASE("its creature dies, and it stays on the body") {
        one.body.alive = false;
        one.body.position.z += 500.0F;
        effects.advance(0.001F, {}, {}, one.around());
        REQUIRE(effects.alive().size() == 1);
        check_position(effects.alive()[0].position, one.body.position);
        fades_out();
    }
    SUBCASE("its creature is gone, and it stays where it was") {
        one.there = false;
        effects.advance(0.001F, {}, {}, one.around());
        REQUIRE(effects.alive().size() == 1);
        check_position(effects.alive()[0].position, one.body.position);
        fades_out();
    }
    SUBCASE("one that is on no creature stays where it is put until it is ended") {
        ActiveEffects apart(burst_frames);
        const auto put = apart.launch(EffectKind{1}, {}, {5.0F, 6.0F, 7.0F});
        REQUIRE(put);
        apart.advance(100.0F, {}, {});
        REQUIRE(apart.alive().size() == 1);
        CHECK(apart.alive()[0].position == Vec3{5.0F, 6.0F, 7.0F});
        apart.end(*put);
        apart.advance(1.9F, {}, {});
        CHECK(apart.alive().size() == 1);
        apart.advance(0.2F, {}, {});
        CHECK(apart.alive().empty());
    }
}

TEST_CASE("a swarm turns to three quarters up its target as it flies, and stays where it is stopped") {
    OneCreature one;
    one.body.position = {0.0F, 0.0F, 8192.0F};
    ActiveEffects effects(burst_frames);
    const Vec3 from{0.0F, 1200.0F, 0.0F};
    REQUIRE(effects.launch(EffectKind{32}, from, {0.0F, 1200.0F, 1.0F}, {{}, creature}));
    const auto fly = [&](float seconds, const effects::Obstacle& obstacle = {}) {
        for (float flown = 0.0F; flown < seconds - 0.0001F; flown += 1.0F / 64.0F) {
            effects.advance(1.0F / 64.0F, obstacle, {}, one.around());
        }
    };
    fly(1.0F);
    REQUIRE(effects.alive().size() == 1);
    check_position(effects.alive()[0].position, {0.0F, 1200.0F, 2048.0F});

    SUBCASE("it follows a target that moves a little, at 2,048 units a second") {
        one.body.position.x = 1024.0F;
        fly(1.0F);
        const auto& swarm = effects.alive()[0];
        CHECK(swarm.position.x > 300.0F);
        CHECK(swarm.direction.x > 0.1F);
        CHECK_FALSE(swarm.astray);
        CHECK(std::hypot(swarm.position.x, swarm.position.z - 2048.0F) == doctest::Approx(2048.0F).epsilon(0.01));
    }
    SUBCASE("one that would turn by more than the angle whose cosine is 0.83 flies straight from then on") {
        one.body.position = {6144.0F, 0.0F, 2048.0F + 6144.0F};
        fly(1.0F / 64.0F);
        CHECK(effects.alive()[0].astray);
        one.body.position = {0.0F, 0.0F, 8192.0F};
        fly(0.5F);
        const auto& swarm = effects.alive()[0];
        CHECK(swarm.direction == Vec3{0.0F, 0.0F, 1.0F});
        CHECK(swarm.position.x == 0.0F);
    }
    SUBCASE("it stops within 256 units of its target, and stays for what is left of its ten seconds") {
        fly(3.0F);
        const auto& swarm = effects.alive()[0];
        CHECK(swarm.stopped);
        CHECK(swarm.position.z == doctest::Approx(8192.0F - 256.0F).epsilon(0.01));
        CHECK(swarm.seconds_left == doctest::Approx(10.0F - 4.0F).epsilon(0.05));
        const Vec3 stopped_at = swarm.position;
        one.body.position.x = 4096.0F;
        fly(5.5F);
        REQUIRE(effects.alive().size() == 1);
        CHECK(effects.alive()[0].position == stopped_at);
        fly(1.0F);
        CHECK(effects.alive().empty());
    }
    SUBCASE("a wall stops it as well, and what stops it late keeps it for two seconds") {
        one.there = false;
        fly(7.5F);
        fly(0.5F + 1.0F / 64.0F, wall_at(2048.0F * 9.0F));
        REQUIRE(effects.alive().size() == 1);
        CHECK(effects.alive()[0].stopped);
        CHECK(effects.alive()[0].seconds_left == doctest::Approx(2.0F).epsilon(0.05));
    }
    SUBCASE("one that nothing stops stays for two seconds where its ten seconds run out") {
        one.there = false;
        fly(9.5F);
        REQUIRE(effects.alive().size() == 1);
        CHECK(effects.alive()[0].stopped);
        check_position(effects.alive()[0].position, {0.0F, 1200.0F, 2048.0F * 10.0F});
        fly(1.0F);
        CHECK(effects.alive().size() == 1);
        fly(1.0F);
        CHECK(effects.alive().empty());
    }
}

TEST_CASE("one kind creeps on at half the speed for thirty seconds, 128 units under where the ground holds things") {
    OneCreature one;
    one.there = false;
    auto around = one.around();
    around.ground_at = [](const Vec3&) { return std::optional(500.0F); };
    ActiveEffects effects(burst_frames);
    REQUIRE(effects.launch(EffectKind{34}, {0.0F, 2000.0F, 0.0F}, {0.0F, 2000.0F, 1.0F}));
    const auto fly = [&](float seconds, const effects::Obstacle& obstacle = {}) {
        for (float flown = 0.0F; flown < seconds - 0.0001F; flown += 1.0F / 64.0F) {
            effects.advance(1.0F / 64.0F, obstacle, {}, around);
        }
    };
    fly(1.0F);
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].position.z == doctest::Approx(1024.0F));
    // The remaining distance shrinks by a factor of e every second.
    CHECK(effects.alive()[0].position.y == doctest::Approx(372.0F + 1628.0F * std::exp(-1.0F)).epsilon(0.02));
    fly(9.0F);
    CHECK(effects.alive()[0].position.y == doctest::Approx(372.0F).epsilon(0.01));
    // A wall holds it back without ending its flight, and it stops homing from then on.
    CHECK_FALSE(effects.alive()[0].astray);
    fly(10.0F, wall_at(12000.0F));
    CHECK(effects.alive()[0].position.z == doctest::Approx(12000.0F));
    CHECK_FALSE(effects.alive()[0].stopped);
    CHECK(effects.alive()[0].astray);
    fly(10.5F, wall_at(12000.0F));
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].stopped);
    fly(2.0F);
    CHECK(effects.alive().empty());
}

TEST_CASE("blood stays as far from the creature as it was launched, and one kind high up the creature it is from") {
    OneCreature one;
    ActiveEffects effects(burst_frames);
    const Vec3 before_it = one.body.position + Vec3{0.0F, 800.0F, -212.0F};
    REQUIRE(effects.launch(EffectKind{107}, before_it + Vec3{0.0F, 0.0F, -1000.0F}, before_it, {{}, creature}));
    REQUIRE(effects.launch(EffectKind{133}, {}, {}, {creature, {}}));
    CHECK(effects.alive()[0].direction == Vec3{0.0F, 0.0F, 1.0F});
    effects.advance(0.1F, {}, {}, one.around());
    one.body.position.x += 3000.0F;
    effects.advance(0.1F, {}, {}, one.around());
    REQUIRE(effects.alive().size() == 2);
    check_position(effects.alive()[0].position, one.body.position + Vec3{0.0F, 800.0F, -212.0F});
    check_position(effects.alive()[1].position, one.body.position + Vec3{0.0F, 1440.0F, 0.0F});
    // The blood stays where its creature died.
    const Vec3 where_it_died = effects.alive()[0].position;
    one.body.alive = false;
    one.body.position.x += 3000.0F;
    effects.advance(0.1F, {}, {}, one.around());
    CHECK(effects.alive()[0].position == where_it_died);
    effects.advance(3.3F, {}, {}, one.around());
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind.number == 107);
}

TEST_CASE("the surface over a place under water is found within a unit, and no higher than 16,384 units") {
    const auto under = [](float surface) {
        return [surface](const Vec3& place) { return place.y < surface; };
    };
    CHECK_FALSE(effects::surface_over({0.0F, 10.0F, 0.0F}, under(10.0F)));
    const auto near = effects::surface_over({0.0F, 10.0F, 0.0F}, under(10.5F));
    REQUIRE(near);
    CHECK(*near == doctest::Approx(10.5F).epsilon(0.1));
    const auto far = effects::surface_over({0.0F, -3000.0F, 0.0F}, under(1234.0F));
    REQUIRE(far);
    CHECK(std::abs(*far - 1234.0F) <= 1.0F);
    const auto deep = effects::surface_over({0.0F, 0.0F, 0.0F}, under(1.0e6F));
    REQUIRE(deep);
    CHECK(*deep == doctest::Approx(16384.0F).epsilon(0.01));
}
