#include "script_builder.h"
#include "solid_level.h"

#include "engine/level/floor.h"
#include "engine/simulation/simulation.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <optional>

using namespace odl;
using formats::Vec3;
using level::Clearance;
using level::Door;

namespace {

constexpr float units = formats::world_units_per_level_unit;
constexpr float rest = level::rest_before_a_plane * units;
constexpr float frame = 1.0F / 30.0F;

const Planes ground = box({-4000, -64, -4000}, {4000, 0, 4000});

data::ActionTable no_actions() {
    data::ActionTable table;
    table.actions.resize(200);
    return table;
}

// A door 80 wide in an otherwise empty place.
struct Doorway {
    explicit Doorway(const Door& door, std::vector<Planes> solids)
        : bsp(solid_level({std::move(solids), {box({-10, 0, -40}, {10, 120, 40})}})),
          simulation(bsp, navigation, level::MovingDoors(bsp, {door}, 1.0F), 2, flags, nullptr) {}

    void add_creature(const Vec3& feet, std::uint32_t hit_points) {
        level::Creature creature;
        creature.position = feet;
        creature.object = 7;
        creature.dormant = true;
        formats::MonsterRecord kind;
        kind.hit_points.base = hit_points;
        REQUIRE(simulation.add_creature(creature, kind, std::nullopt, actions));
    }
    const simulation::Actor& creature() const { return simulation.actors().front(); }
    float door_at() const { return simulation.doors().placements()[1].translation.z; }
    void run(float seconds) {
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            now += frame;
            simulation.update(frame, now, std::nullopt);
        }
    }
    // Returns how many times the door reverses within `seconds`.
    int turns_in(float seconds) {
        int turns = 0;
        float direction = 0.0F;
        for (float left = seconds; left > frame / 2.0F; left -= frame) {
            const float before = door_at();
            run(frame);
            const float moved = door_at() - before;
            turns += direction * moved < 0.0F ? 1 : 0;
            direction = moved != 0.0F ? moved : direction;
        }
        return turns;
    }

    formats::LevelBsp bsp;
    formats::LevelNavigation navigation;
    simulation::WorldFlags flags;
    data::ActionTable actions = no_actions();
    simulation::Simulation simulation;
    double now = 0.0;
};

const Door slides{1, 0, Door::Kind::Sliding, 2, 200.0F, {}};
// The door shuts against the wall.
const std::vector<Planes> with_a_wall{ground, box({-400, 0, -120}, {400, 400, -30})};

} // namespace

TEST_CASE("a door that is blocked goes all the way back and comes again, or stays there") {
    const auto bsp = solid_level({{ground}, {}});
    constexpr float step = level::seconds_per_door_speed;
    for (const bool try_again : {true, false}) {
        level::MovingDoors doors(bsp, {slides}, 1.0F);
        doors.blocked_try_again = try_again;
        bool in_the_way = true;
        const auto ask = [&](const Door&, const std::vector<level::ModelPlacement>& next, const Vec3& by) {
            CHECK(by.z == next[1].translation.z - doors.placements()[1].translation.z);
            return in_the_way && next[1].translation.z < 150.0F ? Clearance::Blocked : Clearance::Free;
        };
        const auto run = [&](int steps) {
            for (int i = 0; i < steps; ++i) {
                doors.update(step, ask);
            }
            return doors.placements()[1].translation.z;
        };
        doors.open(false);
        CHECK(run(12) == 152.0F);
        CHECK(run(1 + 6) == 176.0F);
        CHECK(doors.moving());
        run(6);
        const float later = run(12);
        CHECK(later == (try_again ? 156.0F : 200.0F));
        CHECK(doors.moving() == try_again);
        CHECK(doors.are_open() != try_again);
        in_the_way = false;
        CHECK(run(200) == (try_again ? 0.0F : 200.0F));
        doors.open(false);
        CHECK(run(60) == 0.0F);
        CHECK(!doors.are_open());
    }
}

TEST_CASE("a door that gives up and is blocked on its way back too stops where it is") {
    const auto bsp = solid_level({{ground}, {}});
    level::MovingDoors doors(bsp, {slides}, 1.0F);
    doors.blocked_try_again = false;
    doors.open(false);
    int asked = 0;
    const auto between = [&](const Door&, const std::vector<level::ModelPlacement>& next, const Vec3&) {
        ++asked;
        const float at = next[1].translation.z;
        return at < 150.0F || at > 160.0F ? Clearance::Blocked : Clearance::Free;
    };
    doors.update(level::seconds_per_door_speed * 11.0F);
    for (int i = 0; i < 100; ++i) {
        doors.update(level::seconds_per_door_speed, between);
    }
    CHECK(!doors.moving());
    CHECK(doors.placements()[1].translation.z == 160.0F);
    CHECK(asked < 10);
}

TEST_CASE("a door pushes whoever it meets, if there is room") {
    Doorway doorway(slides, {ground});
    doorway.add_creature({0, rest, 60 * units}, 10);
    doorway.simulation.open_doors(false);
    doorway.run(4.0F);
    CHECK(doorway.door_at() == 0.0F);
    const float step_of_the_door = 4.0F / level::seconds_per_door_speed * frame * units;
    CHECK(doorway.creature().creature.position.z <= -40.0F * units);
    CHECK(doorway.creature().creature.position.z > -40.0F * units - step_of_the_door);
    CHECK(!doorway.creature().life.dead());
}

TEST_CASE("a door that is blocked again and again crushes a creature to death, unless it gives up") {
    for (const bool try_again : {true, false}) {
        Doorway doorway(slides, with_a_wall);
        doorway.simulation.set_blocked_doors_try_again(try_again);
        // A door takes 2 to 6 hit points at a time.
        doorway.add_creature({0, rest, 60 * units}, 7);
        doorway.simulation.open_doors(false);
        const int turns = doorway.turns_in(20.0F);
        CHECK(doorway.creature().life.dead() == try_again);
        CHECK(doorway.creature().life.gone() == try_again);
        CHECK(doorway.door_at() == (try_again ? 0.0F : 200.0F));
        CHECK(turns >= (try_again ? 2 : 1));
        CHECK(turns <= (try_again ? 6 : 1));
    }
}

TEST_CASE("a door that is blocked by the leader takes hit points from it, twice a second at most, and shuts once it is "
          "dead") {
    const data::ItemTable items;
    for (const bool heavy : {false, true}) {
        CAPTURE(heavy);
        Door door = slides;
        door.heavy = heavy;
        Doorway doorway(door, with_a_wall);
        data::Character character;
        character.hit_points = 40;
        doorway.simulation.set_combat_rules(rules::CombatRules(false), items);
        doorway.simulation.set_leader({30, {0, rest, 60 * units}, 0.0F, doorway.actions});
        doorway.simulation.leader()->character = &character;
        doorway.simulation.open_doors(false);
        double hurt_at = -1.0;
        int times = 0;
        for (int i = 0; i < 3000 && character.hit_points > 0; ++i) {
            const int before = character.hit_points;
            doorway.run(frame);
            if (const int lost = before - character.hit_points; lost > 0) {
                CHECK(doorway.now - hurt_at > 0.49);
                hurt_at = doorway.now;
                ++times;
                CHECK(lost <= (heavy ? 30 : 6));
                CHECK((lost >= (heavy ? 15 : 2) || character.hit_points == 0));
                CHECK(!doorway.simulation.effect_launches().empty());
            }
        }
        CHECK(doorway.simulation.leader()->dead());
        CHECK(times >= (heavy ? 2 : 7));
        doorway.run(10.0F);
        CHECK(doorway.door_at() == 0.0F);
    }
}

TEST_CASE("a heavy door kills at once, and nobody collides with who is dead") {
    Door heavy = slides;
    heavy.heavy = true;
    Doorway doorway(heavy, with_a_wall);
    doorway.add_creature({0, rest, 60 * units}, 15);
    doorway.simulation.open_doors(false);
    doorway.run(3.0F);
    CHECK(doorway.creature().life.dead());
    CHECK(!doorway.creature().life.gone());
    const auto feet = doorway.creature().creature.position;
    CHECK(doorway.simulation.obstacles().around(0, {300.0F, 1600.0F}, feet, 0.0F, 100.0F).empty());
    doorway.run(6.0F);
    CHECK(doorway.creature().life.gone());
    CHECK(!doorway.creature().is_seen());

    std::vector<Door> doors{slides, slides, slides, slides};
    doors[0].id = 35;
    doors[1].id = 36;
    doors[2].id = 41;
    doors[3].id = 42;
    level::mark_heavy(doors, 50, 2);
    CHECK(!doors[1].heavy);
    level::mark_heavy(doors, 50, 1);
    CHECK(!doors[0].heavy);
    CHECK(doors[1].heavy);
    CHECK(doors[2].heavy);
    CHECK(!doors[3].heavy);
}

TEST_CASE("a door pushes the leader too, who does what the player asked for once") {
    Doorway doorway(slides, {ground});
    doorway.simulation.set_leader({30, {0, rest, 0}, 960.0F, doorway.actions});
    const auto& leader = doorway.simulation.leader()->movement;
    simulation::Steering steering;
    steering.turn = 64.0F;
    steering.jumps = true;
    doorway.simulation.set_steering(steering);
    doorway.run(frame);
    CHECK(leader.in_the_air());
    doorway.run(1.0F);
    CHECK(leader.heading() == 0.0F);
    CHECK(leader.feet().z > 500.0F);
    CHECK(!leader.in_the_air());
    doorway.simulation.open_doors(false);
    doorway.run(4.0F);
    CHECK(doorway.door_at() == 0.0F);
    CHECK(leader.feet().z <= -40.0F * units);
}

TEST_CASE("a creature goes after the leader") {
    Doorway doorway(slides, {ground});
    level::Creature creature;
    creature.position = {3000, rest, 5000};
    formats::MonsterRecord kind;
    kind.speed = 64;
    REQUIRE(doorway.simulation.add_creature(creature, kind, std::nullopt, doorway.actions));
    doorway.simulation.set_leader({30, {3000, rest, 9000}, 0.0F, doorway.actions});
    doorway.run(3.0F);
    CHECK(doorway.creature().creature.position.z > 6000.0F);
}

TEST_CASE("a door hurts a creature twice a second at most and staggers it, unless its script forbids it") {
    namespace action = level::creature_action;
    auto actions = no_actions();
    actions.actions[action::stagger_medium].plays = {
        {data::ActionTable::PlaybackMode::Once, 40, 40, std::nullopt, 0.0F, 0.0F}};
    model::AnimationSet animations;
    animations.animations[40].duration = 0.3F;
    const auto bsp = solid_level({{ground}});
    const simulation::Obstacles obstacles;
    const simulation::Paths paths(bsp, {}, obstacles);
    simulation::WorldFlags flags;
    level::Creature creature;
    creature.position = {0, rest, 0};
    formats::MonsterRecord kind;
    // One crushing takes 2 to 6.
    kind.hit_points.base = 7;
    double now = 0.0;

    ScriptBuilder unhurt;
    unhurt.then(0x45, {1}).then(0x01, {1000});
    for (const bool can_be_hurt : {true, false}) {
        CAPTURE(can_be_hurt);
        simulation::Actor actor(creature, kind,
                                can_be_hurt ? std::nullopt
                                            : std::optional(simulation::CharacterScript(unhurt.code, 0, 0)),
                                actions);
        actor.start(animations, 0.0F, now);
        const auto live = [&](float seconds) {
            now += double{seconds};
            actor.update(seconds, now, paths, 1, flags, std::nullopt);
        };
        live(frame);
        for (int i = 0; i < 10; ++i) {
            actor.crush(false);
        }
        CHECK(!actor.life.dead());
        CHECK(actor.take_blood() == (can_be_hurt ? std::optional<std::uint8_t>(107) : std::nullopt));
        CHECK(!actor.take_blood());
        live(frame);
        CHECK((actor.playing() != nullptr) == can_be_hurt);
        for (int i = 0; i < 4; ++i) {
            live(0.6F);
            actor.crush(false);
        }
        CHECK(actor.life.dead() == can_be_hurt);
    }

    // A creature with many hit points does not stagger from a second crush that follows at once, as it takes too little
    // damage. Its kind shows nothing when it is hurt.
    kind.hit_points.base = 30000;
    kind.blood = 3;
    simulation::Actor giant(creature, kind, std::nullopt, actions);
    giant.start(animations, 0.0F, now);
    int staggers = 0;
    for (int i = 0; i < 8; ++i) {
        giant.crush(false);
        now += 0.6;
        giant.update(0.0F, now, paths, 1, flags, std::nullopt);
        staggers += giant.playing() != nullptr && giant.playing()->find(model::Playback::Role::Base) != nullptr &&
                    giant.playing()->find(model::Playback::Role::Base)->started == now;
        giant.update(0.6F, now, paths, 1, flags, std::nullopt);
    }
    CHECK(staggers == 1);
    CHECK(!giant.take_blood());
}

TEST_CASE("a door that rotates waits until nobody is in its way") {
    Door rotates{1, 0, Door::Kind::Rotating, 1, 256.0F, {0, 0, -40}};
    Doorway doorway(rotates, {ground});
    simulation::PartyMember leader(30, {0, rest, 0}, 0.0F, doorway.actions);
    doorway.simulation.set_leader(leader);
    const auto open = doorway.simulation.doors().placements()[1];
    doorway.simulation.open_doors(false);
    doorway.run(5.0F);
    const auto waits = doorway.simulation.doors().placements()[1];
    CHECK(waits != open);
    CHECK(waits != level::ModelPlacement{});
    for (int i = 0; i < 30; ++i) {
        doorway.run(frame);
        CHECK(doorway.simulation.doors().placements()[1] == waits);
    }
    CHECK(doorway.simulation.doors().moving());
    CHECK(std::hypot(doorway.simulation.leader()->movement.feet().x,
                     doorway.simulation.leader()->movement.feet().z) < 1.0F);
    simulation::Steering away;
    away.forward = true;
    doorway.simulation.set_steering(away);
    doorway.run(5.0F);
    CHECK(doorway.simulation.doors().placements()[1] == level::ModelPlacement{});
}

TEST_CASE("a lift carries whoever stands on it, up to the ceiling") {
    const Door lift{1, 0, Door::Kind::Sliding, 1, -120.0F, {}};
    for (const bool with_a_ceiling : {false, true}) {
        std::vector<Planes> solids{box({-4000, -64, 60}, {4000, 0, 4000})};
        if (with_a_ceiling) {
            solids.push_back(box({-400, 200, -400}, {400, 300, 400}));
        }
        Doorway doorway(lift, solids);
        doorway.simulation.set_leader({30, {0, rest, 0}, 0.0F, doorway.actions});
        const auto feet = [&] { return doorway.simulation.leader()->movement.feet(); };
        doorway.run(0.5F);
        CHECK(feet().y == doctest::Approx(rest));
        doorway.simulation.open_doors(false);
        float highest = 0.0F;
        for (int i = 0; i < 90; ++i) {
            doorway.run(frame);
            highest = std::max(highest, feet().y);
        }
        CHECK(highest == doctest::Approx((with_a_ceiling ? 97.0F : 120.0F) * units).epsilon(0.05));
        if (!with_a_ceiling) {
            CHECK(feet().y == doctest::Approx(120.0F * units + rest));
            doorway.simulation.open_doors(true);
            doorway.run(3.0F);
            CHECK(feet().y == doctest::Approx(rest).epsilon(0.01));
        }
    }
}

TEST_CASE("a creature that stands on a lift goes down with it") {
    const Door lift{1, 0, Door::Kind::Sliding, 1, 120.0F, {}};
    Doorway doorway(lift, {box({-4000, -64, 60}, {4000, 0, 4000})});
    doorway.add_creature({0, 240 * units + rest, 0}, 10);
    doorway.simulation.open_doors(false);
    doorway.run(3.0F);
    CHECK(doorway.creature().creature.position.y == doctest::Approx(120 * units + rest).epsilon(0.01));
    CHECK(!doorway.creature().life.dead());
}
