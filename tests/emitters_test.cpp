#include "engine/effects/emitters.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

using namespace odl;
using data::EmitterKind;
using effects::Billboard;
using effects::Blend;
using effects::Emitters;
using formats::Vec3;

namespace {

constexpr float step = Emitters::step_seconds;

// One particle at once, straight up at 600 units a second: in for a tenth of a second, there for
// two and out for three. So short an interval that the emitter's first particle is not put off.
EmitterKind jet() {
    EmitterKind kind;
    kind.flags = effects::emitter_flag::cone;
    kind.max_particles = 1;
    kind.direction = {0.0F, 1.0F, 0.0F};
    kind.seconds = 0.01F;
    kind.interval = 0.0005F;
    kind.phase_seconds = {0.1F, 0.2F, 0.3F};
    kind.speed = 600;
    kind.size = 40;
    kind.textures = {1};
    return kind;
}

// The number of frames of the textures 0 to 3.
const std::vector<std::uint16_t> frames{0, 5, 1, 1};

Emitters emitters_of(std::vector<EmitterKind> kinds, std::uint32_t seed = 1) {
    return Emitters(std::move(kinds), frames, seed);
}

void take_steps(Emitters& emitters, int count, const effects::Obstacle& obstacle = {}) {
    for (int i = 0; i < count; ++i) {
        emitters.step(obstacle);
    }
}

const effects::Particle& only_particle(const Emitters& emitters) {
    REQUIRE(emitters.alive().size() == 1);
    REQUIRE(emitters.alive()[0].particles.size() == 1);
    return emitters.alive()[0].particles[0];
}

// Everything at or above a height stops what comes from below.
effects::Obstacle ceiling_at(float height) {
    return [height](const Vec3& from, const Vec3& to) -> std::optional<Vec3> {
        if (from.y >= height || to.y < height) {
            return std::nullopt;
        }
        const float share = (height - from.y) / (to.y - from.y);
        return Vec3{std::lerp(from.x, to.x, share), height, std::lerp(from.z, to.z, share)};
    };
}

} // namespace

TEST_CASE("a particle fades in, stays and fades out over the phases of its kind, and its emitter ends with it") {
    auto emitters = emitters_of({jet()});
    REQUIRE(emitters.make(0, {100.0F, 200.0F, 300.0F}));
    take_steps(emitters, 1);
    CHECK(only_particle(emitters).phase == 0);
    CHECK(only_particle(emitters).alpha == 0);
    take_steps(emitters, 3);
    CHECK(only_particle(emitters).phase == 0);
    CHECK(only_particle(emitters).alpha == doctest::Approx(127).epsilon(0.02));
    take_steps(emitters, 6);
    CHECK(only_particle(emitters).phase == 1);
    CHECK(only_particle(emitters).alpha == 255);
    take_steps(emitters, 18);
    CHECK(only_particle(emitters).phase == 2);
    CHECK(only_particle(emitters).alpha == doctest::Approx(127).epsilon(0.03));
    take_steps(emitters, 12);
    CHECK(emitters.alive().empty());
    CHECK(emitters.particle_count() == 0);
}

TEST_CASE("a particle flies along its direction at its speed, and its kind's gravity bends its path the longer it "
          "flies") {
    auto emitters = emitters_of({jet()});
    REQUIRE(emitters.make(0, {100.0F, 200.0F, 300.0F}));
    take_steps(emitters, 4);
    CHECK(only_particle(emitters).position.x == 100.0F);
    CHECK(only_particle(emitters).position.y == doctest::Approx(200.0F + 600.0F * 3.0F * step));
    CHECK(only_particle(emitters).position.z == 300.0F);

    auto heavy = jet();
    heavy.gravity = 32.0F;
    auto falling = emitters_of({heavy});
    REQUIRE(falling.make(0, {}));
    take_steps(falling, 4);
    // After each step it is lower by the square of its age times the gravity, the step and 100.
    const float fallen = (1.0F + 4.0F + 9.0F) * step * step * 32.0F * step * 100.0F;
    CHECK(only_particle(falling).position.y == doctest::Approx(600.0F * 3.0F * step - fallen));
}

TEST_CASE("an emitter emits a particle for each interval gone by while it lasts, and no more than its kind allows") {
    auto steady = jet();
    steady.max_particles = 100;
    steady.interval = 0.25F;
    steady.seconds = 2.0F;
    steady.phase_seconds = {0.5F, 0.5F, 0.5F};
    auto emitters = emitters_of({steady});
    REQUIRE(emitters.make(0, {}));
    take_steps(emitters, 60);
    const auto count_after_second = emitters.particle_count();
    CHECK(count_after_second >= 4);
    CHECK(count_after_second <= 5);
    take_steps(emitters, 60);
    // A particle lasts a second and a half: six intervals.
    CHECK(emitters.particle_count() >= 6);
    CHECK(emitters.particle_count() <= 7);
    take_steps(emitters, 45);
    REQUIRE(emitters.alive().size() == 1);
    CHECK(!(emitters.alive()[0].seconds_left > 0.0F));
    CHECK(emitters.particle_count() < 6);
    take_steps(emitters, 60);
    CHECK(emitters.alive().empty());

    auto crowded = jet();
    crowded.max_particles = 5;
    crowded.seconds = 1.0F;
    auto full = emitters_of({crowded});
    REQUIRE(full.make(0, {}));
    take_steps(full, 1);
    CHECK(full.particle_count() == 5);
    // Each particle starts advanced along its path by the time between its due time and the end of the step.
    const auto& particles = full.alive()[0].particles;
    CHECK(particles[0].position.y == 0.0F);
    CHECK(particles[4].position.y == doctest::Approx(600.0F * 4.0F * 0.0005F));
    take_steps(full, 5);
    CHECK(full.particle_count() == 5);
}

TEST_CASE("the particles of a cone leave within the spread of their kind, the others in any direction") {
    auto cone = jet();
    cone.max_particles = 200;
    cone.spread = 50;
    auto emitters = emitters_of({cone});
    REQUIRE(emitters.make(0, {}));
    take_steps(emitters, 1);
    REQUIRE(emitters.particle_count() > 20);
    float widest = 1.0F;
    for (const auto& particle : emitters.alive()[0].particles) {
        CHECK(length(particle.direction) == doctest::Approx(1.0F));
        widest = std::min(widest, particle.direction.y);
    }
    // No more than half a unit aside for each unit along.
    const float edge = 1.0F / std::sqrt(1.25F);
    CHECK(widest >= edge - 0.001F);
    CHECK(widest < 0.99F);

    auto all_round = cone;
    all_round.flags = 0;
    auto around = emitters_of({all_round});
    REQUIRE(around.make(0, {}));
    take_steps(around, 1);
    int downwards = 0;
    for (const auto& particle : around.alive()[0].particles) {
        CHECK(length(particle.direction) == doctest::Approx(1.0F));
        downwards += particle.direction.y < 0.0F ? 1 : 0;
    }
    CHECK(downwards > 5);
}

TEST_CASE("an emitter is its kind at a scale, with the textures it is given in place of its kind's") {
    auto kind = jet();
    kind.gravity = 8.0F;
    kind.jitter = 10;
    kind.speed_range = 20;
    kind.size_range = 6;
    kind.textures = {1, 2, 3};
    auto emitters = emitters_of({kind});
    effects::EmitterSetup setup;
    setup.scale = 2.5F;
    setup.direction = Vec3{0.0F, 0.0F, -3.0F};
    setup.textures = {std::nullopt, std::uint16_t{3}, std::nullopt};
    const auto id = emitters.make(0, {1.0F, 2.0F, 3.0F}, setup);
    REQUIRE(id);
    const auto& emitter = emitters.alive()[0];
    CHECK(emitter.id == *id);
    CHECK(emitter.position == Vec3{1.0F, 2.0F, 3.0F});
    CHECK(emitter.direction == Vec3{0.0F, 1.0F, 0.0F});
    CHECK(emitter.gravity == 20.0F);
    CHECK(emitter.jitter == 25);
    CHECK(emitter.speed == 1500);
    CHECK(emitter.speed_range == 50);
    CHECK(emitter.size == 100);
    CHECK(emitter.size_range == 15);
    CHECK(emitter.textures == std::vector<std::uint16_t>{1, 3, 3});

    SUBCASE("a kind drawn as rings takes the direction it is given in place of its kind's") {
        kind.flags |= effects::emitter_flag::rings;
        auto other = emitters_of({kind});
        REQUIRE(other.make(0, {}, setup));
        CHECK(other.alive()[0].direction == Vec3{0.0F, 0.0F, -1.0F});
    }
    SUBCASE("a texture given past those of the kind is one more, and the list ends at the first place without one") {
        auto bare = jet();
        bare.textures = {};
        auto other = emitters_of({bare});
        REQUIRE(other.make(0, {}, {std::nullopt, {std::uint16_t{2}, std::nullopt, std::uint16_t{3}}, 1.0F}));
        CHECK(other.alive()[0].textures == std::vector<std::uint16_t>{2});
    }
    SUBCASE("its speed and its size are drawn within the range around its own") {
        take_steps(emitters, 1);
        const auto& particle = only_particle(emitters);
        CHECK(particle.speed >= 1450.0F);
        CHECK(particle.speed <= 1550.0F);
        CHECK(particle.size >= 85.0F);
        CHECK(particle.size <= 115.0F);
        // No farther from the emitter than its jitter.
        CHECK(odl::formats::length({particle.position.x - 1.0F, particle.position.y - 2.0F, particle.position.z - 3.0F}) <= 25.0F);
    }
}

TEST_CASE("an emitter can be moved, aimed and stopped, and one that is gone is left alone") {
    auto lasting = jet();
    lasting.seconds = 10.0F;
    auto emitters = emitters_of({lasting});
    const auto id = emitters.make(0, {});
    REQUIRE(id);
    emitters.move(*id, {0.0F, 0.0F, 500.0F});
    emitters.aim(*id, {4.0F, 0.0F, 0.0F});
    take_steps(emitters, 2);
    CHECK(only_particle(emitters).position.z == 500.0F);
    CHECK(only_particle(emitters).position.x == doctest::Approx(600.0F * step));
    CHECK(only_particle(emitters).direction == Vec3{1.0F, 0.0F, 0.0F});
    emitters.stop(*id);
    take_steps(emitters, 40);
    CHECK(emitters.alive().empty());
    emitters.move(*id, {});
    emitters.aim(*id, {0.0F, 1.0F, 0.0F});
    emitters.stop(*id);
    CHECK(emitters.alive().empty());
}

TEST_CASE("there is no emitter of a kind that the table lacks") {
    auto emitters = emitters_of({jet()});
    CHECK(!emitters.make(1, {}));
    CHECK(emitters.alive().empty());
}

namespace {

// Up to four particles at once, which circle 100 to 140 units out and stay for a second.
EmitterKind circling(std::uint32_t flags) {
    auto kind = jet();
    kind.flags = flags;
    kind.max_particles = 4;
    kind.direction = {7.0F, 0.0F, 0.0F};
    kind.spread = 20;
    kind.seconds = 1.0F;
    kind.interval = 0.25F;
    kind.phase_seconds = {0.1F, 1.0F, 0.1F};
    kind.speed = 512;
    return kind;
}

float level_distance(const Vec3& a, const Vec3& b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

} // namespace

TEST_CASE("a particle of a ring circles its emitter at its distance and its height, half a turn a second") {
    auto emitters = emitters_of({circling(effects::emitter_flag::ring)});
    const Vec3 centre{100.0F, 50.0F, -30.0F};
    REQUIRE(emitters.make(0, centre));
    take_steps(emitters, 45);
    REQUIRE(emitters.alive()[0].particles.size() >= 2);
    for (const auto& particle : emitters.alive()[0].particles) {
        // At most the spread of the kind plus one: the first component of its direction, a unit vector, is added.
        CHECK(particle.radius >= 1.0F);
        CHECK(particle.radius <= 21.0F);
        CHECK(std::abs(particle.height) <= 21.0F);
        CHECK(level_distance(particle.position, centre) == doctest::Approx(particle.radius).epsilon(0.001));
        CHECK(particle.position.y == doctest::Approx(centre.y + particle.height));
    }
    const auto before = emitters.alive()[0].particles[0];
    take_steps(emitters, 1);
    const auto& after = emitters.alive()[0].particles[0];
    CHECK(after.angle == doctest::Approx(std::fmod(before.angle + 512.0F * step, 1024.0F)));
    CHECK(after.radius == before.radius);
    CHECK(after.height == before.height);
    // The game's pi is 3.14.
    const float turned = after.angle * 6.28F / 1024.0F;
    CHECK(after.position.x == doctest::Approx(centre.x + std::sin(turned) * after.radius));
    CHECK(after.position.z == doctest::Approx(centre.z + std::cos(turned) * after.radius));

    SUBCASE("and is drawn where it circles to in the time ahead") {
        std::vector<Billboard> now;
        std::vector<Billboard> ahead;
        emitters.billboards(now, {});
        emitters.billboards(ahead, {}, 0.01F);
        REQUIRE(now.size() == ahead.size());
        REQUIRE(!now.empty());
        CHECK(now[0].centre != ahead[0].centre);
        CHECK(level_distance(ahead[0].centre, centre) == doctest::Approx(level_distance(now[0].centre, centre)));
    }
}

TEST_CASE("the gravity of a kind whose particles circle takes them farther out, the more the longer they do") {
    auto kind = circling(effects::emitter_flag::ring);
    kind.gravity = 3.0F;
    auto emitters = emitters_of({kind});
    REQUIRE(emitters.make(0, {}));
    take_steps(emitters, 30);
    const auto before = emitters.alive()[0].particles[0];
    take_steps(emitters, 1);
    const auto& after = emitters.alive()[0].particles[0];
    CHECK(after.radius == doctest::Approx(before.radius + after.age * after.age * 3.0F * step * 100.0F));
}

TEST_CASE("a particle of a sphere circles its emitter at its distance, a little above or below") {
    auto emitters = emitters_of({circling(effects::emitter_flag::sphere)});
    const Vec3 centre{100.0F, 50.0F, -30.0F};
    REQUIRE(emitters.make(0, centre));
    take_steps(emitters, 45);
    int above = 0;
    int below = 0;
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        auto others = emitters_of({circling(effects::emitter_flag::sphere)}, seed);
        REQUIRE(others.make(0, centre));
        take_steps(others, 45);
        for (const auto& particle : others.alive()[0].particles) {
            CHECK(std::abs(particle.height) < 1.0F);
            CHECK(formats::length(particle.position - centre) == doctest::Approx(std::abs(particle.radius)));
            // A quarter of the sine of its share of a quarter turn, before the length is put right.
            const float up = std::sin(std::abs(particle.height) * 1.57F) * 0.25F;
            const float expected = (particle.height < 0.0F ? -up : up) / std::sqrt(1.0F + up * up) * particle.radius;
            CHECK(particle.position.y - centre.y == doctest::Approx(expected).epsilon(0.001));
            above += particle.height > 0.0F ? 1 : 0;
            below += particle.height < 0.0F ? 1 : 0;
        }
    }
    CHECK(above > 5);
    CHECK(below > 5);

    SUBCASE("in a funnel that widens as it rises") {
        auto funnel = emitters_of({circling(effects::emitter_flag::sphere | effects::emitter_flag::funnel)});
        REQUIRE(funnel.make(0, centre));
        take_steps(funnel, 45);
        for (const auto& particle : funnel.alive()[0].particles) {
            CHECK(particle.height >= 0.0F);
            const float up = std::sin(particle.height * 1.57F) * 0.25F;
            const float reach = particle.radius + particle.height * 1024.0F;
            CHECK(level_distance(particle.position, centre) ==
                  doctest::Approx(std::abs(reach) / std::sqrt(1.0F + up * up)).epsilon(0.001));
            CHECK(particle.position.y - centre.y ==
                  doctest::Approx((up / std::sqrt(1.0F + up * up) + particle.height * 4.0F) * reach).epsilon(0.001));
        }
    }
}

TEST_CASE(
    "a particle of a kind drawn as rings is a ring of sprites around its direction of flight, which widens and turns") {
    auto kind = jet();
    kind.flags = effects::emitter_flag::cone | effects::emitter_flag::rings;
    kind.max_particles = 2;
    // `spread` is also the number of sprites in a ring. 4 gives next to no cone.
    kind.spread = 4;
    // How fast a ring widens.
    kind.jitter = 100;
    kind.speed_range = 3;
    kind.seconds = 1.0F;
    kind.interval = 0.1F;
    kind.phase_seconds = {0.0F, 1.0F, 0.1F};
    kind.textures = {1, 2};
    auto emitters = emitters_of({kind});
    effects::EmitterSetup setup;
    setup.direction = Vec3{1.0F, 0.0F, 0.0F};
    REQUIRE(emitters.make(0, {}, setup));
    take_steps(emitters, 12);
    const auto& particles = emitters.alive()[0].particles;
    REQUIRE(particles.size() == 2);
    // Each particle moves at its emitter's speed, and consecutive particles spin in opposite directions.
    CHECK(particles[0].speed == 600.0F);
    CHECK(particles[1].speed == 600.0F);
    CHECK(particles[0].spin == 3.0F);
    CHECK(particles[1].spin == -3.0F);
    std::vector<Billboard> billboards;
    emitters.billboards(billboards, {});
    REQUIRE(billboards.size() == 8);
    // The latest particle first.
    const auto& particle = particles[1];
    const float radius = 100.0F * particle.age;
    for (std::size_t link = 0; link < 4; ++link) {
        CAPTURE(link);
        const auto& sprite = billboards[link];
        const Vec3 out = sprite.centre - particle.position;
        CHECK(dot(out, particle.direction) == doctest::Approx(0.0F).epsilon(0.01));
        CHECK(formats::length(out) == doctest::Approx(radius).epsilon(0.002));
        CHECK(sprite.half_width == particle.size);
        CHECK(sprite.texture == (link % 2 == 0 ? 1 : 2));
        CHECK(sprite.frame == (link % 2 == 0 ? (particle.frame + link) % 5 : 0));
        CHECK(!sprite.has_distance_fade);
    }
    // A quarter of a turn from one sprite to the next.
    const Vec3 across = billboards[0].centre + billboards[2].centre;
    CHECK(formats::length(across - particle.position * 2.0F) == doctest::Approx(0.0F).epsilon(0.01));
    CHECK(dot(billboards[0].centre - particle.position, billboards[1].centre - particle.position) ==
          doctest::Approx(0.0F).epsilon(0.01));
    // The earlier particle has the wider ring.
    CHECK(formats::length(billboards[4].centre - particles[0].position) > radius);
}

TEST_CASE("the particles of a kind drawn by depth are drawn from the farthest from the camera to the nearest") {
    auto kind = jet();
    kind.max_particles = 2;
    kind.phase_seconds = {0.01F, 1.0F, 0.1F};
    kind.interval = 0.05F;
    kind.seconds = 1.0F;
    std::vector<Billboard> by_age;
    std::vector<Billboard> from_below;
    std::vector<Billboard> from_above;
    for (const bool by_depth : {false, true}) {
        kind.flags = effects::emitter_flag::cone | (by_depth ? effects::emitter_flag::by_depth : 0U);
        auto emitters = emitters_of({kind});
        REQUIRE(emitters.make(0, {}));
        take_steps(emitters, 12);
        REQUIRE(emitters.alive()[0].particles.size() == 2);
        if (by_depth) {
            emitters.billboards(from_below, {0.0F, -1000.0F, 0.0F});
            emitters.billboards(from_above, {0.0F, 1000.0F, 0.0F});
        } else {
            emitters.billboards(by_age, {0.0F, -1000.0F, 0.0F});
        }
    }
    REQUIRE(by_age.size() == 2);
    REQUIRE(from_below.size() == 2);
    REQUIRE(from_above.size() == 2);
    // The latest is the lower one.
    CHECK(by_age[0].centre.y < by_age[1].centre.y);
    CHECK(from_below[0].centre.y > from_below[1].centre.y);
    CHECK(from_above[0].centre.y < from_above[1].centre.y);
}

TEST_CASE("a particle of a lit kind has the colour of the brightest light on it, channel by channel, or of none") {
    auto kind = jet();
    kind.flags |= effects::emitter_flag::lit;
    auto emitters = emitters_of({kind, jet()});
    const Vec3 at{160.0F, 320.0F, 480.0F};
    REQUIRE(emitters.make(0, at));
    REQUIRE(emitters.make(1, at));
    take_steps(emitters, 12);
    const Vec3 lit_one = emitters.alive()[0].particles[0].position;
    // In level units, of which a world unit is a sixteenth: a red one 400 world units off that
    // reaches 800, and a faint white one that reaches the particle too.
    const level::PointLight red{{(lit_one.x + 400.0F) / 16.0F, lit_one.y / 16.0F, lit_one.z / 16.0F},
                                50.0F,
                                {1.0F, 0.2F, 0.0F}};
    const level::PointLight white{{lit_one.x / 16.0F, lit_one.y / 16.0F, lit_one.z / 16.0F}, 10.0F, {0.3F, 0.3F, 0.3F}};
    std::vector<Vec3> asked_at;
    const effects::LightingAt lighting = [&](const Vec3& emitter) {
        asked_at.push_back(emitter);
        return effects::ParticleLighting{{64.0F, 64.0F, 64.0F}, {red, white}};
    };
    std::vector<Billboard> billboards;
    emitters.billboards(billboards, {}, 0.0F, lighting);
    REQUIRE(billboards.size() == 2);
    // Half of the red light's 255 and 51, truncated, against the white light's 76 and the 64
    // of no light.
    CHECK(billboards[0].colour[0] == doctest::Approx(127.0F / 255.0F));
    CHECK(billboards[0].colour[1] == doctest::Approx(76.0F / 255.0F));
    CHECK(billboards[0].colour[2] == doctest::Approx(76.0F / 255.0F));
    // The kind that is not lit is in full light, and nothing is asked for it.
    CHECK(billboards[1].colour == std::array{1.0F, 1.0F, 1.0F});
    CHECK(asked_at == std::vector{at});

    SUBCASE("out of reach of every light it has the colour of no light, which is the light of the day outdoors") {
        const effects::LightingAt by_day = [](const Vec3&) {
            return effects::ParticleLighting{{96.5F, 300.0F, 0.0F}, {}};
        };
        billboards.clear();
        emitters.billboards(billboards, {}, 0.0F, by_day);
        CHECK(billboards[0].colour == std::array{96.0F / 255.0F, 1.0F, 0.0F});
    }
    SUBCASE("and is in full light when nothing says what lights it") {
        billboards.clear();
        emitters.billboards(billboards, {});
        CHECK(billboards[0].colour == std::array{1.0F, 1.0F, 1.0F});
    }
}

TEST_CASE("an emitter is left out when the box around its sprites is out of view, and nothing is asked for it") {
    namespace flag = effects::emitter_flag;
    auto kind = jet();
    kind.max_particles = 40;
    kind.seconds = 10.0F;
    kind.interval = 0.02F;
    kind.phase_seconds = {0.1F, 0.5F, 0.3F};
    kind.spread = 60;
    kind.jitter = 30;
    kind.size_range = 10;
    for (const std::uint32_t flags : {std::uint32_t{flag::cone}, std::uint32_t{flag::ring}, std::uint32_t{flag::sphere},
                                      flag::sphere | flag::funnel, flag::cone | flag::rings, flag::cone | flag::lit}) {
        CAPTURE(flags);
        kind.flags = flags;
        auto emitters = emitters_of({kind});
        REQUIRE(emitters.make(0, {1000.0F, 0.0F, 0.0F}));
        REQUIRE(emitters.make(0, {9000.0F, 0.0F, 0.0F}));
        take_steps(emitters, 40);
        constexpr float ahead = 0.01F;
        std::vector<Billboard> all;
        emitters.billboards(all, {}, ahead);

        std::vector<Billboard> shown;
        std::size_t lit = 0;
        const effects::LightingAt lighting = [&](const Vec3&) {
            ++lit;
            return effects::ParticleLighting{{255.0F, 255.0F, 255.0F}, {}};
        };
        Vec3 low{};
        Vec3 high{};
        emitters.billboards(shown, {}, ahead, lighting, [&](const Vec3& from, const Vec3& to) {
            const bool first = to.x < 5000.0F;
            if (first) {
                low = from;
                high = to;
            }
            return first;
        });
        REQUIRE(!shown.empty());
        REQUIRE(shown.size() < all.size());
        CHECK(std::equal(shown.begin(), shown.end(), all.begin()));
        CHECK(lit == ((flags & flag::lit) != 0 ? 1 : 0));
        for (const auto& sprite : shown) {
            const float reach = sprite.half_width * std::numbers::sqrt2_v<float> - 0.01F;
            REQUIRE(sprite.centre.x - reach >= low.x);
            REQUIRE(sprite.centre.y - reach >= low.y);
            REQUIRE(sprite.centre.z - reach >= low.z);
            REQUIRE(sprite.centre.x + reach <= high.x);
            REQUIRE(sprite.centre.y + reach <= high.y);
            REQUIRE(sprite.centre.z + reach <= high.z);
        }
    }
}

TEST_CASE("a particle of a kind that ends on a hit ends where something stops it") {
    auto kind = jet();
    kind.flags |= effects::emitter_flag::ends_on_hit;
    kind.next = 1;
    auto left = jet();
    left.seconds = 5.0F;
    auto emitters = emitters_of({kind, left});
    REQUIRE(emitters.make(0, {7.0F, 0.0F, 9.0F}));
    // Ten units a step: the ceiling is met in the third step of flight.
    take_steps(emitters, 4, ceiling_at(25.0F));
    REQUIRE(emitters.alive().size() == 2);
    REQUIRE(emitters.alive()[0].particles.size() == 1);
    CHECK(emitters.alive()[0].particles[0].position == Vec3{7.0F, 25.0F, 9.0F});
    CHECK(emitters.alive()[0].particles[0].phase == 2);
    // The next kind is made there, aimed as its kind is.
    CHECK(emitters.alive()[1].kind == 1);
    CHECK(emitters.alive()[1].position == Vec3{7.0F, 25.0F, 9.0F});
    CHECK(emitters.alive()[1].direction == Vec3{0.0F, 1.0F, 0.0F});
    take_steps(emitters, 1, ceiling_at(25.0F));
    REQUIRE(emitters.alive().size() == 1);
    CHECK(emitters.alive()[0].kind == 1);

    SUBCASE("and a next kind drawn as rings is aimed where the surface faces") {
        left.flags |= effects::emitter_flag::rings;
        auto ringed = emitters_of({kind, left});
        REQUIRE(ringed.make(0, {}));
        take_steps(ringed, 4, ceiling_at(25.0F));
        REQUIRE(ringed.alive().size() == 2);
        CHECK(ringed.alive()[1].direction.y == doctest::Approx(-1.0F));
    }
    SUBCASE("and flies on where nothing does") {
        auto free = emitters_of({kind, left});
        REQUIRE(free.make(0, {}));
        take_steps(free, 4);
        CHECK(only_particle(free).position.y == doctest::Approx(30.0F));
    }
}

TEST_CASE("a particle of a kind that bounces flies back from what stops it, slower") {
    auto kind = jet();
    kind.flags |= effects::emitter_flag::bounces;
    kind.direction = {3.0F, 4.0F, 0.0F};
    auto emitters = emitters_of({kind});
    REQUIRE(emitters.make(0, {}));
    // Eight units up a step.
    take_steps(emitters, 4, ceiling_at(20.0F));
    const auto& particle = only_particle(emitters);
    CHECK(particle.position.y == 20.0F);
    CHECK(particle.direction.x == doctest::Approx(0.6F));
    CHECK(particle.direction.y == doctest::Approx(-0.8F));
    CHECK(particle.speed == doctest::Approx(480.0F));
    CHECK(particle.age == 0.0F);
    take_steps(emitters, 1, ceiling_at(20.0F));
    CHECK(only_particle(emitters).position.y == doctest::Approx(20.0F - 480.0F * 0.8F * step));
}

TEST_CASE("where a particle ends, an emitter of the kind that follows its own is made") {
    auto kind = jet();
    kind.next = 1;
    auto left = jet();
    left.seconds = 5.0F;
    left.direction = {1.0F, 0.0F, 0.0F};
    auto emitters = emitters_of({kind, left});
    REQUIRE(emitters.make(0, {}));
    take_steps(emitters, 36);
    REQUIRE(emitters.alive().size() == 1);
    CHECK(emitters.alive()[0].kind == 0);
    const float height = emitters.alive()[0].particles.empty() ? 0.0F : emitters.alive()[0].particles[0].position.y;
    take_steps(emitters, 2);
    REQUIRE(emitters.alive().size() == 1);
    CHECK(emitters.alive()[0].kind == 1);
    CHECK(emitters.alive()[0].position.y >= height);
    CHECK(emitters.alive()[0].direction == Vec3{1.0F, 0.0F, 0.0F});
}

TEST_CASE("a lasting emitter emits until it is stopped, and its particles leave no emitter where they end") {
    auto kind = jet();
    kind.next = 1;
    auto emitters = emitters_of({kind, jet()});
    effects::EmitterSetup setup;
    setup.lasting = true;
    const auto id = emitters.make(0, {}, setup);
    REQUIRE(id);
    // Ten particle lifetimes, although the kind's emitter lasts less than one step.
    take_steps(emitters, 360);
    REQUIRE(emitters.alive().size() == 1);
    CHECK(emitters.alive()[0].kind == 0);
    CHECK(emitters.alive()[0].particles.size() == 1);
    emitters.stop(*id);
    take_steps(emitters, 1);
    CHECK(emitters.alive().size() == 1);
    take_steps(emitters, 36);
    CHECK(emitters.alive().empty());
}

TEST_CASE("an emitter run alone gets as far as one stepped for as long, while the others stand still") {
    auto kind = jet();
    kind.interval = 0.1F;
    kind.max_particles = 100;
    effects::EmitterSetup setup;
    setup.lasting = true;
    auto stepped = emitters_of({kind});
    REQUIRE(stepped.make(0, {}, setup));
    take_steps(stepped, 33);

    auto emitters = emitters_of({kind});
    const auto run = emitters.make(0, {}, setup);
    const auto other = emitters.make(0, {}, setup);
    REQUIRE(run);
    REQUIRE(other);
    emitters.run(*run, 0.55F, {});
    emitters.run(*other + 1, 1.0F, {});
    REQUIRE(emitters.alive().size() == 2);
    CHECK(emitters.alive()[0].id == *other);
    CHECK(emitters.alive()[0].particles.empty());
    const auto& particles = emitters.alive()[1].particles;
    const auto& expected = stepped.alive()[0].particles;
    REQUIRE(particles.size() == expected.size());
    REQUIRE(particles.size() > 1);
    CHECK(particles.front().position == expected.front().position);
    CHECK(particles.back().position == expected.back().position);
}

TEST_CASE("the flags of a kind change the texture, the size, the speed and the opacity of its particles") {
    using namespace effects::emitter_flag;
    const auto particle_of = [](std::uint32_t flags, int steps) {
        auto kind = jet();
        kind.flags |= flags;
        kind.textures = {1, 2, 3};
        auto emitters = emitters_of({kind});
        REQUIRE(emitters.make(0, {}));
        take_steps(emitters, steps);
        return only_particle(emitters);
    };
    SUBCASE("a texture for each phase") {
        CHECK(particle_of(texture_by_phase, 2).texture == 0);
        CHECK(particle_of(texture_by_phase, 12).texture == 1);
        CHECK(particle_of(texture_by_phase, 24).texture == 2);
    }
    SUBCASE("a size or a speed that shrinks with every step while the particle is not wholly there") {
        CHECK(particle_of(0, 30).size == 40.0F);
        CHECK(particle_of(0, 30).speed == 600.0F);
        const auto early = particle_of(shrinks | slows, 2);
        // The first step after it is emitted: a sixth of the way in.
        CHECK(early.size == doctest::Approx(40.0F * (0.5F + 0.5F / 6.0F)).epsilon(0.001));
        CHECK(early.speed == doctest::Approx(600.0F * (0.5F + 0.5F / 6.0F)).epsilon(0.001));
        const auto there = particle_of(shrinks | slows, 12);
        CHECK(particle_of(shrinks | slows, 17).size == there.size);
        CHECK(particle_of(shrinks | slows, 24).size < there.size);
        CHECK(particle_of(shrinks | slows, 24).speed < there.speed);
    }
    SUBCASE("a size that follows the fade") {
        auto kind = jet();
        kind.flags |= grows_in;
        kind.size_range = 10;
        auto emitters = emitters_of({kind});
        REQUIRE(emitters.make(0, {}));
        take_steps(emitters, 4);
        CHECK(only_particle(emitters).size == doctest::Approx(40.0F * 0.5F + 10.0F).epsilon(0.01));
        take_steps(emitters, 8);
        CHECK(only_particle(emitters).size == 50.0F);
    }
    SUBCASE("a leap over the time to fade in") {
        const auto leapt = particle_of(leaps_in, 2);
        CHECK(leapt.phase == 1);
        CHECK(leapt.position.y == doctest::Approx(600.0F * 0.1F + 600.0F * step));
    }
    SUBCASE("less than full opacity") {
        CHECK(particle_of(0, 12).alpha == 255);
        CHECK(particle_of(faint, 12).alpha == 51);
        CHECK(particle_of(dim, 12).alpha == 89);
        CHECK(particle_of(half_opaque, 12).alpha == 127);
        CHECK(particle_of(faint | half_opaque, 12).alpha == 51);
    }
    SUBCASE("a frame that stays") {
        const auto first = particle_of(still_frame, 2);
        CHECK(particle_of(still_frame, 30).frame == first.frame);
    }
}

TEST_CASE("the frame of a particle's texture advances 16 times a second, round the frames of the texture") {
    auto kind = jet();
    kind.phase_seconds = {1.0F, 1.0F, 1.0F};
    auto emitters = emitters_of({kind});
    REQUIRE(emitters.make(0, {}));
    take_steps(emitters, 1);
    const auto first = only_particle(emitters).frame;
    CHECK(first < 5);
    take_steps(emitters, 60);
    CHECK(only_particle(emitters).frame == (first + 16) % 5);
}

TEST_CASE("the same seed gives the same particles, and another seed others") {
    auto kind = jet();
    kind.max_particles = 50;
    kind.flags = 0;
    kind.speed_range = 100;
    const auto positions = [&](std::uint32_t seed) {
        auto emitters = emitters_of({kind}, seed);
        REQUIRE(emitters.make(0, {}));
        take_steps(emitters, 5);
        std::vector<Vec3> at;
        for (const auto& particle : emitters.alive()[0].particles) {
            at.push_back(particle.position);
        }
        return at;
    };
    CHECK(positions(7) == positions(7));
    CHECK(positions(7) != positions(8));
}

TEST_CASE("the particles are billboards of their size and their texture, the latest of each emitter first") {
    auto first = jet();
    first.max_particles = 2;
    first.textures = {1};
    auto second = jet();
    second.textures = {3};
    second.blend = Blend::Multiply;
    second.size = 15;
    auto emitters = emitters_of({first, second});
    REQUIRE(emitters.make(0, {}));
    REQUIRE(emitters.make(1, {50.0F, 0.0F, 0.0F}));
    take_steps(emitters, 1);
    std::vector<Billboard> early;
    emitters.billboards(early, {});
    // The two particles that have not started to fade in are not drawn.
    CHECK(emitters.particle_count() == 3);
    CHECK(early.size() == 1);
    take_steps(emitters, 3);
    std::vector<Billboard> billboards;
    emitters.billboards(billboards, {});
    REQUIRE(billboards.size() == 3);
    CHECK(billboards[0].centre.y > billboards[1].centre.y);
    CHECK(billboards[0].texture == 1);
    CHECK(billboards[0].half_width == 40.0F);
    CHECK(billboards[0].half_height == 40.0F);
    CHECK(billboards[0].blend == Blend::Additive);
    CHECK(billboards[0].has_distance_fade);
    CHECK(billboards[1].opacity == doctest::Approx(127.0F / 255.0F).epsilon(0.02));
    CHECK(billboards[1].frame < 5);
    CHECK(billboards[2].centre.x == 50.0F);
    CHECK(billboards[2].texture == 3);
    CHECK(billboards[2].frame == 0);
    CHECK(billboards[2].half_width == 15.0F);
    CHECK(billboards[2].blend == Blend::Multiply);

    SUBCASE("each where it flies to in the time ahead") {
        std::vector<Billboard> ahead;
        emitters.billboards(ahead, {}, 0.01F);
        REQUIRE(ahead.size() == 3);
        CHECK(ahead[2].centre.y == doctest::Approx(billboards[2].centre.y + 6.0F));
    }
    SUBCASE("and there are none once the emitters are cleared") {
        emitters.clear();
        billboards.clear();
        emitters.billboards(billboards, {});
        CHECK(billboards.empty());
        CHECK(emitters.particle_count() == 0);
    }
}
