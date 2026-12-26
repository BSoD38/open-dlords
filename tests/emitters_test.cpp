#include "engine/effects/emitters.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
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

float length(const Vec3& v) {
    return std::hypot(v.x, v.y, v.z);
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
    const auto after_a_second = emitters.particle_count();
    CHECK(after_a_second >= 4);
    CHECK(after_a_second <= 5);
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
    // Each is emitted as far along its path as the time it was due before the step's end.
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

TEST_CASE("an emitter is its kind at a scale, with the direction and the textures it is given in place of its kind's") {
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
    CHECK(emitter.direction == Vec3{0.0F, 0.0F, -1.0F});
    CHECK(emitter.gravity == 20.0F);
    CHECK(emitter.jitter == 25);
    CHECK(emitter.speed == 1500);
    CHECK(emitter.speed_range == 50);
    CHECK(emitter.size == 100);
    CHECK(emitter.size_range == 15);
    CHECK(emitter.textures == std::vector<std::uint16_t>{1, 3, 3});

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
        CHECK(length({particle.position.x - 1.0F, particle.position.y - 2.0F, particle.position.z - 3.0F}) <= 25.0F);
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

TEST_CASE("kinds whose particles circle their emitter or make a chain are not simulated, nor are kinds there are not") {
    auto ring = jet();
    ring.flags = effects::emitter_flag::ring;
    auto sphere = jet();
    sphere.flags = effects::emitter_flag::sphere;
    auto chain = jet();
    chain.flags = effects::emitter_flag::chain;
    auto emitters = emitters_of({jet(), ring, sphere, chain});
    CHECK(emitters.simulated(0));
    for (const std::size_t kind : {1, 2, 3, 4}) {
        CHECK(!emitters.simulated(kind));
        CHECK(!emitters.make(kind, {}));
    }
    CHECK(emitters.alive().empty());
}

TEST_CASE("a particle of a kind that ends on a hit ends where something stops it") {
    auto kind = jet();
    kind.flags |= effects::emitter_flag::ends_on_a_hit;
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
    // The next kind is made there, aimed the way the surface faces.
    CHECK(emitters.alive()[1].kind == 1);
    CHECK(emitters.alive()[1].position == Vec3{7.0F, 25.0F, 9.0F});
    CHECK(emitters.alive()[1].direction.y == doctest::Approx(-1.0F));
    take_steps(emitters, 1, ceiling_at(25.0F));
    REQUIRE(emitters.alive().size() == 1);
    CHECK(emitters.alive()[0].kind == 1);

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
    auto emitters = emitters_of({kind});
    effects::EmitterSetup setup;
    setup.direction = Vec3{3.0F, 4.0F, 0.0F};
    REQUIRE(emitters.make(0, {}, setup));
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
    // Ten lives of a particle, where the kind's emitter lasts less than one step.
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
    emitters.billboards(early);
    // Nothing of the two particles that have not started to fade in.
    CHECK(emitters.particle_count() == 3);
    CHECK(early.size() == 1);
    take_steps(emitters, 3);
    std::vector<Billboard> billboards;
    emitters.billboards(billboards);
    REQUIRE(billboards.size() == 3);
    CHECK(billboards[0].centre.y > billboards[1].centre.y);
    CHECK(billboards[0].texture == 1);
    CHECK(billboards[0].half_width == 40.0F);
    CHECK(billboards[0].half_height == 40.0F);
    CHECK(billboards[0].blend == Blend::Additive);
    CHECK(billboards[0].fades_far_away);
    CHECK(billboards[1].opacity == doctest::Approx(127.0F / 255.0F).epsilon(0.02));
    CHECK(billboards[1].frame < 5);
    CHECK(billboards[2].centre.x == 50.0F);
    CHECK(billboards[2].texture == 3);
    CHECK(billboards[2].frame == 0);
    CHECK(billboards[2].half_width == 15.0F);
    CHECK(billboards[2].blend == Blend::Multiply);

    SUBCASE("each where it flies to in the time ahead") {
        std::vector<Billboard> ahead;
        emitters.billboards(ahead, 0.01F);
        REQUIRE(ahead.size() == 3);
        CHECK(ahead[2].centre.y == doctest::Approx(billboards[2].centre.y + 6.0F));
    }
    SUBCASE("and there are none once the emitters are cleared") {
        emitters.clear();
        billboards.clear();
        emitters.billboards(billboards);
        CHECK(billboards.empty());
        CHECK(emitters.particle_count() == 0);
    }
}
