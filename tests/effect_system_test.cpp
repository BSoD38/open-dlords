#include "engine/effects/effect_system.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

using namespace odl;
using data::EmitterKind;
using effects::Billboard;
using effects::Blend;
using effects::EffectSystem;
using effects::Emitters;
using effects::LitKind;
using formats::Vec3;

namespace {

constexpr float step = Emitters::step_seconds;
constexpr Vec3 camera{0.0F, 0.0F, 0.0F};
constexpr std::size_t kind_count = 64;
constexpr std::size_t texture_count = 129;

// A table with every kind of emitter that the effects make: each emits a particle every hundredth
// of a second for as long as it is let, straight along its direction, and its particles last a
// second.
data::EffectTable table() {
    data::EffectTable made;
    made.textures.assign(texture_count, "sparks/spark.al8");
    EmitterKind kind;
    kind.flags = effects::emitter_flag::cone;
    kind.max_particles = 1000;
    kind.direction = {0.0F, 1.0F, 0.0F};
    kind.seconds = 60.0F;
    kind.interval = 0.01F;
    kind.phase_seconds = {0.25F, 0.5F, 0.25F};
    kind.speed = 100;
    kind.size = 10;
    kind.textures = {1};
    made.emitters.assign(kind_count, kind);
    return made;
}

// Four frames for every texture but the burst's, which has ten.
std::vector<std::uint16_t> frames() {
    std::vector<std::uint16_t> counts(texture_count, 4);
    counts[99] = 10;
    return counts;
}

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

std::vector<Billboard> billboards_of(const EffectSystem& effects) {
    std::vector<Billboard> billboards;
    effects.billboards(billboards, {});
    return billboards;
}

const effects::Emitter* emitter_of_kind(const EffectSystem& effects, int kind) {
    const auto& alive = effects.emitters().alive();
    const auto found =
        std::find_if(alive.begin(), alive.end(), [&](const effects::Emitter& e) { return e.kind == kind; });
    return found == alive.end() ? nullptr : &*found;
}

} // namespace

TEST_CASE("a fire missile is a glow under a sprite with a trail of smoke, and two emitters follow it") {
    EffectSystem effects(table(), frames());
    effects.launch(LitKind::FireMissile, {0.0F, 100.0F, 0.0F}, {0.0F, 100.0F, 1.0F});
    CHECK(billboards_of(effects).empty());
    effects.advance(0.25F, {}, camera);
    REQUIRE(effects.alive().size() == 1);
    const Vec3 at = effects.alive()[0].position;
    CHECK(at.z == doctest::Approx(2048.0F));

    const auto drawn = billboards_of(effects);
    REQUIRE(drawn.size() > 2);
    CHECK(drawn[0] == Billboard{at, 336.0F, 336.0F, 110, drawn[0].frame, 1.0F, Blend::Alpha, false});
    CHECK(drawn[0].frame < 4);
    CHECK(drawn[1] == Billboard{at, 256.0F, 256.0F, 110, drawn[1].frame, 1.0F, Blend::Additive, false});
    // A frame of the sprite every 33 ms.
    CHECK(drawn[1].frame == 7 % 4);

    SUBCASE("the puffs of the trail lie along its path, the older the fainter and the smaller, for 0.35 s") {
        std::vector<Billboard> puffs;
        for (std::size_t i = 2; i < drawn.size() && !drawn[i].fades_far_away; ++i) {
            puffs.push_back(drawn[i]);
        }
        // One for every fiftieth of the quarter of a second flown.
        CHECK(puffs.size() >= 11);
        CHECK(puffs.size() <= 13);
        for (const auto& puff : puffs) {
            CHECK(puff.texture == 110);
            CHECK(puff.blend == Blend::Alpha);
            // One shrinks to between a half and all of its first size.
            CHECK(puff.half_width <= 256.0F);
            CHECK(puff.half_width >= 128.0F);
            CHECK(puff.centre.y == 100.0F);
            CHECK(puff.centre.z <= at.z);
            CHECK(puff.centre.z >= at.z - 8192.0F * 0.36F);
        }
        std::sort(puffs.begin(), puffs.end(),
                  [](const Billboard& a, const Billboard& b) { return a.centre.z < b.centre.z; });
        CHECK(std::is_sorted(puffs.begin(), puffs.end(),
                             [](const Billboard& a, const Billboard& b) { return a.opacity < b.opacity; }));
        // The first was left a thirtieth of a second into the flight.
        CHECK(puffs.front().opacity == doctest::Approx((0.35F - 0.25F + 2.0F * step) / 0.35F).epsilon(0.03));
        CHECK(puffs.front().half_width < 256.0F);
        CHECK(puffs.back().opacity > 0.9F);
        CHECK(puffs.back().half_width >= 250.0F);
    }
    SUBCASE("the emitters are at the missile and aimed back along its path") {
        for (const int kind : {41, 42}) {
            const auto* emitter = emitter_of_kind(effects, kind);
            REQUIRE(emitter != nullptr);
            CHECK(emitter->position == at);
            CHECK(emitter->direction == Vec3{0.0F, 0.0F, -1.0F});
            CHECK(emitter->seconds_left > 0.0F);
            CHECK(!emitter->particles.empty());
        }
        CHECK(emitter_of_kind(effects, 41)->textures == std::vector<std::uint16_t>{108});
        CHECK(emitter_of_kind(effects, 42)->textures == std::vector<std::uint16_t>{110});
        // They left particles all along the path, not only where a long step ended.
        const auto& particles = emitter_of_kind(effects, 41)->particles;
        const auto farthest_back = std::min_element(
            particles.begin(), particles.end(),
            [](const effects::Particle& a, const effects::Particle& b) { return a.position.z < b.position.z; });
        CHECK(farthest_back->position.z < 400.0F);
    }
    SUBCASE("where something stops it, they stop, two others are left and the burst it ends in is drawn") {
        effects.advance(0.1F, wall_at(2500.0F), camera);
        REQUIRE(effects.alive().size() == 1);
        CHECK(effects.alive()[0].kind == LitKind::Burst);
        const Vec3 ended_at = effects.alive()[0].position;
        CHECK(ended_at.z == doctest::Approx(2244.0F).epsilon(0.001));
        CHECK(!(emitter_of_kind(effects, 41)->seconds_left > 0.0F));
        CHECK(!(emitter_of_kind(effects, 42)->seconds_left > 0.0F));
        for (const int kind : {43, 45}) {
            const auto* left = emitter_of_kind(effects, kind);
            REQUIRE(left != nullptr);
            CHECK(left->position == ended_at);
            CHECK(left->direction == Vec3{0.0F, 1.0F, 0.0F});
        }
        const auto after = billboards_of(effects);
        REQUIRE(!after.empty());
        // The burst alone, without a glow or a trail, and then the particles.
        CHECK(after[0] == Billboard{ended_at, 1536.0F, 1536.0F, 99, after[0].frame, 1.0F, Blend::Alpha, false});
        CHECK(after[1].fades_far_away);

        // A frame of the burst every 62 ms, and the last one to its end.
        const float burst_seconds = 0.1F - (2500.0F - 2048.0F) / 8192.0F;
        CHECK(after[0].frame == static_cast<std::uint16_t>(burst_seconds / 0.062F));
        effects.advance(0.3F, wall_at(2500.0F), camera);
        CHECK(billboards_of(effects)[0].frame == static_cast<std::uint16_t>((burst_seconds + 0.3F) / 0.062F));
        effects.advance(0.22F, wall_at(2500.0F), camera);
        CHECK(billboards_of(effects)[0].frame == 9);
        effects.advance(0.2F, wall_at(2500.0F), camera);
        CHECK(effects.alive().empty());
        const auto left = billboards_of(effects);
        CHECK(std::all_of(left.begin(), left.end(),
                          [](const Billboard& billboard) { return billboard.fades_far_away; }));
    }
}

TEST_CASE("the bolt and the shadow missile have their own textures, emitters and trail") {
    EffectSystem effects(table(), frames());
    SUBCASE("a bolt has no trail") {
        effects.launch(LitKind::Bolt, {}, {0.0F, 0.0F, 1.0F});
        effects.advance(0.1F, {}, camera);
        const auto drawn = billboards_of(effects);
        REQUIRE(drawn.size() > 2);
        CHECK(drawn[0].texture == 118);
        CHECK(drawn[0].half_width == 440.0F);
        CHECK(drawn[0].opacity == doctest::Approx(180.0F / 255.0F));
        CHECK(drawn[1].texture == 115);
        CHECK(drawn[2].fades_far_away);
        REQUIRE(emitter_of_kind(effects, 51) != nullptr);
        CHECK(emitter_of_kind(effects, 51)->textures == std::vector<std::uint16_t>{115, 116, 117});
        REQUIRE(emitter_of_kind(effects, 42) != nullptr);
        CHECK(emitter_of_kind(effects, 42)->textures == std::vector<std::uint16_t>{115});
        // At 0.85 of its kind's size.
        CHECK(emitter_of_kind(effects, 42)->size == 8);
        effects.advance(0.1F, wall_at(1500.0F), camera);
        REQUIRE(emitter_of_kind(effects, 52) != nullptr);
        REQUIRE(emitter_of_kind(effects, 53) != nullptr);
        CHECK(emitter_of_kind(effects, 53)->textures == std::vector<std::uint16_t>{115, 115, 116});
    }
    SUBCASE("a shadow missile leaves a trail that darkens what is behind it, in puffs that rise and grow") {
        effects.launch(LitKind::ShadowMissile, {}, {0.0F, 0.0F, 1.0F});
        effects.advance(0.3F, {}, camera);
        const auto drawn = billboards_of(effects);
        REQUIRE(drawn.size() > 3);
        CHECK(drawn[0].texture == 126);
        CHECK(drawn[1].texture == 126);
        std::vector<Billboard> puffs;
        for (std::size_t i = 2; i < drawn.size() && !drawn[i].fades_far_away; ++i) {
            puffs.push_back(drawn[i]);
        }
        // One every hundredth of a second, for half a second.
        CHECK(puffs.size() >= 29);
        CHECK(puffs.size() <= 31);
        bool risen = false;
        for (const auto& puff : puffs) {
            CHECK(puff.texture == 128);
            CHECK(puff.blend == Blend::Multiply);
            CHECK(puff.half_width >= 16.0F);
            CHECK(puff.half_width <= 16.0F * 16.0F);
            CHECK(puff.centre.y >= 0.0F);
            CHECK(puff.centre.y <= 32.0F * 0.31F);
            risen = risen || puff.centre.y > 0.0F;
        }
        CHECK(risen);
        REQUIRE(emitter_of_kind(effects, 42) != nullptr);
        CHECK(emitter_of_kind(effects, 42)->textures == std::vector<std::uint16_t>{128});
    }
}

TEST_CASE("an orb is a flat sprite in a glow, with two emitters that turn about it, aimed apart") {
    EffectSystem effects(table(), frames());
    effects.launch(LitKind::Orb, {}, {0.0F, 0.0F, 1.0F});
    effects.advance(step, {}, camera);
    const auto drawn = billboards_of(effects);
    REQUIRE(drawn.size() >= 2);
    CHECK(drawn[0].texture == 118);
    CHECK(drawn[0].half_width == 440.0F);
    CHECK(drawn[0].half_height == 220.0F);
    CHECK(drawn[0].opacity == 1.0F);
    CHECK(drawn[1].texture == 108);
    CHECK(drawn[1].half_width == 256.0F);
    CHECK(drawn[1].half_height == 64.0F);
    CHECK(drawn[1].blend == Blend::Additive);

    const auto& emitters = effects.emitters().alive();
    REQUIRE(emitters.size() == 2);
    CHECK(emitters[0].kind == 54);
    CHECK(emitters[1].kind == 54);
    CHECK(emitters[0].textures == std::vector<std::uint16_t>{108, 119, 120});
    const Vec3 first = emitters[0].direction;
    CHECK(first.y == 0.0F);
    CHECK(std::hypot(first.x, first.z) == doctest::Approx(1.0F));
    CHECK(emitters[1].direction.x == doctest::Approx(-first.x));
    CHECK(emitters[1].direction.z == doctest::Approx(-first.z));

    // One and a half turns a second: a quarter turn in a sixth of a second.
    effects.advance(10.0F * step, {}, camera);
    const Vec3 turned = effects.emitters().alive()[0].direction;
    CHECK(first.x * turned.x + first.z * turned.z == doctest::Approx(0.0F).scale(1.0).epsilon(0.02));
    CHECK(effects.emitters().alive()[0].position == effects.alive()[0].position);

    SUBCASE("stopped, it stays drawn as it was while its light lasts, and leaves an emitter at 0.65 of its kind") {
        effects.advance(0.2F, wall_at(800.0F), camera);
        REQUIRE(effects.alive().size() == 2);
        CHECK(effects.alive()[0].kind == LitKind::Flare);
        CHECK(effects.alive()[1].kind == LitKind::Orb);
        CHECK(effects.alive()[1].stopped);
        const auto* left = emitter_of_kind(effects, 53);
        REQUIRE(left != nullptr);
        CHECK(left->textures == std::vector<std::uint16_t>{115, 115, 121});
        CHECK(left->size == 6);
        CHECK(left->position == effects.alive()[0].position);
        for (const auto& emitter : effects.emitters().alive()) {
            CHECK((emitter.kind == 53 || !(emitter.seconds_left > 0.0F)));
        }
        const auto stopped = billboards_of(effects);
        CHECK(stopped[0].texture == 118);
        CHECK(stopped[1].texture == 108);
        const auto frame = stopped[1].frame;
        effects.advance(0.1F, wall_at(800.0F), camera);
        CHECK(billboards_of(effects)[1].frame == frame);
        effects.advance(0.4F, wall_at(800.0F), camera);
        CHECK(effects.alive().size() == 1);
        CHECK(billboards_of(effects)[0].fades_far_away);
    }
}

TEST_CASE("a swirl is two emitters carried round a circle, one high above the other, and two left at its end") {
    EffectSystem effects(table(), frames());
    const Vec3 centre{5000.0F, 100.0F, -300.0F};
    effects.launch(LitKind::Swirl, {}, centre);
    effects.advance(step, {}, camera);
    const auto* low = emitter_of_kind(effects, 36);
    const auto* high = emitter_of_kind(effects, 37);
    REQUIRE(low != nullptr);
    REQUIRE(high != nullptr);
    CHECK(std::hypot(low->position.x - centre.x, low->position.z - centre.z) == doctest::Approx(1024.0F));
    CHECK(low->position.y == centre.y);
    CHECK(high->position.x == low->position.x);
    CHECK(high->position.z == low->position.z);
    CHECK(high->position.y == centre.y + 6144.0F);
    CHECK(low->textures == std::vector<std::uint16_t>{95});
    // Nothing is drawn of the swirl itself.
    for (const auto& billboard : billboards_of(effects)) {
        CHECK(billboard.fades_far_away);
    }
    const Vec3 before = low->position;
    // A third of a turn in two ninths of a second.
    effects.advance(2.0F / 9.0F, {}, camera);
    const Vec3 after = emitter_of_kind(effects, 36)->position;
    const float cosine = ((before.x - centre.x) * (after.x - centre.x) + (before.z - centre.z) * (after.z - centre.z)) /
                         (1024.0F * 1024.0F);
    CHECK(cosine == doctest::Approx(-0.5F).epsilon(0.05));

    effects.advance(3.0F, {}, camera);
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind == LitKind::Flare);
    const auto* wide = emitter_of_kind(effects, 62);
    const auto* wider = emitter_of_kind(effects, 63);
    REQUIRE(wide != nullptr);
    REQUIRE(wider != nullptr);
    CHECK(wide->position == centre);
    CHECK(wider->position == centre);
    CHECK(wide->size == 20);
    CHECK(wider->size == 30);
    CHECK(wider->textures == std::vector<std::uint16_t>{95, 95, 95});
    CHECK(!(emitter_of_kind(effects, 36)->seconds_left > 0.0F));
    CHECK(!(emitter_of_kind(effects, 37)->seconds_left > 0.0F));
}

TEST_CASE("the emitters take a step for each sixtieth of a second that goes by, however the time comes") {
    EffectSystem at_once(table(), frames());
    EffectSystem by_frames(table(), frames());
    for (auto* effects : {&at_once, &by_frames}) {
        effects->launch(LitKind::Swirl, {}, {1000.0F, 0.0F, 0.0F});
    }
    at_once.advance(0.5F, {}, camera);
    // Frames of a 144 Hz display.
    for (int frame = 0; frame < 72; ++frame) {
        by_frames.advance(1.0F / 144.0F, {}, camera);
    }
    const auto particles = static_cast<double>(at_once.emitters().particle_count());
    CHECK(particles > 80.0);
    CHECK(static_cast<double>(by_frames.emitters().particle_count()) == doctest::Approx(particles).epsilon(0.05));

    SUBCASE("and a particle is drawn where it has flown to since the last step") {
        EffectSystem effects(table(), frames());
        effects.launch(LitKind::Swirl, {}, {1000.0F, 0.0F, 0.0F});
        for (int i = 0; i < 20; ++i) {
            effects.advance(step, {}, camera);
        }
        const auto before = billboards_of(effects);
        effects.advance(step * 0.5F, {}, camera);
        const auto after = billboards_of(effects);
        REQUIRE(before.size() == after.size());
        REQUIRE(!before.empty());
        CHECK(after.back().centre.y - before.back().centre.y == doctest::Approx(100.0F * step * 0.5F).epsilon(0.05));
    }
}

TEST_CASE("nothing is drawn of an effect whose texture there is not, and nothing at all once the effects are cleared") {
    auto counts = frames();
    counts[110] = 0;
    EffectSystem effects(table(), counts);
    CHECK(effects.burst_frames() == 10);
    effects.launch(LitKind::FireMissile, {}, {0.0F, 0.0F, 1.0F});
    effects.advance(0.1F, {}, camera);
    const auto drawn = billboards_of(effects);
    REQUIRE(!drawn.empty());
    for (const auto& billboard : drawn) {
        CHECK(billboard.fades_far_away);
    }
    effects.clear();
    CHECK(effects.alive().empty());
    CHECK(effects.emitters().alive().empty());
    CHECK(billboards_of(effects).empty());

    // A burst without a texture still lasts a frame's time.
    counts[99] = 0;
    CHECK(EffectSystem(table(), counts).burst_frames() == 1);
}
