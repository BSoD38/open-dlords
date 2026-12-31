#include "engine/simulation/spell_flights.h"

#include "engine/effects/effect_system.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/simulation.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

using namespace odl;
using effects::Body;
using effects::Guard;
using formats::Vec3;
using simulation::SpellFlights;

namespace {

constexpr std::uint32_t caster = 0;
constexpr std::uint32_t foe = 20;
constexpr std::uint32_t bystander = 21;
constexpr float step = 1.0F / 60.0F;
// Spells whose damage is counted by the second and of the whole breath.
constexpr std::uint16_t by_the_second = 83;
constexpr std::uint16_t whole_breath = 18;

// Creatures on level ground, and a wall across everything where z is `wall`.
struct World {
    std::map<std::uint32_t, Body> bodies;
    std::map<std::uint32_t, Guard> guards;
    std::map<std::uint32_t, std::uint32_t> foes;
    std::optional<float> wall;
    std::optional<Vec3> hand;

    static Body standing(const Vec3& feet, float heading = 0.0F) { return {feet, heading, 1600.0F, 512.0F}; }

    effects::Obstacle obstacle() const {
        return [this](const Vec3& from, const Vec3& to) -> std::optional<Vec3> {
            if (!wall || (from.z < *wall) == (to.z < *wall)) {
                return std::nullopt;
            }
            return from + (to - from) * ((*wall - from.z) / (to.z - from.z));
        };
    }

    effects::Surroundings around() const {
        effects::Surroundings around;
        around.body_of = [this](std::uint32_t creature) {
            const auto found = bodies.find(creature);
            return found != bodies.end() ? std::optional(found->second) : std::nullopt;
        };
        around.creatures = [this] {
            std::vector<std::pair<std::uint32_t, Body>> alive;
            for (const auto& each : bodies) {
                if (each.second.alive) {
                    alive.push_back(each);
                }
            }
            return alive;
        };
        around.creature_on = [this](const Vec3& from, const Vec3& to, float radius,
                                    std::optional<std::uint32_t> but) -> std::optional<effects::Met> {
            simulation::Obstacles obstacles;
            for (const auto& [number, body] : bodies) {
                if (body.alive) {
                    obstacles.set_creature(number, {body.radius, body.height}, body.position);
                }
            }
            const auto met =
                obstacles.meets_a_creature(from, to, radius, [&](std::uint32_t number) { return number == but; });
            return met ? std::optional(effects::Met{met->number, met->at}) : std::nullopt;
        };
        around.guard_of = [this](std::uint32_t creature, const Vec3&, float) {
            const auto found = guards.find(creature);
            return found != guards.end() ? found->second : Guard::None;
        };
        around.foe_of = [this](std::uint32_t creature) {
            const auto found = foes.find(creature);
            return found != foes.end() ? std::optional(found->second) : std::nullopt;
        };
        around.socket_of = [this](std::uint32_t, std::uint8_t) -> std::optional<std::array<float, 16>> {
            if (!hand) {
                return std::nullopt;
            }
            return std::array<float, 16>{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, hand->x, -hand->z, hand->y, 1};
        };
        return around;
    }
};

struct Record {
    std::vector<SpellFlights::Arrival> arrivals;
    std::vector<SpellFlights::Touch> touches;

    float share_of(std::uint32_t creature) const {
        float share = 0.0F;
        for (const auto& touch : touches) {
            share += touch.creature == creature ? touch.share : 0.0F;
        }
        return share;
    }
};

Record fly(SpellFlights& flights, const World& world, float seconds) {
    Record record;
    const auto steps = static_cast<int>(std::lround(seconds / step));
    for (int n = 0; n < steps; ++n) {
        flights.advance(step, world.obstacle(), world.around());
        for (const auto& arrival : flights.take_arrivals()) {
            record.arrivals.push_back(arrival);
        }
        for (const auto& touch : flights.take_touches()) {
            record.touches.push_back(touch);
        }
    }
    return record;
}

constexpr Vec3 chest{0.0F, 1200.0F, 0.0F};
constexpr Vec3 far_ahead{0.0F, 1200.0F, 20000.0F};

SpellFlights::Launch from_the_caster(std::uint8_t kind, std::uint16_t spell = by_the_second) {
    return {.kind = kind, .spell = spell, .caster = caster, .target = foe, .from = chest, .to = far_ahead};
}

World two_that_face_each_other(float apart) {
    World world;
    world.bodies[caster] = World::standing({});
    world.bodies[foe] = World::standing({0.0F, 0.0F, apart}, 512.0F);
    return world;
}

} // namespace

TEST_CASE("the missile of a spell passes its caster and arrives once, 256 units before the creature that it meets") {
    auto world = two_that_face_each_other(4096.0F);
    SpellFlights flights;
    const auto number = flights.launch(from_the_caster(111, 3));
    REQUIRE(number);
    CHECK(flights.take_launched().size() == 1);

    SUBCASE("on the creature") {
        const auto record = fly(flights, world, 2.0F);
        REQUIRE(record.arrivals.size() == 1);
        const auto& arrival = record.arrivals[0];
        CHECK(arrival.spell == 3);
        CHECK(arrival.caster == caster);
        CHECK(arrival.on == foe);
        CHECK(arrival.at.z == doctest::Approx(4096.0F - 512.0F - 256.0F));
        CHECK(record.touches.empty());
        REQUIRE(flights.flight(*number) != nullptr);
        CHECK(flights.flight(*number)->over);
        CHECK(flights.flight(*number)->effect.position == arrival.at);
        flights.drop_what_is_over();
        CHECK(flights.empty());
        CHECK(flights.flight(*number) == nullptr);
    }
    SUBCASE("another creature in its way stops it") {
        world.bodies[bystander] = World::standing({200.0F, 0.0F, 2048.0F});
        const auto record = fly(flights, world, 2.0F);
        REQUIRE(record.arrivals.size() == 1);
        CHECK(record.arrivals[0].on == bystander);
        CHECK(record.arrivals[0].launched_at == foe);
    }
    SUBCASE("a wall stops it, on nobody") {
        world.wall = 1000.0F;
        const auto record = fly(flights, world, 2.0F);
        REQUIRE(record.arrivals.size() == 1);
        CHECK_FALSE(record.arrivals[0].on);
        CHECK(record.arrivals[0].launched_at == foe);
        CHECK(record.arrivals[0].at.z == doctest::Approx(1000.0F));
    }
    SUBCASE("it passes the dead") {
        world.bodies[foe].alive = false;
        world.wall = 6000.0F;
        const auto record = fly(flights, world, 2.0F);
        REQUIRE(record.arrivals.size() == 1);
        CHECK_FALSE(record.arrivals[0].on);
        CHECK(record.arrivals[0].at.z == doctest::Approx(6000.0F));
    }
    SUBCASE("a guard sends it back, and it then counts as the spell of the one that guards") {
        world.guards[foe] = Guard::SendsBack;
        const auto record = fly(flights, world, 3.0F);
        REQUIRE(record.arrivals.size() == 1);
        CHECK(record.arrivals[0].on == caster);
        CHECK(record.arrivals[0].caster == foe);
        CHECK_FALSE(record.arrivals[0].at.z > 1024.0F);
    }
    SUBCASE("one that a guard has sent back into a wall is no longer meant for anybody") {
        world.guards[foe] = Guard::SendsBack;
        for (int n = 0; n < 120 && flights.flight(*number)->effect.bound.source == caster; ++n) {
            CHECK(fly(flights, world, step).arrivals.empty());
        }
        world.wall = 1500.0F;
        const auto record = fly(flights, world, 2.0F);
        REQUIRE(record.arrivals.size() == 1);
        CHECK(record.arrivals[0].caster == foe);
        CHECK_FALSE(record.arrivals[0].on);
        CHECK_FALSE(record.arrivals[0].launched_at);
    }
    SUBCASE("a guard that only stops things does not keep it from arriving") {
        world.guards[foe] = Guard::Stops;
        CHECK(fly(flights, world, 2.0F).arrivals.at(0).on == foe);
    }
}

TEST_CASE("an effect that does not fly gives its spell where it is, once, at the time of its kind") {
    const auto world = two_that_face_each_other(4096.0F);
    SpellFlights flights;
    struct Case {
        std::uint8_t kind;
        float after;
        Vec3 at;
    };
    const Vec3 at_the_foe{0.0F, 0.0F, 4096.0F};
    for (const auto& [kind, after, at] :
         {Case{27, 0.25F, chest}, Case{26, 0.25F, far_ahead}, Case{62, 1.0F, at_the_foe}, Case{96, 0.0F, far_ahead}}) {
        CAPTURE(kind);
        REQUIRE(flights.launch(from_the_caster(kind)));
        if (after > 0.0F) {
            CHECK(fly(flights, world, after - 0.05F).arrivals.empty());
        }
        const auto record = fly(flights, world, 4.0F);
        REQUIRE(record.arrivals.size() == 1);
        CHECK(record.arrivals[0].at == at);
        CHECK(record.arrivals[0].on == foe);
        CHECK(record.touches.empty());
        flights.drop_what_is_over();
        CHECK(flights.empty());
    }
}

TEST_CASE("a beam goes from the caster's hand to its foe, and damages whom it meets for every second of its 2.4") {
    auto world = two_that_face_each_other(4096.0F);
    SpellFlights flights;
    auto launch = from_the_caster(105);
    launch.socket = 0;
    const auto number = flights.launch(launch);
    REQUIRE(number);

    SUBCASE("the foe") {
        const auto record = fly(flights, world, 3.0F);
        CHECK(record.arrivals.empty());
        CHECK(static_cast<double>(record.touches.size()) == doctest::Approx(144).epsilon(0.01));
        CHECK(record.share_of(foe) == doctest::Approx(2.4F).epsilon(0.001));
        CHECK(flights.flight(*number)->over);
    }
    SUBCASE("it goes with the hand, and with the one that its caster fights now") {
        world.hand = Vec3{100.0F, 900.0F, 50.0F};
        fly(flights, world, 0.5F);
        CHECK(flights.flight(*number)->effect.position == *world.hand);
        world.bodies[bystander] = World::standing({4096.0F, 0.0F, 0.0F});
        world.foes[caster] = bystander;
        const auto record = fly(flights, world, 1.0F);
        CHECK(record.share_of(bystander) == doctest::Approx(1.0F));
        CHECK(record.share_of(foe) == 0.0F);
    }
    SUBCASE("a wall cuts it") {
        world.wall = 2000.0F;
        CHECK(fly(flights, world, 1.0F).touches.empty());
        CHECK(flights.flight(*number)->effect.end.z == doctest::Approx(2000.0F));
    }
    SUBCASE("lightning strikes after 350 ms, and its target behind a wall too") {
        flights.clear();
        REQUIRE(flights.launch(from_the_caster(137)));
        CHECK(fly(flights, world, 0.33F).touches.empty());
        world.wall = 2000.0F;
        CHECK(fly(flights, world, 3.0F).share_of(foe) == doctest::Approx(2.4F - 0.35F).epsilon(0.01));
    }
}

TEST_CASE("each sprite of a stream touches one creature, once, with its share of the damage") {
    auto world = two_that_face_each_other(2048.0F);
    SpellFlights flights;

    SUBCASE("the whole breath") {
        // Eighty sprites in two seconds, of which none misses a foe that wide this near.
        world.bodies[foe].radius = 2000.0F;
        REQUIRE(flights.launch(from_the_caster(124, whole_breath)));
        const auto record = fly(flights, world, 5.0F);
        CHECK(record.arrivals.empty());
        CHECK(static_cast<double>(record.touches.size()) == doctest::Approx(80).epsilon(0.03));
        CHECK(record.share_of(foe) == doctest::Approx(1.0F).epsilon(0.03));
        flights.drop_what_is_over();
        CHECK(flights.empty());
    }
    SUBCASE("damage by the second is that of a sixtieth of one") {
        REQUIRE(flights.launch(from_the_caster(69, 73)));
        const auto record = fly(flights, world, 5.0F);
        REQUIRE(!record.touches.empty());
        CHECK(record.touches.size() <= 100);
        for (const auto& touch : record.touches) {
            CHECK(touch.creature == foe);
            CHECK(touch.share == doctest::Approx(1.0F / 60.0F));
        }
    }
    SUBCASE("the dead are not touched, nor one that stops the sprites with its guard") {
        REQUIRE(flights.launch(from_the_caster(69, 73)));
        SUBCASE("dead") { world.bodies[foe].alive = false; }
        SUBCASE("on its guard") { world.guards[foe] = Guard::Stops; }
        CHECK(fly(flights, world, 5.0F).touches.empty());
    }
    SUBCASE("a guard sends the sprites back at the caster") {
        world.guards[foe] = Guard::SendsBack;
        REQUIRE(flights.launch(from_the_caster(69, 73)));
        const auto record = fly(flights, world, 6.0F);
        REQUIRE(!record.touches.empty());
        for (const auto& touch : record.touches) {
            CHECK(touch.creature == caster);
            CHECK(touch.caster == foe);
        }
    }
}

TEST_CASE("a cloud goes to its target and damages everybody in it but the caster, all the time that it lasts") {
    auto world = two_that_face_each_other(8192.0F);
    world.bodies[bystander] = World::standing({0.0F, 0.0F, 8192.0F + 2457.0F + 512.0F + 100.0F});
    SpellFlights flights;
    const auto number = flights.launch(from_the_caster(33, 38));
    REQUIRE(number);
    CHECK(fly(flights, world, 1.0F).touches.empty());
    fly(flights, world, 9.0F);
    CHECK(flights.flight(*number)->flow.cloud_at == Vec3{0.0F, 800.0F, 8192.0F});
    auto record = fly(flights, world, 2.0F);
    CHECK(record.share_of(foe) == doctest::Approx(2.0F));
    CHECK(record.share_of(bystander) == 0.0F);

    world.bodies[caster].position = {0.0F, 0.0F, 8192.0F};
    world.bodies[bystander].position.z -= 200.0F;
    record = fly(flights, world, 1.0F);
    CHECK(record.share_of(caster) == 0.0F);
    CHECK(record.share_of(bystander) == doctest::Approx(1.0F));
    CHECK(record.touches.back().distance == doctest::Approx(2357.0F));

    fly(flights, world, 11.0F);
    CHECK(flights.flight(*number)->over);
    CHECK(fly(flights, world, 1.0F).touches.empty());
}

TEST_CASE("the effects that go about give their spell to all within reach of them, from a moment after the launch") {
    struct Case {
        std::uint8_t kind;
        float reach;
        float after;
        float until;
    };
    // The swarm stops at its foe and stays there for what is left of its ten seconds.
    for (const auto& [kind, reach, after, until] :
         {Case{133, 5120.0F, 0.6F, 3.5F}, Case{32, 1024.0F, 0.25F, 10.0F}, Case{117, 3072.0F, 1.0F, 1.0F}}) {
        CAPTURE(kind);
        World world;
        world.bodies[caster] = World::standing({});
        world.bodies[foe] = World::standing({0.0F, 0.0F, 1500.0F});
        SpellFlights flights;
        REQUIRE(flights.launch(from_the_caster(kind, 19)));
        CHECK(fly(flights, world, after - 0.05F).touches.empty());
        const auto record = fly(flights, world, 14.0F);
        CHECK(record.arrivals.empty());
        CHECK(record.share_of(foe) == doctest::Approx(until - after).epsilon(0.03));
        for (const auto& touch : record.touches) {
            CHECK(touch.distance < reach);
        }
        flights.drop_what_is_over();
        CHECK(flights.empty());
    }
}

TEST_CASE("the whirlwind of the Steam Edition is half as fast again") {
    const World world;
    for (const bool steam_version : {false, true}) {
        SpellFlights flights(steam_version);
        const auto number = flights.launch(from_the_caster(34, 72));
        fly(flights, world, 2.0F);
        CHECK(flights.flight(*number)->effect.position.z == doctest::Approx(steam_version ? 3072.0F : 2048.0F));
    }
}

TEST_CASE("a simulation moves the flights that are launched in it, and shows an effect for each") {
    data::ActionTable actions;
    actions.actions.resize(data::ActionTable::max_actions);
    simulation::WorldFlags flags;
    simulation::Simulation simulation([](const Vec3&, const simulation::Obstacles&) { return 0.0F; }, {}, flags,
                                      nullptr);
    simulation.set_leader({30, {}, 0.0F, actions});
    level::Creature in_between;
    in_between.number = level::first_placed_creature + 1;
    in_between.position = {0.0F, 0.0F, 2500.0F};
    formats::MonsterRecord kind;
    kind.radius = 400;
    kind.height = 2000;
    SUBCASE("a bystander is in its way, and is passed") { kind.flags = formats::MonsterRecord::Bystander; }
    SUBCASE("a fighter is in its way") {}
    REQUIRE(simulation.add_creature(in_between, kind, std::nullopt, actions));
    auto launch = from_the_caster(111, 3);
    launch.caster = foe;
    launch.target = level::first_party_member;
    launch.from = {0.0F, 1000.0F, 5000.0F};
    launch.to = {0.0F, 1000.0F, 0.0F};
    const auto number = simulation.spell_flights().launch(launch);
    REQUIRE(number);
    double now = 0.0;
    std::vector<SpellFlights::Arrival> arrivals;
    for (int frame = 0; frame < 60 && arrivals.empty(); ++frame) {
        now += 1.0 / 60.0;
        simulation.update(step, now, std::nullopt);
        CHECK(simulation.effect_launches().size() == (frame == 0 ? 1 : 0));
        if (frame == 0) {
            CHECK(simulation.effect_launches()[0].kind == 111);
            CHECK(simulation.effect_launches()[0].source == foe);
            CHECK(simulation.effect_launches()[0].flight == number);
        }
        REQUIRE(simulation.surroundings().flight_of(*number) != nullptr);
        arrivals = simulation.spell_flights().take_arrivals();
    }
    REQUIRE(arrivals.size() == 1);
    CHECK(arrivals[0].on == (kind.flags != 0 ? level::first_party_member : in_between.number));
    simulation.update(step, now, std::nullopt);
    CHECK(simulation.spell_flights().empty());
}

TEST_CASE("the drawn effect of a spell goes where its flight goes and ends where that ends") {
    data::EffectTable table;
    table.textures.assign(138, "sparks/spark.al8");
    data::EmitterKind emitter;
    emitter.seconds = 60.0F;
    emitter.phase_seconds = {0.25F, 0.5F, 0.25F};
    emitter.textures = {1};
    table.emitters.assign(90, emitter);
    effects::EffectSystem drawn(table, std::vector<std::uint16_t>(138, 4));
    auto world = two_that_face_each_other(4096.0F);
    SpellFlights flights;
    auto around = world.around();
    around.flight_of = [&](std::uint32_t flight) { return flights.flight(flight); };
    // The drawn effects move in three slices for one of these.
    constexpr float frame = 1.0F / 20.0F;
    const auto pass = [&](float seconds) {
        for (float passed = 0.0F; passed < seconds - 0.001F; passed += frame) {
            flights.drop_what_is_over();
            flights.advance(frame, world.obstacle(), world.around());
            drawn.advance(frame, {}, {}, around);
        }
    };
    const auto show = [&](std::uint8_t kind) {
        const auto launch = from_the_caster(kind);
        const auto number = flights.launch(launch);
        REQUIRE(number);
        REQUIRE(drawn.launch(effects::EffectKind{kind}, launch.from, launch.to,
                             {.source = caster, .target = foe, .flight = number}));
        return *number;
    };

    SUBCASE("a missile that leaves a burst before the creature") {
        const auto number = show(97);
        pass(frame);
        REQUIRE(drawn.alive().size() == 1);
        CHECK(drawn.alive()[0].position == flights.flight(number)->effect.position);
        CHECK(drawn.alive()[0].position.z > 0.0F);
        pass(0.25F);
        CHECK(flights.empty());
        REQUIRE(drawn.alive().size() == 1);
        CHECK(drawn.alive()[0].kind == effects::LitKind::Burst);
        CHECK(drawn.alive()[0].position.z == doctest::Approx(4096.0F - 512.0F - 256.0F));
    }
    SUBCASE("an orb that is stopped, and stays for a moment") {
        world.wall = 1000.0F;
        show(117);
        pass(0.4F + frame);
        REQUIRE(drawn.alive().size() == 2);
        CHECK(drawn.alive()[0].kind == effects::LitKind::Flare);
        CHECK(drawn.alive()[1].stopped);
        CHECK(drawn.alive()[1].position.z == doctest::Approx(1000.0F));
        pass(0.5F);
        REQUIRE(drawn.alive().size() == 1);
        CHECK(drawn.alive()[0].kind == effects::LitKind::Flare);
    }
    SUBCASE("a beam that a creature cuts") {
        const auto number = show(88);
        pass(1.0F);
        REQUIRE(drawn.alive().size() == 1);
        CHECK(drawn.alive()[0].end == flights.flight(number)->effect.end);
        CHECK(drawn.alive()[0].end.z < 4096.0F - 512.0F);
        pass(2.0F);
        CHECK(drawn.alive().empty());
    }
    SUBCASE("a stream shows the sprites of its flight") {
        const auto number = show(69);
        pass(1.0F);
        std::vector<effects::Billboard> billboards;
        drawn.billboards(billboards, {});
        const auto& parts = flights.flight(number)->flow.parts;
        REQUIRE(!parts.empty());
        REQUIRE(billboards.size() == parts.size());
        for (std::size_t i = 0; i < parts.size(); ++i) {
            CHECK(billboards[i].centre == parts[i].position);
        }
        pass(5.0F);
        CHECK(flights.empty());
        CHECK(drawn.alive().empty());
    }
    SUBCASE("one whose flight is gone goes with it, and leaves nothing") {
        show(111);
        flights.clear();
        pass(frame);
        CHECK(drawn.alive().empty());
    }
}
