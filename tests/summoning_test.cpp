#include "field.h"
#include "script_builder.h"
#include "walled_level.h"

#include "engine/data/save.h"
#include "engine/rules/summoning.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <vector>

using namespace odl;
using formats::MonsterRecord;
using formats::Vec3;
using rules::Summoner;

namespace {

// Spells, and the monsters that they summon.
constexpr std::size_t rats = 6;
constexpr std::size_t haunt = 55;
constexpr std::size_t spirit = 99;
constexpr std::size_t snakes = 130;
constexpr std::uint16_t beast_monster = 729;

// The numbers that come in many tries, 0 for none.
std::set<int> numbers_of(bool steam, std::size_t spell, const Summoner& by) {
    std::minstd_rand random(3);
    std::set<int> numbers;
    for (int i = 0; i < 500; ++i) {
        const auto made = rules::summoning(steam, spell, by, random);
        numbers.insert(made ? made->count : 0);
    }
    return numbers;
}

rules::Summoning made_by(bool steam, std::size_t spell, const Summoner& by = {}) {
    std::minstd_rand random(3);
    const auto made = rules::summoning(steam, spell, by, random);
    REQUIRE(made);
    return *made;
}

} // namespace

TEST_CASE("the number of the summoned grows with the caster in the Collector's Edition alone") {
    CHECK(numbers_of(false, snakes, {}) == std::set{3, 4, 5});
    CHECK(numbers_of(false, snakes, {.above = 10}) == std::set{9, 10, 11});
    CHECK(numbers_of(false, snakes, {.above = 10, .factor = 2.0F}) == std::set{18, 20, 22});
    CHECK(numbers_of(false, snakes, {.above = -5}) == std::set{1, 2});
    CHECK(numbers_of(true, snakes, {.above = 10, .factor = 2.0F}) == std::set{3, 4, 5});
    // Below the level of a spell for one creature nobody comes.
    CHECK(numbers_of(false, beast, {.above = -1}) == std::set{0});
    CHECK(numbers_of(true, beast, {.above = -1}) == std::set{1});
    // A creature counts as no weaker than the spell.
    CHECK(numbers_of(false, beast, {.is_player = false, .above = -3}) == std::set{1});
    CHECK(numbers_of(false, 132, {}) == std::set{1, 2});
    CHECK(numbers_of(false, 132, {.body_type = 116}) == std::set{1});
}

TEST_CASE("a caster who has many summoned creatures gets one, and then none") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        CHECK(numbers_of(steam, snakes, {.own = 8}) == std::set{3, 4, 5});
        CHECK(numbers_of(steam, snakes, {.own = 9}) == std::set{1});
        CHECK(numbers_of(steam, snakes, {.own = 11}) == std::set{1});
        CHECK(numbers_of(steam, snakes, {.own = 12}) == std::set{0});
        CHECK(numbers_of(steam, snakes, {.of_players = 14}) == std::set{3, 4, 5});
        CHECK(numbers_of(steam, snakes, {.of_players = 15}) == std::set{1});
        CHECK(numbers_of(steam, snakes, {.of_players = 18}) == std::set{0});
    }
}

TEST_CASE("what is summoned stays and is loyal for longer with the caster, and is stronger in the Steam version") {
    const Summoner strong{.above = 2, .factor = 1.5F};
    CHECK(made_by(false, haunt) == rules::Summoning{730, 1, 360.0F, 300.0F, 0});
    CHECK(made_by(false, haunt, strong) == rules::Summoning{730, 1, 720.0F, 675.0F, 0});
    CHECK(made_by(false, haunt, {.is_player = false, .above = 4}) == rules::Summoning{730, 1, 360.0F, std::nullopt, 0});
    CHECK(made_by(true, haunt) == rules::Summoning{730, 1, 180.0F, std::nullopt, 0});
    CHECK(made_by(true, haunt, strong) == rules::Summoning{730, 1, 288.0F, std::nullopt, 3});
    CHECK(made_by(true, haunt, {.is_player = false, .above = 4}) == rules::Summoning{730, 1, 180.0F, std::nullopt, 2});
    CHECK(made_by(false, spirit).seconds == 300.0F);
    CHECK(made_by(true, spirit).seconds == 60.0F);
    CHECK(made_by(true, 102) == rules::Summoning{802, 1, 60.0F, std::nullopt, 0});
    CHECK(numbers_of(false, 102, {}) == std::set{0});
    CHECK(numbers_of(false, 2, {}) == std::set{0});
}

TEST_CASE("one escape in ten succeeds, and a possession is likelier for a weaker creature") {
    std::minstd_rand random(5);
    int free = 0;
    for (int i = 0; i < 10000; ++i) {
        free += rules::breaks_free(random) ? 1 : 0;
    }
    CHECK(free > 850);
    CHECK(free < 1150);
    CHECK(rules::chance_to_possess(10, 10) == 85);
    CHECK(rules::chance_to_possess(10, 20) == 35);
}

TEST_CASE("three summoned creatures make the player of an encounter one larger in the Collector's Edition") {
    const auto max_summoned = [](bool steam, int summoned) {
        const rules::Encounters encounters(steam);
        std::minstd_rand random(5);
        int limit = 0;
        for (int i = 0; i < 500; ++i) {
            limit = std::max(limit, encounters.plan(0, {1, 1, 0, summoned}, {}, true, 4, random).limit);
        }
        return limit;
    };
    CHECK(max_summoned(false, 2) == 4);
    CHECK(max_summoned(false, 3) == 5);
    CHECK(max_summoned(false, 6) == 6);
    CHECK(max_summoned(true, 6) == 4);
}

TEST_CASE("a spell puts what it summons ahead of its caster, at the most a group of its kind, with an effect at each") {
    Field field;
    CHECK(field.simulation->summon(me, 2, 0) == 0);
    REQUIRE(field.simulation->summon(me, snakes, 10) == 4);
    const auto spawns = field.simulation->take_spawns();
    REQUIRE(spawns.size() == 4);
    // The first free turn is 64 units of angle to the side, half the height of the caster and 1,536 units away. The
    // caster stands in the way of the second and the third place, so the last comes in the next row.
    constexpr std::array<std::pair<float, float>, 4> places{{{-2, -2}, {1, -2}, {2, -2}, {-2, -1}}};
    const float away = 1536.0F + field.simulation->player()->movement.body().height / 2.0F;
    const Vec3 spot = start + simulation::direction_of(64.0F) * away;
    constexpr float cell = 1280.0F;
    for (std::size_t i = 0; i < spawns.size(); ++i) {
        CHECK(spawns[i].monster == 540);
        CHECK(spawns[i].angles.y == 0.0F);
        CHECK(spawns[i].position.x == doctest::Approx(spot.x + places[i].first * cell));
        CHECK(spawns[i].position.z == doctest::Approx(spot.z + places[i].second * cell));
    }
    field.live(frame);
    const auto effects = field.simulation->effect_launches();
    REQUIRE(effects.size() == 4);
    CHECK(effects[0].kind == 65);
    CHECK(effects[0].from == spawns[0].position);
    const auto heard = field.simulation->take_sounds();
    REQUIRE(heard.size() == 1);
    CHECK(heard[0].number == 66);
    CHECK(heard[0].from == spawns[0].position);

    Field at_sea(false, [](const Vec3&) { return true; });
    CHECK(at_sea.simulation->summon(me, snakes, 10) == 0);
    Field kept_out;
    kept_out.places.empty_boxes = {{0, std::nullopt, {480.0F, -9.0F, 480.0F}, {500.0F, 9.0F, 500.0F}}};
    CHECK(kept_out.simulation->summon(me, snakes, 10) == 0);
}

TEST_CASE("no more than seventeen summoned creatures are there at a time") {
    Field field(true);
    field.add(start + Vec3{20000.0F, 0.0F, 0.0F}, first);
    int all = 0;
    for (int i = 0; i < 9; ++i) {
        // Each caster has its own number of them, but the last place is one for all.
        all += field.simulation->summon(i % 2 == 0 ? me : first, snakes, 0);
    }
    CHECK(all == 17);
    CHECK(field.simulation->take_spawns().size() == 17);
}

TEST_CASE("a summoned creature and a monster go for each other, and the player is let alone") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Field field(steam);
        const auto foe = field.add(start + Vec3{0.0F, 0.0F, 9000.0F}, first, monster, {.hit_points = 300});
        const auto ally = field.summon_one();
        CHECK(field.actor(ally).life.behaviour().ally);
        CHECK(field.actor(ally).life.behaviour().follows == me);
        // It is held for a second where it comes.
        const auto at = field.actor(ally).creature.position;
        field.live(0.9F);
        CHECK(field.actor(ally).creature.position == at);
        CHECK(!field.target_of(ally));

        field.live(1.0F);
        CHECK(field.target_of(ally) == foe);
        CHECK(field.target_of(foe) == ally);
        field.send_the_player_away();
        const auto of_the_ally = field.hit_points_of(ally);
        const auto of_the_foe = field.hit_points_of(foe);
        bool ally_struck = false;
        bool foe_struck = false;
        for (int i = 0; i < 60 * 30 && !field.actor(foe).life.dead(); ++i) {
            field.live(frame);
            CHECK(field.target_of(ally) != me);
            ally_struck = ally_struck || field.hit_points_of(ally) < of_the_ally;
            foe_struck = foe_struck || field.hit_points_of(foe) < of_the_foe;
            if (foe_struck && !field.actor(foe).life.dead()) {
                CHECK(field.target_of(ally) == foe);
                CHECK(field.target_of(foe) == ally);
            }
        }
        CHECK(ally_struck);
        CHECK(field.actor(foe).life.dead());
        CHECK(field.character.hit_points == 100000);
        // Nobody is paid for what no player has hurt.
        CHECK(field.character.experience == 0);
        field.live(frame);
        CHECK(!field.target_of(ally));
    }
}

TEST_CASE("a monster goes for the player when that is nearer than a summoned creature") {
    Field field;
    const auto ally = field.summon_one(beast, {.body_type = 2, .speed = 0});
    field.actor(ally).life.set_position(start + Vec3{0.0F, 0.0F, 2000.0F});
    const auto foe = field.add(start - Vec3{0.0F, 0.0F, 5000.0F}, first, monster, {.speed = 0}, 0.0F);
    field.live(2.0F);
    CHECK(field.target_of(foe) == me);
    // It does not see as far behind itself.
    CHECK(!field.target_of(ally));
    // Another has to be 256 units nearer than its target.
    const auto players = field.from_the_player(foe);
    const auto beside = [&](float nearer) {
        field.actor(ally).life.set_position(field.actor(foe).creature.position +
                                            simulation::direction_of(100.0F) * (players - nearer));
        field.live(0.5F);
        return field.target_of(foe);
    };
    CHECK(beside(200.0F) == me);
    CHECK(beside(320.0F) == ally);
    CHECK(beside(-100.0F) == ally);
    CHECK(beside(-320.0F) == me);
}

TEST_CASE("a summoned creature has a wider view than a monster") {
    Field field;
    const auto ally = field.summon_one(beast, {.body_type = 2, .speed = 0});
    field.actor(ally).life.set_position(start);
    field.send_the_player_away();
    field.add(start + simulation::direction_of(350.0F) * 8000.0F, first, monster, {.speed = 0}, 350.0F);
    field.add(start + simulation::direction_of(440.0F) * 7000.0F, second, monster, {.speed = 0}, 440.0F);
    for (int i = 0; i < 60 && !field.target_of(ally); ++i) {
        field.live(frame);
    }
    CHECK(field.target_of(ally) == first);
}

TEST_CASE("a summoned creature spares bystanders and those of its own side, and the player does not mind it") {
    Field field;
    const auto one = field.summon_one();
    const auto other = field.summon_one(haunt, {.body_type = 3});
    const auto bystander = field.add(start + Vec3{0.0F, 0.0F, 6000.0F}, first, monster,
                                     {.flags = MonsterRecord::Bystander, .speed = 0});
    field.live(5.0F);
    CHECK(!field.target_of(one));
    CHECK(!field.target_of(other));
    CHECK(field.simulation->player()->as_a_target().foe == bystander);
    field.actor(bystander).life.leave();
    field.live(1.0F);
    CHECK(!field.simulation->player()->as_a_target().foe);
}

TEST_CASE("a summoned creature without a target goes after its owner, and the Blessed Spirit fights nobody") {
    Field field;
    const auto ally = field.summon_one();
    const auto healer = field.summon_one(spirit, {.body_type = 3});
    field.live(1.5F);
    auto& player = field.simulation->player()->movement;
    player.set_position(start + Vec3{0.0F, 0.0F, 20000.0F});
    field.live(3.0F);
    CHECK(field.from_the_player(ally) > 6000.0F);
    field.live(20.0F);
    CHECK(field.from_the_player(ally) < 3000.0F);
    CHECK(field.from_the_player(healer) < 3000.0F);
    // Beside its owner it stands still.
    const auto at = field.actor(ally).creature.position;
    field.live(5.0F);
    CHECK(field.actor(ally).creature.position == at);

    const auto foe = field.add(player.feet() + Vec3{0.0F, 0.0F, 5000.0F}, first, monster, {.speed = 0});
    field.live(2.0F);
    CHECK(field.target_of(ally) == foe);
    CHECK(!field.target_of(healer));
}

TEST_CASE("a summoned creature leaves when its time is over, and a saved game keeps that time and its side") {
    Field field(true);
    const auto ally = field.summon_one(spirit);
    // Far from the player it stays, unlike the monster of an encounter.
    field.live(30.0F);
    field.simulation->player()->movement.set_position(start + Vec3{0.0F, 0.0F, 200000.0F});
    field.live(1.0F);
    CHECK(!field.actor(ally).life.gone());

    auto state = field.simulation->state();
    REQUIRE(state.spawned.size() == 1);
    REQUIRE(state.spawned[0].summoned);
    CHECK(state.spawned[0].summoned->owner == me);
    CHECK(state.spawned[0].summoned->seconds_left == doctest::Approx(29.0F).epsilon(0.01));
    data::Save save;
    save.segments = {{}};
    save.segments[0].levels = {state};
    const auto json = save.serialize();
    const auto read = data::Save::parse(std::as_bytes(std::span(json)));
    REQUIRE(read.segments[0].levels[0].spawned == state.spawned);

    Field again(true);
    again.simulation->resume(read.segments[0].levels[0]);
    REQUIRE(again.bring() == std::vector{ally});
    CHECK(again.actor(ally).life.behaviour().ally);
    CHECK(again.actor(ally).life.behaviour().follows == me);
    again.live(28.0F);
    CHECK(!again.actor(ally).life.gone());
    again.live(2.0F);
    CHECK(again.actor(ally).life.gone());
    CHECK(!again.actor(ally).is_seen());
    CHECK(again.simulation->state().spawned.empty());
    CHECK(again.simulation->summoned(again.actor(ally)) == nullptr);
}

TEST_CASE("a summoned creature that is killed is gone at once, and the player is not paid for it") {
    Field field;
    const auto ally = field.summon_one(beast, {.body_type = 2, .hit_points = 1});
    const auto as_a_player = rules::Fighter{.is_player = true, .strike = 1000};
    while (!field.actor(ally).life.dead()) {
        field.actor(ally).be_struck(rules::CombatRules(false), as_a_player, {{0, 0, 5}}, field.actor(ally).fighter());
    }
    field.live(2.0F * frame);
    CHECK(field.actor(ally).life.gone());
    CHECK(field.character.experience == 0);
}

TEST_CASE("the death of a quest's monster settles the quest and has its event spawn another, unless it was summoned") {
    constexpr std::uint16_t boar_bone = 648;
    constexpr std::int32_t made = 71;
    const auto kill = [](Field& field, std::uint32_t number) {
        const auto as_a_creature = rules::Fighter{.strike = 1000};
        while (!field.actor(number).life.dead()) {
            field.actor(number).be_struck(rules::CombatRules(false), as_a_creature, {{0, 0, 5}},
                                          field.actor(number).fighter());
        }
        field.live(2.0F * frame);
    };
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Field field(steam);
        auto& quests = field.character.quests;
        quests[25] = 1;
        quests[32] = 1;
        quests[85] = 3;
        field.flags.set(0, made, 1);

        REQUIRE(field.simulation->summon(me, beast, 0) == 1);
        const auto spawn = field.simulation->take_spawns().front();
        kill(field, field.add(spawn.position, spawn.number, boar_bone, {.body_type = 2, .hit_points = 1}));
        CHECK(quests[25] == 1);
        CHECK(field.flags.get(0, made) == 1);

        kill(field, field.add(start + Vec3{0.0F, 0.0F, 9000.0F}, first, boar_bone, {.hit_points = 1}));
        CHECK(quests[25] == (steam ? 1 : 2));
        CHECK(quests[32] == (steam ? 2 : 1));
        // One that is not under way stays as it is.
        CHECK(quests[85] == 3);
        CHECK(field.flags.get(0, made) == 0);
    }
}

TEST_CASE("the player is paid for a monster that it has hurt, whoever kills it") {
    Field field;
    const auto foe = field.add(start + Vec3{0.0F, 0.0F, 6000.0F}, first, monster, {.hit_points = 60});
    const auto ally = field.summon_one();
    const auto as_a_player = rules::Fighter{.is_player = true, .strike = 1000};
    const auto before = field.hit_points_of(foe);
    while (field.hit_points_of(foe) == before) {
        field.actor(foe).be_struck(rules::CombatRules(false), as_a_player, {{0, 0, 1}}, field.actor(foe).fighter());
    }
    for (int i = 0; i < 60 * 30 && !field.actor(foe).life.dead(); ++i) {
        field.live(frame);
    }
    REQUIRE(field.actor(foe).life.dead());
    CHECK(!field.actor(ally).life.dead());
    field.live(frame);
    CHECK(field.character.experience > 0);
    const auto paid = field.character.experience;
    field.live(1.0F);
    CHECK(field.character.experience == paid);
}

TEST_CASE("a creature that is no longer loyal breaks free some time after, and goes for the player until it leaves") {
    Field field;
    const auto ally = field.summon_one(haunt);
    field.live(2.0F);
    auto state = field.simulation->state();
    REQUIRE(state.spawned[0].summoned->loyal_for);
    state.spawned[0].summoned->loyal_for = 1.0F;
    state.spawned[0].summoned->seconds_left = 3000.0F;

    Field again;
    again.simulation->resume(state);
    again.bring();
    again.live(0.5F);
    CHECK(!again.target_of(ally));
    const auto owner = [&] {
        const auto* summoned = again.simulation->summoned(again.actor(ally));
        REQUIRE(summoned != nullptr);
        return summoned->owner;
    };
    int tries = 0;
    for (; owner() && tries < 200; ++tries) {
        again.live(10.0F);
    }
    CHECK(tries < 200);
    CHECK(!owner());
    CHECK(!again.actor(ally).life.behaviour().ally);
    CHECK(!again.actor(ally).life.behaviour().follows);
    again.live(1.0F);
    CHECK(again.target_of(ally) == me);
    CHECK(again.simulation->state().spawned[0].summoned->owner == std::nullopt);
}

TEST_CASE("what a monster summons has no side, goes for the player, and is for a time only") {
    Field field;
    const auto caster = field.add(start + Vec3{0.0F, 0.0F, 9000.0F}, first, monster, {.speed = 0});
    REQUIRE(field.simulation->summon(caster, beast, 5) == 1);
    const auto spawned = field.bring().front();
    // It faces as its caster does.
    CHECK(field.actor(spawned).creature.heading == 512.0F);
    CHECK(field.actor(spawned).creature.kind == beast_monster);
    field.live(3.0F);
    CHECK(!field.actor(spawned).life.behaviour().ally);
    CHECK(!field.actor(spawned).life.behaviour().follows);
    CHECK(field.target_of(spawned) == me);
    CHECK(field.target_of(caster) == me);
    CHECK(field.simulation->summoned(field.actor(spawned))->owner == caster);
    CHECK(field.simulation->summon(second, beast, 5) == 0);
}

TEST_CASE("a charmed creature goes for nobody, one that is hated is gone for, and an insane one turns on the others") {
    const auto beside_the_player = start + Vec3{0.0F, 0.0F, 6000.0F};
    const auto beside_the_first = beside_the_player + Vec3{1500.0F, 0.0F, 0.0F};
    // Whether the first creature has had `whom` as its target within some seconds.
    const auto goes_for = [&](const simulation::Disposition& of_the_first,
                              const simulation::Disposition& of_the_second, std::uint32_t whom) {
        Field field;
        field.add(beside_the_player, first, monster, {.speed = 0}, 256.0F);
        field.add(beside_the_first, second, monster, {.body_type = 2, .speed = 0}, 768.0F);
        field.actor(first).life.set_disposition(of_the_first);
        field.actor(second).life.set_disposition(of_the_second);
        for (int i = 0; i < 150; ++i) {
            field.live(frame);
            if (field.target_of(first) == whom) {
                return true;
            }
        }
        return false;
    };
    CHECK(goes_for({}, {}, me));
    CHECK(!goes_for({}, {}, second));
    CHECK(goes_for({.insane = true}, {}, second));
    CHECK(goes_for({}, {.hated = true}, second));
    CHECK(!goes_for({.charmed = true}, {.hated = true}, second));

    Field field;
    field.add(beside_the_player, first);
    field.live(1.0F);
    CHECK(field.target_of(first) == me);
    field.actor(first).life.set_disposition({.charmed = true});
    field.live(5.0F);
    CHECK(!field.target_of(first));
    CHECK(field.character.hit_points == 100000);
    field.actor(first).life.set_disposition({});
    field.live(1.0F);
    CHECK(field.target_of(first) == me);
}

TEST_CASE("two monsters without a side let each other alone, and one that a script has set on another strikes it") {
    Field field;
    field.add(start + Vec3{0.0F, 0.0F, 6000.0F}, first, monster, {}, 256.0F);
    field.add(start + Vec3{1500.0F, 0.0F, 6000.0F}, second, monster, {.body_type = 2}, 768.0F);
    field.send_the_player_away();
    field.actor(first).life.set_target(second);
    const auto before = field.hit_points_of(second);
    field.live(10.0F);
    CHECK(field.hit_points_of(second) < before);
    CHECK(field.target_of(second) == first);
    CHECK(field.hit_points_of(first) < before);

    Field peaceful;
    peaceful.add(start + Vec3{0.0F, 0.0F, 1500.0F}, first, monster, {.speed = 0});
    peaceful.add(start + Vec3{0.0F, 0.0F, 2600.0F}, second, monster, {.body_type = 2, .speed = 0});
    peaceful.live(10.0F);
    CHECK(peaceful.character.hit_points < 100000);
    CHECK(peaceful.hit_points_of(first) == before);
    CHECK(peaceful.hit_points_of(second) == before);
}

TEST_CASE("the arrow of a summoned creature hurts a player in its way in the Collector's Edition alone") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Field field(steam);
        const auto archer = field.summon_one(beast, {.body_type = 2, .speed = 0, .bow = Field::bow});
        const auto from = field.actor(archer).creature.position;
        const Vec3 aside = from + Vec3{-6000.0F, 0.0F, 0.0F};
        auto& player = field.simulation->player()->movement;
        player.set_position(aside);
        const auto foe = field.add(from + Vec3{0.0F, 0.0F, 9000.0F}, first, monster, {.hit_points = 30000, .speed = 0});
        const auto before = field.hit_points_of(foe);
        field.live(20.0F);
        CHECK(field.target_of(archer) == foe);
        CHECK(field.hit_points_of(foe) < before);
        CHECK(field.target_of(foe) == archer);
        for (int i = 0; i < 60 * 30; ++i) {
            player.set_position(field.simulation->missiles().empty() ? aside : from + Vec3{0.0F, 0.0F, 4000.0F});
            field.live(frame);
        }
        CHECK((field.character.hit_points < 100000) == !steam);
    }
}

TEST_CASE("the sweep of a creature meets each of those beside it") {
    constexpr std::size_t lashing = 43;
    const auto bsp = walled_level();
    const auto waypoints = round_the_wall();
    const simulation::Paths paths(bsp, waypoints);
    level::Creature made;
    made.position = {-16000.0F, 1.0F, 4800.0F};
    made.heading = 256.0F;
    made.reach = 1536.0F;
    made.number = first;
    MonsterRecord kind;
    simulation::ActingCreature creature(made, kind, 300.0F);
    creature.set_melee_attack({{.body_type = lashing}, 4.0F});
    creature.set_target(second);
    const auto beside = [&](float x, float z) { return made.position + Vec3{x, 0.0F, z}; };
    constexpr float height = 1648.0F;
    const std::vector<simulation::Fellow> others{
        {first, 0, made.position, height, 10, true, true},
        {second, 0, beside(1200.0F, 0.0F), height, 10, true, true},
        {second + 1, 0, beside(1000.0F, 700.0F), height, 10, true, true},
        {second + 2, 0, beside(1000.0F, -700.0F), height, 0, false, true},
        {second + 3, 0, beside(9000.0F, 0.0F), height, 10, true, true},
    };
    const simulation::Target target{.feet = others[1].feet, .body = {300.0F, height}, .number = second};
    const auto player = simulation::target_at(beside(1000.0F, 600.0F));
    std::minstd_rand random;
    simulation::WorldFlags flags;
    std::map<std::uint32_t, int> met;
    for (int i = 0; i < 120 * 30; ++i) {
        creature.update(frame, {paths, 1, flags, random, target, others, player});
        while (const auto landing = creature.take_hit()) {
            met[landing->on] += landing->sweeps ? 1 : 0;
        }
    }
    CHECK(met[second] > 5);
    CHECK(met[second + 1] > 5);
    CHECK(met[me] > 5);
    CHECK(met[second + 2] == 0);
    CHECK(met[second + 3] == 0);
    CHECK(met[first] == 0);
}

TEST_CASE("a creature that a spell has summoned never steals") {
    const auto gold_left_by = [](bool summoned) {
        const Fighting how{.body_type = 2, .speed = 0, .steal = 100};
        const auto before_the_player = start + Vec3{0.0F, 0.0F, 1500.0F};
        Field field;
        field.character.gold = 500;
        if (summoned) {
            const auto thief = field.summon_one(beast, how);
            field.live(1.5F);
            field.actor(thief).life.side_with_player(false);
            field.actor(thief).life.set_position(before_the_player);
        } else {
            field.add(before_the_player, first, monster, how);
        }
        field.live(20.0F);
        CHECK((field.character.hit_points < 100000) == summoned);
        return field.character.gold;
    };
    CHECK(gold_left_by(false) < 500);
    CHECK(gold_left_by(true) == 500);
}

TEST_CASE("an NPC goes for the creature that its script has it target, and not for the player") {
    constexpr std::uint8_t attacks = 0x14;
    constexpr std::uint8_t finds_a_target = 0x2C;
    constexpr std::uint16_t prey_kind = 7;
    Field field;
    const auto prey = field.add(start + Vec3{3000.0F, 0.0F, 7000.0F}, second, prey_kind,
                                {.body_type = 2, .speed = 0, .strike = 0});
    level::Creature creature;
    creature.body_type = 1;
    creature.position = start + Vec3{0.0F, 0.0F, 7000.0F};
    creature.heading = 512.0F;
    creature.number = first;
    creature.weapon = Field::club;
    creature.reach = 1536.0F;
    MonsterRecord kind;
    kind.speed = 64;
    kind.attack = 200;
    kind.hit_points = {0, 0, 1000};
    kind.chances.strike = 100;
    const auto script = ScriptBuilder().then(attacks).then(finds_a_target, {prey_kind, 20});
    REQUIRE(field.simulation->add_creature(creature, kind, simulation::NpcScript(script.code, 0, 0), field.actions,
                                           &field.items.item(Field::club)));
    field.live(20.0F);
    CHECK(field.target_of(first) == prey);
    CHECK(field.hit_points_of(prey) < 1000);
    CHECK(field.character.hit_points == 100000);
}
