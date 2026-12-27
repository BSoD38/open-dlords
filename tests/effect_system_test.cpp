#include "engine/effects/effect_system.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

using namespace odl;
using data::EmitterKind;
using effects::Billboard;
using effects::Blend;
using effects::EffectKind;
using effects::EffectSystem;
using effects::Emitters;
using effects::LitKind;
using formats::Vec3;

namespace {

constexpr float step = Emitters::step_seconds;
constexpr Vec3 camera{0.0F, 0.0F, 0.0F};
constexpr std::size_t kind_count = 90;
constexpr std::size_t texture_count = 138;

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

// Four frames for every texture but those of the two bursts, which have ten and six.
std::vector<std::uint16_t> frames() {
    std::vector<std::uint16_t> counts(texture_count, 4);
    counts[99] = 10;
    counts[100] = 6;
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

std::vector<effects::Lightning> lightning_of(const EffectSystem& effects) {
    std::vector<effects::Lightning> lightning;
    effects.lightning(lightning);
    return lightning;
}

std::vector<effects::EffectModel> models_of(const EffectSystem& effects, const Vec3& seen_from = {}) {
    std::vector<effects::EffectModel> models;
    effects.models(models, seen_from);
    return models;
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

TEST_CASE("the kinds that are only emitters make them where they are put, with their textures and scale") {
    struct Made {
        std::uint8_t kind;
        int emitter;
        std::vector<std::uint16_t> textures;
        float scale;
    };
    const std::vector<Made> expected{
        {21, 43, {95}, 0.75F},      {21, 45, {95}, 0.75F},      {114, 43, {95}, 0.75F},   {95, 45, {30}, 0.75F},
        {96, 43, {115}, 0.75F},     {118, 45, {116}, 0.75F},    {122, 43, {110}, 0.75F},  {125, 45, {126}, 0.75F},
        {68, 77, {11, 10}, 0.75F},  {68, 78, {9, 10}, 0.75F},   {109, 39, {108}, 1.0F},   {109, 44, {109}, 1.0F},
        {110, 40, {107}, 1.0F},     {113, 49, {109}, 2.5F},     {132, 72, {137}, 2.5F},
    };
    const Vec3 at{100.0F, 200.0F, 300.0F};
    for (const auto& made : expected) {
        CAPTURE(int{made.kind});
        CAPTURE(made.emitter);
        EffectSystem effects(table(), frames());
        REQUIRE(effects.launch(EffectKind{made.kind}, {}, at));
        effects.advance(step, {}, camera);
        CHECK(effects.alive().empty());
        const auto* emitter = emitter_of_kind(effects, made.emitter);
        REQUIRE(emitter);
        CHECK(emitter->position == at);
        CHECK(emitter->textures == made.textures);
        // The size of the table's kinds is 10.
        CHECK(emitter->size == static_cast<int>(10.0F * made.scale));
    }

    SUBCASE("one stays for three seconds with its emitter, which then emits no more") {
        EffectSystem effects(table(), frames());
        REQUIRE(effects.launch(EffectKind{123}, {}, at));
        effects.advance(2.9F, {}, camera);
        REQUIRE(effects.alive().size() == 1);
        const auto* emitter = emitter_of_kind(effects, 66);
        REQUIRE(emitter);
        CHECK(emitter->position == at);
        CHECK(emitter->textures == std::vector<std::uint16_t>{128});
        CHECK(emitter->direction == Vec3{0.0F, 1.0F, 0.0F});
        CHECK(emitter->seconds_left > 0.0F);
        effects.advance(0.2F, {}, camera);
        CHECK(effects.alive().empty());
        REQUIRE(emitter_of_kind(effects, 66));
        CHECK(emitter_of_kind(effects, 66)->seconds_left <= 0.0F);
    }
}

TEST_CASE("the missiles that are not lit have their own sprites, emitters and ends") {
    const Vec3 from{0.0F, 100.0F, 0.0F};
    const auto flown = [&](std::uint8_t kind, float seconds) {
        EffectSystem effects(table(), frames());
        REQUIRE(effects.launch(EffectKind{kind}, from, {0.0F, 100.0F, 1.0F}));
        effects.advance(seconds, {}, camera);
        return effects;
    };
    SUBCASE("one is a sprite by alpha in a glow, with two emitters, and leaves two more where it stops") {
        auto effects = flown(23, 0.25F);
        const Vec3 at = effects.alive()[0].position;
        CHECK(at.z == doctest::Approx(2048.0F));
        const auto drawn = billboards_of(effects);
        REQUIRE(drawn.size() > 2);
        CHECK(drawn[0] == Billboard{at, 420.0F, 420.0F, 10, drawn[0].frame, 1.0F, Blend::Alpha, false});
        CHECK(drawn[1] == Billboard{at, 256.0F, 256.0F, 9, 7 % 4, 1.0F, Blend::Alpha, false});
        REQUIRE(emitter_of_kind(effects, 75));
        CHECK(emitter_of_kind(effects, 75)->textures == std::vector<std::uint16_t>{11, 10});
        CHECK(emitter_of_kind(effects, 75)->direction.z == doctest::Approx(-1.0F));
        REQUIRE(emitter_of_kind(effects, 76));
        CHECK(emitter_of_kind(effects, 76)->textures == std::vector<std::uint16_t>{10});

        effects.advance(0.25F, wall_at(3000.0F), camera);
        CHECK(effects.alive().empty());
        REQUIRE(emitter_of_kind(effects, 77));
        CHECK(emitter_of_kind(effects, 77)->position.z == doctest::Approx(3000.0F));
        CHECK(emitter_of_kind(effects, 77)->textures == std::vector<std::uint16_t>{11, 10});
        REQUIRE(emitter_of_kind(effects, 78));
        CHECK(emitter_of_kind(effects, 78)->textures == std::vector<std::uint16_t>{9, 10});
    }
    SUBCASE("a small one has a smaller sprite and smaller emitters") {
        auto effects = flown(36, 0.25F);
        const Vec3 at = effects.alive()[0].position;
        CHECK(at.z == doctest::Approx(1536.0F));
        const auto drawn = billboards_of(effects);
        REQUIRE(!drawn.empty());
        CHECK(drawn[0] == Billboard{at, 160.0F, 160.0F, 30, 7 % 4, 1.0F, Blend::Additive, false});
        REQUIRE(emitter_of_kind(effects, 42));
        CHECK(emitter_of_kind(effects, 42)->size == 6);
        effects.advance(0.25F, wall_at(2000.0F), camera);
        REQUIRE(emitter_of_kind(effects, 52));
        CHECK(emitter_of_kind(effects, 52)->size == 6);
        CHECK(emitter_of_kind(effects, 53));
    }
    SUBCASE("three are a sprite alone, one of them with a trail of faint puffs, and leave a burst") {
        const std::array<std::uint16_t, 3> textures{95, 96, 97};
        for (std::uint8_t kind = 98; kind <= 100; ++kind) {
            CAPTURE(int{kind});
            auto effects = flown(kind, 0.25F);
            const Vec3 at = effects.alive()[0].position;
            const auto drawn = billboards_of(effects);
            REQUIRE(!drawn.empty());
            CHECK(drawn[0] ==
                  Billboard{at, 256.0F, 256.0F, textures[kind - 98U], 7 % 4, 1.0F, Blend::Additive, false});
            CHECK(effects.emitters().alive().empty());
            if (kind == 98) {
                // A puff every 15 ms that lasts a tenth of a second, at 0.35 of its opacity.
                REQUIRE(drawn.size() >= 6);
                CHECK(drawn.size() <= 9);
                CHECK(drawn[1].texture == 95);
                CHECK(drawn[1].blend == Blend::Alpha);
                CHECK(drawn[1].half_width <= 256.0F);
                CHECK(drawn[1].half_width >= 128.0F);
                CHECK(drawn[1].opacity <= 0.35F);
            } else {
                CHECK(drawn.size() == 1);
            }
            effects.advance(0.25F, wall_at(3000.0F), camera);
            REQUIRE(effects.alive().size() == 1);
            CHECK(effects.alive()[0].kind == LitKind::Burst);
        }
    }
    SUBCASE("four are a wide glow and a sprite that fade in over a second, 1,024 units behind") {
        struct Faint {
            std::uint8_t kind;
            std::uint16_t glow;
            std::uint16_t sprite;
            std::uint16_t particles;
        };
        for (const auto& faint : {Faint{128, 114, 128, 131}, Faint{129, 118, 134, 108}, Faint{130, 106, 133, 120},
                                  Faint{131, 135, 127, 132}}) {
            CAPTURE(int{faint.kind});
            // Not drawn before its opacity is 1 of 255, a thirty-second of a second in.
            CHECK(billboards_of(flown(faint.kind, 0.02F)).empty());
            auto effects = flown(faint.kind, 0.5F);
            const Vec3 at = effects.alive()[0].position;
            CHECK(at.z == doctest::Approx(2048.0F));
            const Vec3 behind{at.x, at.y, at.z - 1024.0F};
            const auto drawn = billboards_of(effects);
            REQUIRE(drawn.size() > 2);
            CHECK(drawn[0] ==
                  Billboard{behind, 3072.0F, 3072.0F, faint.glow, drawn[0].frame, 16.0F / 255.0F, Blend::Alpha, false});
            // A frame every third of a second.
            CHECK(drawn[1] ==
                  Billboard{behind, 768.0F, 768.0F, faint.sprite, 1, 32.0F / 255.0F, Blend::Additive, false});
            REQUIRE(emitter_of_kind(effects, 71));
            CHECK(emitter_of_kind(effects, 71)->textures == std::vector<std::uint16_t>{faint.particles});
            effects.advance(1.0F, {}, camera);
            const auto later = billboards_of(effects);
            CHECK(later[0].opacity == doctest::Approx(32.0F / 255.0F));
            CHECK(later[1].opacity == doctest::Approx(64.0F / 255.0F));
        }
    }
    SUBCASE("two are twelve sprites in a row behind them, on frames picked anew, and leave a burst and an emitter") {
        const std::array<std::uint16_t, 2> textures{94, 98};
        for (const int number : {97, 101}) {
            CAPTURE(number);
            const auto kind = static_cast<std::uint8_t>(number);
            const std::uint16_t texture = textures[kind == 97 ? 0 : 1];
            auto effects = flown(kind, 0.125F);
            const Vec3 at = effects.alive()[0].position;
            CHECK(at.z == doctest::Approx(2048.0F));
            const auto drawn = billboards_of(effects);
            REQUIRE(drawn.size() == 12);
            for (std::size_t place = 0; place < 12; ++place) {
                const Vec3 centre{at.x, at.y, at.z - 28.0F * static_cast<float>(place)};
                CHECK(drawn[place] ==
                      Billboard{centre, 64.0F, 64.0F, texture, drawn[place].frame, 1.0F, Blend::Additive, false});
                CHECK(drawn[place].frame < 4);
            }
            effects.advance(0.125F, wall_at(3000.0F), camera);
            REQUIRE(effects.alive().size() == 1);
            CHECK(effects.alive()[0].kind == LitKind::Burst);
            CHECK(effects.alive()[0].position.z == doctest::Approx(3000.0F));
            REQUIRE(emitter_of_kind(effects, 32));
            CHECK(emitter_of_kind(effects, 32)->position.z == doctest::Approx(3000.0F));
            CHECK(emitter_of_kind(effects, 32)->textures == std::vector<std::uint16_t>{texture});
        }
    }
}

TEST_CASE("the other burst shows its own texture, and one kind is a wide sprite that fades out at its end") {
    const Vec3 at{0.0F, 0.0F, 5000.0F};
    SUBCASE("the other burst, for as long as its six frames take") {
        EffectSystem effects(table(), frames());
        REQUIRE(effects.launch(EffectKind{103}, {}, at));
        effects.advance(0.2F, {}, camera);
        const auto drawn = billboards_of(effects);
        REQUIRE(drawn.size() == 1);
        CHECK(drawn[0] == Billboard{at, 1536.0F, 1536.0F, 100, 3, 1.0F, Blend::Alpha, false});
        effects.advance(0.2F, {}, camera);
        CHECK(effects.alive().empty());
    }
    SUBCASE("the wide sprite goes through its frames in an order of its own, 16 steps a second") {
        EffectSystem effects(table(), frames());
        REQUIRE(effects.launch(EffectKind{120}, {}, at));
        const std::array<std::uint16_t, 7> order{0, 1, 0, 2, 3, 2, 0};
        for (std::size_t step_of_it = 0; step_of_it < order.size(); ++step_of_it) {
            CAPTURE(step_of_it);
            effects.advance(step_of_it == 0 ? 0.03F : 0.0625F, {}, camera);
            const auto drawn = billboards_of(effects);
            REQUIRE(drawn.size() == 1);
            CHECK(drawn[0] == Billboard{at, 1024.0F, 512.0F, 125, order[step_of_it], 1.0F, Blend::Alpha, false});
        }
        // Thirty seconds in full, then two over which it fades.
        effects.advance(30.5F, {}, camera);
        REQUIRE(effects.alive().size() == 1);
        const auto fading = billboards_of(effects);
        REQUIRE(fading.size() == 1);
        CHECK(fading[0].opacity < 0.6F);
        CHECK(fading[0].opacity > 0.4F);
        effects.advance(1.2F, {}, camera);
        CHECK(effects.alive().empty());
    }
}

TEST_CASE("a kind of rings is three flat quads, one above another, that widen, slow down and fade out") {
    const Vec3 at{0.0F, 1000.0F, 5000.0F};
    const Vec3 eye{0.0F, 2000.0F, 0.0F};
    const auto drawn_at = [&](std::uint8_t kind, float seconds) {
        EffectSystem effects(table(), frames());
        REQUIRE(effects.launch(EffectKind{kind}, {}, at));
        effects.advance(seconds, {}, eye);
        std::vector<Billboard> billboards;
        effects.billboards(billboards, eye);
        return billboards;
    };
    const auto radius_after = [](float seconds) {
        return 512.0F + 32768.0F / 3.0F * (1.0F - std::exp(-3.0F * seconds));
    };
    // 320 units nearer the camera along the line to it.
    const auto nearer = [&](const Vec3& centre) {
        const float apart = length(centre - eye);
        return eye + (centre - eye) * ((apart - 320.0F) / apart);
    };
    const auto check_ring = [&](const Billboard& ring, int which, float age) {
        CAPTURE(which);
        const Vec3 centre = nearer({at.x, at.y - 512.0F + 256.0F * static_cast<float>(which), at.z});
        CHECK(ring.centre.x == doctest::Approx(centre.x).epsilon(0.001));
        CHECK(ring.centre.y == doctest::Approx(centre.y).epsilon(0.001));
        CHECK(ring.centre.z == doctest::Approx(centre.z).epsilon(0.001));
        CHECK(ring.half_width == doctest::Approx(radius_after(age)).epsilon(0.01));
        CHECK(ring.half_height == ring.half_width);
        CHECK(ring.texture == 4);
        CHECK(ring.frame == 0);
        CHECK(ring.blend == Blend::Alpha);
        // Flat, and turned a third of a turn more than the one below it.
        const float angle = static_cast<float>(which) * 2.0F * 3.14159265F / 3.0F;
        CHECK(ring.up.x == doctest::Approx(std::sin(angle)).epsilon(0.001));
        CHECK(ring.up.y == 0.0F);
        CHECK(ring.up.z == doctest::Approx(std::cos(angle)).epsilon(0.001));
        CHECK(ring.across.x == doctest::Approx(std::cos(angle)).epsilon(0.001));
        CHECK(ring.across.y == 0.0F);
        CHECK(ring.across.z == doctest::Approx(-std::sin(angle)).epsilon(0.001));
    };

    SUBCASE("a new one every 75 ms") {
        const auto first = drawn_at(26, 0.05F);
        REQUIRE(first.size() == 1);
        check_ring(first[0], 0, 0.05F);
        CHECK(first[0].opacity == 1.0F);
        const auto all = drawn_at(26, 0.2F);
        REQUIRE(all.size() == 3);
        check_ring(all[0], 0, 0.2F);
        check_ring(all[1], 1, 0.125F);
        check_ring(all[2], 2, 0.05F);
    }
    SUBCASE("each is whole for a second, fades for two and is gone, and the effect with the last") {
        const auto fading = drawn_at(26, 2.0F);
        REQUIRE(fading.size() == 3);
        check_ring(fading[0], 0, 2.0F);
        CHECK(fading[0].opacity == doctest::Approx(128.0F / 255.0F).epsilon(0.02));
        CHECK(fading[2].opacity > fading[0].opacity);
        // Nearly as wide as it gets, 11,434.7 units.
        CHECK(fading[0].half_width > 11400.0F);
        CHECK(drawn_at(26, 3.05F).size() == 2);
        CHECK(drawn_at(26, 3.2F).empty());
    }
    SUBCASE("the three kinds around what launched them have the next three textures") {
        for (const int number : {27, 28, 29}) {
            CAPTURE(number);
            EffectSystem effects(table(), frames());
            const Vec3 source{300.0F, 400.0F, 500.0F};
            REQUIRE(effects.launch(EffectKind{static_cast<std::uint8_t>(number)}, source, at));
            effects.advance(0.05F, {}, source);
            std::vector<Billboard> billboards;
            effects.billboards(billboards, eye);
            REQUIRE(billboards.size() == 1);
            CHECK(billboards[0].texture == number - 22);
            CHECK(std::abs(billboards[0].centre.x - source.x) < 320.0F);
        }
    }
}

TEST_CASE("a beam is a strip to where it ends, turned about itself to face the camera, with two emitters there") {
    const Vec3 from{0.0F, 0.0F, 1000.0F};
    const Vec3 eye{0.0F, 500.0F, 0.0F};
    const auto beams_of = [&](const EffectSystem& effects, const Vec3& seen_from) {
        std::vector<Billboard> billboards;
        effects.billboards(billboards, seen_from);
        std::erase_if(billboards, [](const Billboard& b) { return b.up == Vec3{}; });
        return billboards;
    };

    EffectSystem effects(table(), frames());
    REQUIRE(effects.launch(EffectKind{88}, from, {0.0F, 0.0F, 9000.0F}));
    effects.advance(step, {}, eye);
    auto drawn = beams_of(effects, eye);
    REQUIRE(drawn.size() == 1);
    CHECK(drawn[0] == Billboard{{0.0F, 0.0F, 5000.0F}, 64.0F, 4000.0F, 101, 0, 145.0F / 255.0F, Blend::Additive, false,
                                {0.0F, 1.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F}});

    SUBCASE("its emitters are where it ends, aimed back along it, until its 2.4 seconds are over") {
        effects.advance(0.5F, wall_at(5000.0F), eye);
        drawn = beams_of(effects, eye);
        REQUIRE(drawn.size() == 1);
        CHECK(drawn[0].centre.z == doctest::Approx(3000.0F));
        CHECK(drawn[0].half_height == doctest::Approx(2000.0F));
        const auto* small = emitter_of_kind(effects, 80);
        const auto* large = emitter_of_kind(effects, 81);
        REQUIRE(small);
        REQUIRE(large);
        CHECK(small->position.z == doctest::Approx(5000.0F));
        CHECK(small->direction.z == doctest::Approx(-1.0F));
        CHECK(small->textures == std::vector<std::uint16_t>{116, 116, 132});
        CHECK(small->size == 5);
        CHECK(large->position.z == doctest::Approx(5000.0F));
        CHECK(large->textures == std::vector<std::uint16_t>{116, 116, 116});
        CHECK(large->size == 12);
        CHECK(small->seconds_left > 0.0F);
        effects.advance(2.0F, {}, eye);
        CHECK(effects.alive().empty());
        CHECK(beams_of(effects, eye).empty());
        REQUIRE(emitter_of_kind(effects, 80));
        CHECK(emitter_of_kind(effects, 80)->seconds_left <= 0.0F);
    }
    SUBCASE("a camera that looks straight along it sees nothing of it") {
        CHECK(beams_of(effects, {0.0F, 0.0F, -300.0F}).empty());
    }
    SUBCASE("from the other side it is turned the other way") {
        drawn = beams_of(effects, {0.0F, -500.0F, 0.0F});
        REQUIRE(drawn.size() == 1);
        CHECK(drawn[0].across == Vec3{-1.0F, 0.0F, 0.0F});
    }
    SUBCASE("a long one is as many quads as it is 128 half widths long") {
        EffectSystem longer(table(), frames());
        REQUIRE(longer.launch(EffectKind{88}, from, {0.0F, 0.0F, 21000.0F}));
        longer.advance(step, {}, eye);
        drawn = beams_of(longer, eye);
        REQUIRE(drawn.size() == 2);
        CHECK(drawn[0].centre.z == doctest::Approx(6000.0F));
        CHECK(drawn[1].centre.z == doctest::Approx(16000.0F));
        CHECK(drawn[0].half_height == doctest::Approx(5000.0F));
    }
    SUBCASE("the two other kinds have their own colours, width and textures") {
        struct Other {
            std::uint8_t kind;
            float half_width;
            std::array<float, 3> colour;
            std::vector<std::uint16_t> small;
            std::uint16_t large;
        };
        for (const auto& other : {Other{89, 64.0F, {128.0F / 255.0F, 0.0F, 1.0F}, {92, 92, 131}, 92},
                                  Other{105, 52.0F, {1.0F, 224.0F / 255.0F, 0.0F}, {115, 115, 108}, 115}}) {
            CAPTURE(int{other.kind});
            EffectSystem others(table(), frames());
            REQUIRE(others.launch(EffectKind{other.kind}, from, {0.0F, 0.0F, 5000.0F}));
            others.advance(step, {}, eye);
            drawn = beams_of(others, eye);
            REQUIRE(drawn.size() == 1);
            CHECK(drawn[0].half_width == other.half_width);
            CHECK(drawn[0].colour == other.colour);
            CHECK(drawn[0].texture == 101);
            REQUIRE(emitter_of_kind(others, 80));
            CHECK(emitter_of_kind(others, 80)->textures == other.small);
            REQUIRE(emitter_of_kind(others, 81));
            CHECK(emitter_of_kind(others, 81)->textures == std::vector<std::uint16_t>(3, other.large));
        }
    }
    SUBCASE("one kind is a thin strip of a colour alone, without emitters, that stays until it is ended") {
        EffectSystem lasting(table(), frames());
        const auto id = lasting.launch(EffectKind{104}, from, {0.0F, 0.0F, 1001.0F});
        REQUIRE(id);
        lasting.advance(5.0F, wall_at(5096.0F), eye);
        drawn = beams_of(lasting, eye);
        // 4,096 units in quads of 2,048.
        REQUIRE(drawn.size() == 2);
        CHECK(drawn[0] == Billboard{{0.0F, 0.0F, 2024.0F}, 16.0F, 1024.0F, 0, 0, 145.0F / 255.0F, Blend::Alpha, false,
                                    {1.0F, 64.0F / 255.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F}});
        CHECK(lasting.emitters().alive().empty());
        lasting.end(*id);
        lasting.advance(step, {}, eye);
        CHECK(beams_of(lasting, eye).empty());
    }
}

TEST_CASE("lightning grows from over its start to where it ends in 0.3 s, bends anew all the time and fades out") {
    const Vec3 start{0.0F, 32.0F, 1000.0F};
    const Vec3 way{0.0F, -32.0F, 8000.0F};
    EffectSystem effects(table(), frames());
    CHECK(lightning_of(effects).empty());
    REQUIRE(effects.launch(EffectKind{92}, {0.0F, 0.0F, 1000.0F}, {0.0F, 0.0F, 9000.0F}));
    effects.advance(0.15F, {}, camera);
    CHECK(billboards_of(effects).empty());
    CHECK(effects.emitters().alive().empty());
    auto drawn = lightning_of(effects);
    REQUIRE(drawn.size() == 1);
    CHECK(drawn[0].start == start);
    // A fifth of the way at first, and the rest by the square of the time.
    CHECK(drawn[0].end.z == doctest::Approx(1000.0F + 8000.0F * 0.4F));
    CHECK(drawn[0].end.y == doctest::Approx(32.0F - 32.0F * 0.4F));
    CHECK(drawn[0].opacity == 1.0F);
    CHECK(drawn[0].colour == std::array<float, 3>{32.0F / 255.0F, 0.0F, 160.0F / 255.0F});
    CHECK(drawn[0].end_colour == std::array<float, 3>{16.0F / 255.0F, 0.0F, 96.0F / 255.0F});
    const float reached = length(drawn[0].end - drawn[0].start);
    CHECK(drawn[0].texture_length == doctest::Approx(1.61217F + 0.43953F * reached));
    CHECK(drawn[0].texture_start ==
          doctest::Approx(-49.2921F * std::pow(reached, 0.5169F) / drawn[0].texture_length * 0.15F));

    SUBCASE("its tangents change every 0.19 s, the one at its start little by little") {
        effects.advance(0.25F, {}, camera);
        auto before = lightning_of(effects).at(0);
        const float spread = 0.2F * length(way);
        // What the tangent turns by in a step, from one end of its spread to the other in 0.19 s.
        const float most_turned = 2.0F * spread * step / 0.19F * 1.01F;
        int changes = 0;
        float widest = 0.0F;
        for (int i = 0; i < 114; ++i) {
            effects.advance(step, {}, camera);
            const auto bolt = lightning_of(effects).at(0);
            CHECK(bolt.end.z == doctest::Approx(9000.0F));
            const Vec3 at_start = bolt.start_tangent - way;
            const Vec3 at_end = bolt.end_tangent - way * 0.9F;
            const Vec3 turned = bolt.start_tangent - before.start_tangent;
            for (const auto axis : {&Vec3::x, &Vec3::y, &Vec3::z}) {
                CHECK(std::abs(at_start.*axis) <= spread * 1.001F);
                CHECK(std::abs(at_end.*axis) <= spread * 1.001F);
                CHECK(std::abs(turned.*axis) <= most_turned);
                widest = std::max(widest, std::abs(at_end.*axis));
            }
            changes += bolt.end_tangent == before.end_tangent ? 0 : 1;
            before = bolt;
        }
        CHECK(changes == 10);
        CHECK(widest > spread * 0.5F);
    }
    SUBCASE("until it has grown its start keeps its tangent, which is none at first, from one change to the next") {
        EffectSystem growing(table(), frames());
        for (int i = 0; i < 8; ++i) {
            REQUIRE(growing.launch(EffectKind{92}, {}, {0.0F, 0.0F, 8000.0F}));
        }
        growing.advance(step, {}, camera);
        auto before = lightning_of(growing);
        for (int i = 0; i < 16; ++i) {
            growing.advance(step, {}, camera);
            const auto bolts = lightning_of(growing);
            REQUIRE(bolts.size() == 8);
            for (std::size_t bolt = 0; bolt < bolts.size(); ++bolt) {
                CHECK((bolts[bolt].start_tangent == before[bolt].start_tangent ||
                       bolts[bolt].end_tangent != before[bolt].end_tangent));
            }
            before = bolts;
            if (i == 5) {
                // Each bends first at a time of its own.
                const auto bent = std::count_if(bolts.begin(), bolts.end(), [](const effects::Lightning& bolt) {
                    return bolt.end_tangent != Vec3{};
                });
                CHECK(bent > 0);
                CHECK(bent < 8);
                CHECK(std::all_of(bolts.begin(), bolts.end(),
                                  [](const effects::Lightning& bolt) { return bolt.start_tangent == Vec3{}; }));
            }
        }
    }
    SUBCASE("its emitters are where it ends, aimed back along it, from 0.35 s until its 2.4 seconds are over") {
        effects.advance(0.18F, wall_at(5000.0F), camera);
        CHECK(effects.emitters().alive().empty());
        effects.advance(0.1F, wall_at(5000.0F), camera);
        CHECK(lightning_of(effects).at(0).end.z == doctest::Approx(5000.0F));
        for (const int kind : {80, 81}) {
            CAPTURE(kind);
            const auto* emitter = emitter_of_kind(effects, kind);
            REQUIRE(emitter);
            CHECK(emitter->position.z == doctest::Approx(5000.0F));
            CHECK(emitter->direction.z == doctest::Approx(-1.0F));
            CHECK(emitter->textures == std::vector<std::uint16_t>(3, 126));
            CHECK(emitter->size == (kind == 80 ? 20 : 30));
        }
        effects.advance(1.92F, {}, camera);
        CHECK(lightning_of(effects).at(0).opacity == doctest::Approx(0.5F).epsilon(0.001));
        effects.advance(0.06F, {}, camera);
        CHECK(effects.alive().empty());
        CHECK(lightning_of(effects).empty());
        REQUIRE(emitter_of_kind(effects, 80));
        CHECK(emitter_of_kind(effects, 80)->seconds_left <= 0.0F);
    }
    SUBCASE("the two other kinds have their own colours and textures") {
        effects.launch(EffectKind{93}, {}, {0.0F, 0.0F, 5000.0F});
        effects.launch(EffectKind{137}, {}, {0.0F, 0.0F, 5000.0F});
        effects.advance(0.5F, {}, camera);
        drawn = lightning_of(effects);
        REQUIRE(drawn.size() == 3);
        CHECK(drawn[1].colour == std::array<float, 3>{160.0F / 255.0F, 120.0F / 255.0F, 0.0F});
        CHECK(drawn[1].end_colour == std::array<float, 3>{96.0F / 255.0F, 80.0F / 255.0F, 0.0F});
        CHECK(drawn[2].colour == std::array<float, 3>{0.0F, 24.0F / 255.0F, 160.0F / 255.0F});
        CHECK(drawn[2].end_colour == std::array<float, 3>{0.0F, 24.0F / 255.0F, 96.0F / 255.0F});
        for (const auto texture : std::array<std::uint16_t, 3>{126, 115, 95}) {
            CAPTURE(texture);
            const auto& alive = effects.emitters().alive();
            CHECK(std::count_if(alive.begin(), alive.end(), [&](const effects::Emitter& emitter) {
                      return emitter.textures == std::vector<std::uint16_t>(3, texture);
                  }) == 2);
        }
    }
    SUBCASE("without its texture there is none") {
        auto counts = frames();
        counts[effects::lightning_texture] = 0;
        EffectSystem without(table(), counts);
        REQUIRE(without.launch(EffectKind{92}, {}, {0.0F, 0.0F, 5000.0F}));
        without.advance(0.1F, {}, camera);
        CHECK(lightning_of(without).empty());
    }
}

TEST_CASE("a stream sends sprites at its target that grow on the way, land at the end of their reach and fade out") {
    const Vec3 from{0.0F, 1000.0F, 0.0F};
    const Vec3 to{0.0F, 1000.0F, 4000.0F};
    EffectSystem effects(table(), frames());
    REQUIRE(effects.launch(EffectKind{25}, from, to));

    effects.advance(0.03F, {}, camera);
    REQUIRE(billboards_of(effects).size() == 1);
    const auto first_frame = billboards_of(effects)[0].frame;

    // One every fortieth of a second, 4,096 units a second, none yet at the end of its reach.
    effects.advance(0.48F, {}, camera);
    auto drawn = billboards_of(effects);
    REQUIRE(drawn.size() == 20);
    std::sort(drawn.begin(), drawn.end(),
              [](const Billboard& a, const Billboard& b) { return a.centre.z < b.centre.z; });
    // At 18 frames a second it has gone nine frames on since, through a texture of four.
    CHECK(drawn.back().frame == (first_frame + 1) % 4);
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        CAPTURE(i);
        const Billboard& part = drawn[i];
        CHECK(part.texture == 110);
        CHECK(part.frame < 4);
        CHECK(part.blend == Blend::Additive);
        CHECK(part.opacity == 1.0F);
        CHECK_FALSE(part.fades_far_away);
        CHECK(part.across == Vec3{});
        // 0.01 s old, then one more every 0.025 s; each started up to 64 units off on every axis.
        const float flown = (0.01F + 0.025F * static_cast<float>(i)) * 4096.0F;
        CHECK(std::abs(part.centre.z - flown) < 140.0F);
        CHECK(std::abs(part.centre.y - 1000.0F) <= 64.0F);
        // As large as it gets three quarters of the way to the target.
        const float half_size = 128.0F + 512.0F * std::min(flown / 3000.0F, 1.0F);
        CHECK(std::abs(part.half_width - half_size) < 40.0F);
        CHECK(part.half_height == part.half_width);
    }

    // It sways up to 512 units to either side of its target, and what lands drifts off, any way
    // but down, shrinking to half its size as it fades out over half a second.
    float farthest_aside = 0.0F;
    float highest_fading = 0.0F;
    bool fading_seen = false;
    for (int frame = 0; frame < 120; ++frame) {
        effects.advance(step, {}, camera);
        for (const auto& part : billboards_of(effects)) {
            if (part.opacity == 1.0F) {
                CHECK(part.centre.z < 3072.0F + 140.0F);
                CHECK(std::abs(part.centre.x) < 512.0F * 3072.0F / 4000.0F + 64.0F);
                farthest_aside = std::max(farthest_aside, std::abs(part.centre.x));
                continue;
            }
            fading_seen = true;
            highest_fading = std::max(highest_fading, part.centre.y);
            CHECK(part.half_width == doctest::Approx(320.0F + 320.0F * part.opacity).epsilon(0.02));
            CHECK(part.centre.y > 1000.0F - 65.0F);
            CHECK(length(part.centre - Vec3{0.0F, 1000.0F, 3072.0F}) < 600.0F + 512.0F);
        }
    }
    CHECK(farthest_aside > 200.0F);
    CHECK(fading_seen);
    CHECK(highest_fading > 1000.0F + 64.0F + 100.0F);
    // 0.75 s in flight and 0.5 s fading out.
    CHECK(static_cast<double>(billboards_of(effects).size()) == doctest::Approx(50).epsilon(0.05));

    // It sends them for three seconds, and is over with the last of them.
    effects.advance(1.0F, {}, camera);
    CHECK(effects.alive().size() == 1);
    const auto left = billboards_of(effects).size();
    CHECK(left > 0);
    CHECK(left < 45);
    effects.advance(0.8F, {}, camera);
    CHECK(effects.alive().empty());
    CHECK(billboards_of(effects).empty());
}

TEST_CASE("what stops a part of a stream makes it land there, at its full size") {
    EffectSystem effects(table(), frames());
    REQUIRE(effects.launch(EffectKind{25}, {0.0F, 1000.0F, 0.0F}, {0.0F, 1000.0F, 4000.0F}));
    effects.advance(1.0F, wall_at(1000.0F), camera);
    const auto drawn = billboards_of(effects);
    // A quarter of a second in flight and half a second fading out.
    CHECK(static_cast<double>(drawn.size()) == doctest::Approx(30).epsilon(0.1));
    int landed = 0;
    for (const auto& part : drawn) {
        // What has landed drifts no farther than 512 units.
        CHECK(part.centre.z < 1000.0F + 513.0F);
        // In flight it is no larger there than a third of the way to its full size.
        if (part.half_width > 128.0F + 512.0F / 3.0F + 20.0F) {
            CHECK(part.half_width == doctest::Approx(320.0F + 320.0F * part.opacity).epsilon(0.02));
            ++landed;
        }
    }
    CHECK(landed >= 15);

    int just_landed = 0;
    for (int frame = 0; frame < 30; ++frame) {
        effects.advance(step, wall_at(1000.0F), camera);
        for (const auto& part : billboards_of(effects)) {
            if (part.opacity == 1.0F && part.half_width == 640.0F) {
                CHECK(part.centre.z == 1000.0F);
                ++just_landed;
            }
        }
    }
    CHECK(just_landed >= 15);
}

TEST_CASE("the streams differ in their textures, sizes, speeds and in how their sprites are blended and ordered") {
    const Vec3 from{0.0F, 1000.0F, 1000.0F};
    const Vec3 to{0.0F, 1000.0F, 9000.0F};
    const auto drawn_at = [&](std::uint8_t kind, float seconds) {
        EffectSystem effects(table(), frames());
        REQUIRE(effects.launch(EffectKind{kind}, from, to));
        effects.advance(seconds, {}, camera);
        return billboards_of(effects);
    };
    SUBCASE("a mist is half transparent and drawn from the farthest sprite to the nearest") {
        const auto mist = drawn_at(24, 1.51F);
        REQUIRE(mist.size() == 30);
        for (const auto& part : mist) {
            CHECK(part.texture == 124);
            CHECK(part.blend == Blend::Alpha);
            CHECK(part.opacity == doctest::Approx(128.0F / 255.0F));
            CHECK(part.half_width >= 96.0F);
            CHECK(part.half_width <= 1024.0F);
        }
        CHECK(std::is_sorted(mist.begin(), mist.end(), [](const Billboard& a, const Billboard& b) {
            return length(a.centre) > length(b.centre);
        }));
        // 2,048 units a second.
        CHECK(mist.front().centre.z == doctest::Approx(1000.0F + 1.5F * 2048.0F).epsilon(0.05));

        // Also when it was sent the nearest first.
        EffectSystem back(table(), frames());
        REQUIRE(back.launch(EffectKind{24}, to, from));
        back.advance(1.51F, {}, camera);
        const auto towards = billboards_of(back);
        REQUIRE(towards.size() == 30);
        CHECK(std::is_sorted(towards.begin(), towards.end(), [](const Billboard& a, const Billboard& b) {
            return length(a.centre) > length(b.centre);
        }));
    }
    SUBCASE("a spray of three textures draws each at a size of its own, the first also backwards") {
        const auto mixed = drawn_at(31, 0.9F);
        std::array<int, 3> seen{};
        for (const auto& part : mixed) {
            const std::size_t place = part.texture == 11 ? 0 : part.texture == 8 ? 1 : 2;
            REQUIRE((place != 2 || part.texture == 10));
            const float scale = place == 0 ? 0.2F : place == 1 ? 0.35F : 1.0F;
            CHECK(part.half_width >= 128.0F * scale - 0.01F);
            CHECK(part.half_width <= 640.0F * scale + 0.01F);
            CHECK(part.frame < 4);
            CHECK(part.blend == Blend::Alpha);
            ++seen[place];
        }
        // Two in four are of the first texture.
        CHECK(seen[0] > seen[1]);
        CHECK(seen[1] > 0);
        CHECK(seen[2] > 0);
        // Started up to 160 units off on every axis.
        const auto [lowest, highest] = std::minmax_element(
            mixed.begin(), mixed.end(), [](const Billboard& a, const Billboard& b) { return a.centre.y < b.centre.y; });
        CHECK(highest->centre.y - lowest->centre.y > 200.0F);

        // One kind sends a sprite every 0.015 s.
        CHECK(drawn_at(41, 0.51F).size() == 34);
    }
    SUBCASE("one kind goes straight up, slows down and sinks at the end") {
        // The first, 0.94 s old, has risen 12,288 x (1 - e^(-0.25 x 0.94)) units and has sunk by
        // 1,024 a second since it flew three quarters of its reach, at 0.75 s.
        const auto risen = drawn_at(135, 0.99F);
        REQUIRE(!risen.empty());
        float highest = 0.0F;
        for (const auto& part : risen) {
            CHECK(part.texture == 110);
            CHECK(part.blend == Blend::Additive);
            CHECK(std::abs(part.centre.x - from.x) <= 64.0F);
            CHECK(std::abs(part.centre.z - from.z) <= 64.0F);
            highest = std::max(highest, part.centre.y - from.y);
        }
        CHECK(highest == doctest::Approx(2378.0F).epsilon(0.05));
    }
}

TEST_CASE("a cloud is sprites that appear around a place, then rise and fade out, for twenty seconds") {
    const Vec3 at{5000.0F, 300.0F, -2000.0F};
    const auto beside = [](const Vec3& a, const Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); };
    EffectSystem effects(table(), frames());
    REQUIRE(effects.launch(EffectKind{33}, at, at));
    effects.advance(4.0F, {}, camera);
    const auto drawn = billboards_of(effects);
    // One every 0.035 s, there for three seconds; the youngest are too faint to be drawn.
    CHECK(static_cast<double>(drawn.size()) == doctest::Approx(84).epsilon(0.04));
    bool appearing = false;
    bool rising = false;
    for (const auto& part : drawn) {
        CHECK(part.texture == 127);
        CHECK(part.blend == Blend::Alpha);
        CHECK(beside(part.centre, at) < 3072.0F);
        CHECK(part.opacity <= 80.0F / 255.0F);
        CHECK(part.half_width >= 96.0F);
        CHECK(part.half_width <= 1024.0F);
        const float risen = part.centre.y - at.y;
        CHECK(risen > 0.0F);
        CHECK(risen < 200.0F + 1536.0F + 1.0F);
        appearing = appearing || risen <= 200.0F;
        rising = rising || risen > 1000.0F;
    }
    CHECK(appearing);
    CHECK(rising);
    CHECK(std::is_sorted(drawn.begin(), drawn.end(),
                         [](const Billboard& a, const Billboard& b) { return length(a.centre) > length(b.centre); }));

    effects.advance(18.5F, {}, camera);
    CHECK(effects.alive().size() == 1);
    CHECK(!billboards_of(effects).empty());
    effects.advance(0.6F, {}, camera);
    CHECK(effects.alive().empty());
    CHECK(billboards_of(effects).empty());

    SUBCASE("one made away from its target goes there") {
        const Vec3 from{at.x - 4000.0F, at.y, at.z};
        REQUIRE(effects.launch(EffectKind{22}, from, at));
        effects.advance(0.5F, {}, camera);
        const auto first = billboards_of(effects);
        REQUIRE(!first.empty());
        for (const auto& part : first) {
            CHECK(part.texture == 128);
            CHECK(beside(part.centre, from) < 3072.0F + 500.0F);
        }
        effects.advance(8.0F, {}, camera);
        const auto there = billboards_of(effects);
        REQUIRE(!there.empty());
        for (const auto& part : there) {
            CHECK(beside(part.centre, at) < 3072.0F);
        }
    }
}

TEST_CASE("a missile that is a model points the way it flies, with an emitter and a trail behind it") {
    const auto flying_to = [](const Vec3& target) {
        EffectSystem effects(table(), frames());
        REQUIRE(effects.launch(EffectKind{106}, {}, target));
        effects.advance(0.125F, {}, camera);
        const auto models = models_of(effects);
        REQUIRE(models.size() == 1);
        return models[0];
    };
    const auto ahead = flying_to({0.0F, 0.0F, 1.0F});
    CHECK(ahead.number == 0);
    CHECK(ahead.scale == 10.0F);
    CHECK(ahead.opacity == 1.0F);
    CHECK(ahead.position.z == doctest::Approx(1250.0F));
    CHECK(ahead.angles == Vec3{0.0F, 0.0F, 0.0F});
    CHECK(flying_to({1.0F, 0.0F, 0.0F}).angles.y == doctest::Approx(256.0F));
    CHECK(flying_to({0.0F, 0.0F, -1.0F}).angles.y == doctest::Approx(512.0F));
    const auto climbing = flying_to({-1.0F, 1.0F, 0.0F}).angles;
    CHECK(climbing.x == doctest::Approx(-128.0F));
    CHECK(climbing.y == doctest::Approx(-256.0F));

    EffectSystem effects(table(), frames());
    effects.launch(EffectKind{106}, {}, {0.0F, 0.0F, 1.0F});
    effects.advance(0.125F, wall_at(2000.0F), camera);
    const auto* behind = emitter_of_kind(effects, 35);
    REQUIRE(behind != nullptr);
    CHECK(behind->position.z == doctest::Approx(1250.0F - 256.0F));
    const auto is_puff = [](const Billboard& billboard) { return billboard.texture == 109; };
    float farthest = -10000.0F;
    float nearest = 10000.0F;
    for (const auto& puff : billboards_of(effects)) {
        if (is_puff(puff)) {
            farthest = std::max(farthest, puff.centre.z);
            nearest = std::min(nearest, puff.centre.z);
        }
    }
    CHECK(nearest >= -256.0F);
    CHECK(farthest <= doctest::Approx(1250.0F - 256.0F));
    CHECK(farthest > 1250.0F - 256.0F - 10000.0F * 0.04F);

    effects.advance(0.1F, wall_at(2000.0F), camera);
    CHECK(models_of(effects).empty());
    CHECK(emitter_of_kind(effects, 32) != nullptr);
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].kind == LitKind::Burst);
    CHECK(effects.alive()[0].position.z == doctest::Approx(2000.0F));
}

TEST_CASE("the models of statuses that are on no creature stand where they are put, each kind with its model and scale") {
    const Vec3 at{0.0F, 0.0F, 1000.0F};
    struct Expected {
        std::uint8_t kind = 0;
        std::uint16_t model = 0;
        float scale = 0;
        float height = 0;
    };
    for (const auto& expected :
         {Expected{1, 1, 20.0F, 0.0F}, Expected{9, 9, 20.0F, 0.0F}, Expected{10, 1, 5.0F, 0.0F},
          Expected{18, 9, 5.0F, 0.0F}, Expected{44, 16, 8.0F, 180.0F}, Expected{45, 17, 8.0F, 0.0F},
          Expected{46, 18, 8.0F, 180.0F}, Expected{49, 21, 8.0F, 180.0F}, Expected{70, 1, 4.0F, 0.0F},
          Expected{78, 9, 4.0F, 0.0F}}) {
        CAPTURE(int{expected.kind});
        EffectSystem effects(table(), frames());
        REQUIRE(effects.launch(EffectKind{expected.kind}, {}, at));
        effects.advance(step, {}, camera);
        const auto models = models_of(effects);
        REQUIRE(models.size() == 1);
        CHECK(models[0].number == expected.model);
        CHECK(models[0].scale == expected.scale);
        CHECK(models[0].position == Vec3{0.0F, expected.height, 1000.0F});
        CHECK(models[0].angles == Vec3{0.0F, 0.0F, 0.0F});
        CHECK(billboards_of(effects).empty());
    }
    SUBCASE("one stays until it is ended and then fades out, as another does from the start") {
        EffectSystem effects(table(), frames());
        const auto stays = effects.launch(EffectKind{1}, {}, at);
        REQUIRE(stays);
        REQUIRE(effects.launch(EffectKind{2}, {}, at));
        effects.advance(1.0F, {}, camera);
        auto models = models_of(effects);
        REQUIRE(models.size() == 2);
        CHECK(models[0].opacity == 1.0F);
        CHECK(models[1].opacity == doctest::Approx(0.5F).epsilon(0.02));
        effects.advance(1.1F, {}, camera);
        models = models_of(effects);
        REQUIRE(models.size() == 1);
        CHECK(models[0].number == 1);
        CHECK(models[0].opacity == 1.0F);
        effects.end(*stays);
        effects.advance(1.5F, {}, camera);
        models = models_of(effects);
        REQUIRE(models.size() == 1);
        CHECK(models[0].opacity == doctest::Approx(0.25F).epsilon(0.05));
        effects.advance(0.6F, {}, camera);
        CHECK(models_of(effects).empty());
    }
    SUBCASE("a radiance is drawn 320 units nearer the camera and fades in its last half second") {
        EffectSystem effects(table(), frames());
        REQUIRE(effects.launch(EffectKind{65}, {}, at));
        effects.advance(1.25F, {}, camera);
        auto models = models_of(effects, {0.0F, 0.0F, 5000.0F});
        REQUIRE(models.size() == 1);
        CHECK(models[0].number == 15);
        CHECK(models[0].scale == 4.0F);
        CHECK(models[0].position.z == doctest::Approx(1320.0F));
        CHECK(models[0].opacity == 1.0F);
        effects.advance(0.5F, {}, camera);
        models = models_of(effects);
        REQUIRE(models.size() == 1);
        CHECK(models[0].opacity == doctest::Approx(0.5F).epsilon(0.05));
        effects.advance(0.3F, {}, camera);
        CHECK(models_of(effects).empty());
    }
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
    effects.launch(EffectKind{25}, {}, {0.0F, 0.0F, 1.0F});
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

namespace {

constexpr std::uint32_t creature = 9;
constexpr std::uint8_t shield_socket = 3;
constexpr std::array<float, 16> on_the_shield{0, 2, 0, 0, -2, 0, 0, 0, 0, 0, 2, 0, 700, -900, 800, 1};

// A creature at a place, whose body has a bone for the socket of a shield alone, under water
// whose surface is 3,000 units up.
effects::Surroundings around_a_creature(const effects::Body& body) {
    effects::Surroundings around;
    around.body_of = [body](std::uint32_t number) { return number == creature ? std::optional(body) : std::nullopt; };
    around.socket_of = [](std::uint32_t, std::uint8_t socket) {
        return socket == shield_socket ? std::optional(on_the_shield) : std::nullopt;
    };
    around.water_over = [](const Vec3& place) { return place.y < 3000.0F ? std::optional(3000.0F) : std::nullopt; };
    return around;
}

constexpr effects::Body standing{{1000.0F, 100.0F, 2000.0F}, 256.0F, 1600.0F, 512.0F};

} // namespace

TEST_CASE("the model of a status on a creature turns with it, and the model of a shield has its socket's transform") {
    EffectSystem effects(table(), frames());
    const auto around = around_a_creature(standing);
    REQUIRE(effects.launch(EffectKind{1}, {}, {}, {{}, creature}));
    REQUIRE(effects.launch(EffectKind{46}, {}, {}, {{}, creature, shield_socket}));
    REQUIRE(effects.launch(EffectKind{38}, {}, {}, {{}, creature, shield_socket}));
    REQUIRE(effects.launch(EffectKind{38}, {}, {}, {{}, creature}));
    effects.advance(step, {}, camera, around);
    const auto models = models_of(effects);
    REQUIRE(models.size() == 4);
    CHECK(models[0].position == standing.position);
    CHECK(models[0].angles == Vec3{0.0F, 256.0F, 0.0F});
    CHECK_FALSE(models[0].transform);
    // Over the feet, where the socket is.
    CHECK(models[1].position == Vec3{700.0F, 100.0F + 180.0F, 900.0F});
    CHECK(models[2].number == 26);
    REQUIRE(models[2].transform);
    CHECK(*models[2].transform == on_the_shield);
    // One that is on no socket stands at the feet, at the scale of its kind.
    CHECK_FALSE(models[3].transform);
    CHECK(models[3].position == standing.position);
    CHECK(models[3].scale == 7.5F);
    CHECK(billboards_of(effects).empty());
}

TEST_CASE("the vines are as wide as their creature, turned on, and turned off as they fade out") {
    EffectSystem effects(table(), frames());
    const auto around = around_a_creature(standing);
    const auto vines = effects.launch(EffectKind{30}, {}, {}, {{}, creature});
    REQUIRE(vines);
    effects.advance(0.5F, {}, camera, around);
    auto models = models_of(effects);
    REQUIRE(models.size() == 1);
    CHECK(models[0].number == 22);
    CHECK(models[0].effect == *vines);
    CHECK(models[0].position == standing.position + Vec3{0.0F, -64.0F, 0.0F});
    CHECK(models[0].angles == Vec3{0.0F, 256.0F, 0.0F});
    CHECK(models[0].scale == doctest::Approx(10.0F));
    CHECK(models[0].opacity == 1.0F);
    REQUIRE(models[0].turned);
    CHECK(models[0].turned->on);
    CHECK(models[0].turned->seconds == doctest::Approx(0.5F));

    effects.end(*vines);
    effects.advance(0.5F, {}, camera, around);
    models = models_of(effects);
    REQUIRE(models.size() == 1);
    CHECK(models[0].opacity == doctest::Approx(0.75F).epsilon(0.02));
    REQUIRE(models[0].turned);
    CHECK_FALSE(models[0].turned->on);
    CHECK(models[0].turned->seconds == doctest::Approx(0.5F).epsilon(0.05));
    effects.advance(1.6F, {}, camera, around);
    CHECK(models_of(effects).empty());
}

TEST_CASE("rings rise over a creature, a new one every second, each for three seconds as it fades") {
    EffectSystem effects(table(), frames());
    const auto around = around_a_creature(standing);
    const auto rings = effects.launch(EffectKind{52}, {}, {}, {{}, creature});
    REQUIRE(rings);
    const auto height_of = [](const Billboard& ring) { return ring.centre.y - standing.position.y - 128.0F; };

    effects.advance(0.125F, {}, camera, around);
    auto drawn = billboards_of(effects);
    REQUIRE(drawn.size() == 1);
    CHECK(drawn[0].texture == 16);
    CHECK(drawn[0].half_width == 768.0F);
    CHECK(drawn[0].half_height == 768.0F);
    CHECK(drawn[0].blend == Blend::Alpha);
    CHECK(drawn[0].centre.x == standing.position.x);
    CHECK(drawn[0].centre.z == standing.position.z);
    CHECK(height_of(drawn[0]) == doctest::Approx(32.0F).epsilon(0.02));
    // It appears over a quarter of a second.
    CHECK(drawn[0].opacity == doctest::Approx(0.5F).epsilon(0.03));
    // Flat, and turned by 64 of 1,024 a second.
    CHECK(drawn[0].up.y == 0.0F);
    CHECK(drawn[0].across.y == 0.0F);
    CHECK(drawn[0].up.x == doctest::Approx(std::sin(8.0F / 1024.0F * 6.2831853F)).epsilon(0.02));
    CHECK(drawn[0].frame == 2);

    effects.advance(2.375F, {}, camera, around);
    drawn = billboards_of(effects);
    REQUIRE(drawn.size() == 3);
    for (int ring = 0; ring < 3; ++ring) {
        CAPTURE(ring);
        const float risen_for = static_cast<float>(ring) + 0.5F;
        CHECK(height_of(drawn[static_cast<std::size_t>(ring)]) == doctest::Approx(256.0F * risen_for).epsilon(0.02));
        const float transparency = ring == 0 ? 106.25F * 0.5F - 21.25F : 85.0F * risen_for;
        CHECK(drawn[static_cast<std::size_t>(ring)].opacity ==
              doctest::Approx((255.0F - transparency) / 255.0F).epsilon(0.03));
        // Each a frame on from the one under it: forty frames gone by, of four.
        CHECK(drawn[static_cast<std::size_t>(ring)].frame == (40 + ring) % 4);
    }
    effects.advance(100.0F, {}, camera, around);
    CHECK(billboards_of(effects).size() == 3);

    SUBCASE("they fade out together over two seconds once the effect is ended") {
        const auto before = billboards_of(effects);
        effects.end(*rings);
        effects.advance(1.0F, {}, camera, around);
        const auto fading = billboards_of(effects);
        REQUIRE(!fading.empty());
        CHECK(fading[0].opacity == doctest::Approx(before[0].opacity - 0.5F).epsilon(0.05));
        effects.advance(1.1F, {}, camera, around);
        CHECK(billboards_of(effects).empty());
        CHECK(effects.alive().empty());
    }
    SUBCASE("each of the six kinds has its texture") {
        const std::array<std::uint16_t, 6> textures{1, 2, 16, 17, 18, 19};
        for (std::uint8_t kind = 50; kind <= 55; ++kind) {
            EffectSystem other(table(), frames());
            REQUIRE(other.launch(EffectKind{kind}, {}, {}));
            other.advance(0.5F, {}, camera);
            const auto of_the_kind = billboards_of(other);
            REQUIRE(of_the_kind.size() == 1);
            CHECK(of_the_kind[0].texture == textures[kind - 50U]);
        }
    }
}

TEST_CASE("bubbles rise from under the top of the creature they are from to the surface of the water") {
    EffectSystem effects(table(), frames());
    const auto around = around_a_creature(standing);
    REQUIRE(effects.launch(EffectKind{43}, {}, {}, {creature, {}}));
    effects.advance(step, {}, camera, around);
    auto drawn = billboards_of(effects);
    // Three at once.
    REQUIRE(drawn.size() == 3);
    const Vec3 from = standing.position + Vec3{0.0F, 1600.0F - 128.0F, 0.0F};
    for (const auto& bubble : drawn) {
        CHECK(bubble.texture == 136);
        CHECK(bubble.frame == 0);
        CHECK(bubble.blend == Blend::Alpha);
        CHECK(bubble.opacity == doctest::Approx(80.0F / 255.0F));
        CHECK(bubble.half_width >= 14.0F);
        CHECK(bubble.half_width <= 33.0F);
        CHECK(std::abs(bubble.centre.x - from.x) <= 64.0F);
        CHECK(std::abs(bubble.centre.y - from.y) <= 64.0F);
        CHECK(std::abs(bubble.centre.z - from.z) <= 64.0F);
    }
    // Then 32 a second, and each rises at 1,024 units a second.
    const float lowest = std::ranges::min(drawn, {}, [](const Billboard& b) { return b.centre.y; }).centre.y;
    effects.advance(0.5F, {}, camera, around);
    drawn = billboards_of(effects);
    CHECK(drawn.size() == 3 + 16);
    CHECK(std::ranges::max(drawn, {}, [](const Billboard& b) { return b.centre.y; }).centre.y >= lowest + 512.0F);
    // 32 in all, and one is gone at the surface, 1,300 units up: the effect with the last.
    effects.advance(1.0F, {}, camera, around);
    drawn = billboards_of(effects);
    CHECK(!drawn.empty());
    CHECK(drawn.size() < 32);
    for (const auto& bubble : drawn) {
        CHECK(bubble.centre.y < 3000.0F);
    }
    effects.advance(1.5F, {}, camera, around);
    CHECK(billboards_of(effects).empty());
    CHECK(effects.alive().empty());

    SUBCASE("out of the water there are none, and the effect is over once it has tried them all") {
        EffectSystem dry(table(), frames());
        REQUIRE(dry.launch(EffectKind{43}, {}, {0.0F, 5000.0F, 0.0F}));
        dry.advance(0.5F, {}, camera, around);
        CHECK(billboards_of(dry).empty());
        CHECK(dry.alive().size() == 1);
        dry.advance(0.6F, {}, camera, around);
        CHECK(dry.alive().empty());
    }
    SUBCASE("a member of the party breathes them out at the socket of its helm") {
        EffectSystem led(table(), frames());
        auto with_a_helm = around;
        with_a_helm.body_of = [](std::uint32_t) { return std::optional(standing); };
        with_a_helm.socket_of = [](std::uint32_t, std::uint8_t socket) {
            return socket == effects::helm_socket ? std::optional(on_the_shield) : std::nullopt;
        };
        REQUIRE(led.launch(EffectKind{43}, {}, {}, {0, {}}));
        led.advance(step, {}, camera, with_a_helm);
        const auto breathed = billboards_of(led);
        REQUIRE(breathed.size() == 3);
        CHECK(std::abs(breathed[0].centre.x - 700.0F) <= 64.0F);
        CHECK(std::abs(breathed[0].centre.y - (800.0F - 128.0F)) <= 64.0F);
        CHECK(std::abs(breathed[0].centre.z - 900.0F) <= 64.0F);
    }
}

TEST_CASE("a swarm is one emitter that goes with it and stays where it stops, until it is over") {
    EffectSystem effects(table(), frames());
    effects::Body far_off = standing;
    far_off.position = {0.0F, 0.0F, 4096.0F};
    const auto around = around_a_creature(far_off);
    REQUIRE(effects.launch(EffectKind{42}, {0.0F, 1200.0F, 0.0F}, {0.0F, 1200.0F, 1.0F}, {{}, creature}));
    effects.advance(0.5F, {}, camera, around);
    REQUIRE(effects.emitters().alive().size() == 1);
    const auto* emitter = emitter_of_kind(effects, 82);
    REQUIRE(emitter != nullptr);
    CHECK(emitter->textures == std::vector<std::uint16_t>{20, 21, 22});
    CHECK(emitter->size == 20);
    CHECK(emitter->position == effects.alive()[0].position);
    // It is not aimed along the flight.
    CHECK(emitter->direction == Vec3{0.0F, 1.0F, 0.0F});
    effects.advance(2.0F, {}, camera, around);
    REQUIRE(effects.alive().size() == 1);
    CHECK(effects.alive()[0].stopped);
    emitter = emitter_of_kind(effects, 82);
    REQUIRE(emitter != nullptr);
    CHECK(emitter->seconds_left > 0.0F);
    CHECK(emitter->position.z == doctest::Approx(4096.0F - 256.0F).epsilon(0.01));
    effects.advance(8.0F, {}, camera, around);
    CHECK(effects.alive().empty());
    emitter = emitter_of_kind(effects, 82);
    CHECK((emitter == nullptr || emitter->seconds_left <= 0.0F));

    SUBCASE("the other swarm has its own textures, and the kind that creeps two emitters aimed the way it goes") {
        EffectSystem others(table(), frames());
        REQUIRE(others.launch(EffectKind{32}, {}, {0.0F, 0.0F, 1.0F}));
        REQUIRE(others.launch(EffectKind{34}, {}, {1.0F, 0.0F, 0.0F}));
        others.advance(0.5F, {}, camera);
        REQUIRE(others.emitters().alive().size() == 3);
        CHECK(emitter_of_kind(others, 82)->textures == std::vector<std::uint16_t>{13, 14, 15});
        const auto* smoke = emitter_of_kind(others, 86);
        const auto* more_smoke = emitter_of_kind(others, 25);
        REQUIRE(smoke != nullptr);
        REQUIRE(more_smoke != nullptr);
        CHECK(smoke->textures == std::vector<std::uint16_t>{124, 109});
        CHECK(smoke->size == 10);
        CHECK(more_smoke->size == 50);
        CHECK(smoke->direction == Vec3{1.0F, 0.0F, 0.0F});
        CHECK(smoke->position == others.alive()[1].position);
    }
}

TEST_CASE("blood is two emitters that go with the creature, one spraying back for a moment, and is over with them") {
    EffectSystem effects(table(), frames());
    effects::Body body = standing;
    const Vec3 before_it = body.position + Vec3{0.0F, 800.0F, -212.0F};
    REQUIRE(effects.launch(EffectKind{112}, before_it + Vec3{0.0F, 0.0F, -500.0F}, before_it, {{}, creature}));
    effects.advance(step, {}, camera, around_a_creature(body));
    REQUIRE(effects.emitters().alive().size() == 2);
    const auto* spray = emitter_of_kind(effects, 11);
    const auto* drops = emitter_of_kind(effects, 47);
    REQUIRE(spray != nullptr);
    REQUIRE(drops != nullptr);
    CHECK(spray->textures == std::vector<std::uint16_t>{113});
    CHECK(drops->textures == std::vector<std::uint16_t>{113});
    // Back along the way it was launched, within a unit to each side, and nearly level.
    CHECK(spray->direction.z < 0.0F);
    CHECK(std::abs(spray->direction.y) < 0.2F);
    CHECK(spray->speed >= 768);
    CHECK(spray->speed < 1536);
    CHECK(spray->seconds_left >= 0.18F);
    CHECK(spray->seconds_left < 0.5F);
    CHECK(drops->speed == 100);

    body.position.x += 2000.0F;
    effects.advance(step, {}, camera, around_a_creature(body));
    CHECK(emitter_of_kind(effects, 11)->position.x == doctest::Approx(before_it.x + 2000.0F));
    CHECK(emitter_of_kind(effects, 47)->position.x == doctest::Approx(before_it.x + 2000.0F));

    // The other emitter of the invented table emits for a minute.
    effects.advance(30.0F, {}, camera, around_a_creature(body));
    CHECK(emitter_of_kind(effects, 11) == nullptr);
    CHECK(effects.alive().size() == 1);
    effects.advance(32.0F, {}, camera, around_a_creature(body));
    CHECK(effects.alive().empty());
}

TEST_CASE("one kind throws particles round from high up the creature it is from, for 3.5 seconds") {
    EffectSystem effects(table(), frames());
    const auto around = around_a_creature(standing);
    REQUIRE(effects.launch(EffectKind{133}, {}, {}, {creature, {}}));
    effects.advance(step, {}, camera, around);
    const auto* emitter = emitter_of_kind(effects, 54);
    REQUIRE(emitter != nullptr);
    CHECK(emitter->textures == std::vector<std::uint16_t>{108});
    CHECK(emitter->position == standing.position + Vec3{0.0F, 1440.0F, 0.0F});
    const Vec3 first = emitter->direction;
    CHECK(first.y == 0.0F);
    // A turn and a half a second.
    effects.advance(1.0F / 6.0F, {}, camera, around);
    CHECK(dot(emitter_of_kind(effects, 54)->direction, first) == doctest::Approx(0.0F).scale(1.0).epsilon(0.15));
    effects.advance(3.4F, {}, camera, around);
    CHECK(effects.alive().empty());
    emitter = emitter_of_kind(effects, 54);
    CHECK((emitter == nullptr || emitter->seconds_left <= 0.0F));
}
