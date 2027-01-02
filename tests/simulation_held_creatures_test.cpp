#include "field.h"
#include "script_builder.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <utility>

using namespace odl;
using formats::Vec3;

namespace {

constexpr std::uint8_t talk = 0x48;
constexpr std::uint8_t delay = 0x21;
constexpr std::uint8_t set_bit = 0x69;
constexpr std::uint8_t go_to_position = 0x6E;

std::uint32_t add_npc(Field& field, const Vec3& feet, std::uint32_t number, const ScriptBuilder& script) {
    level::Creature creature;
    creature.body_type = 3;
    creature.position = feet;
    creature.number = number;
    formats::MonsterRecord kind;
    kind.speed = 64;
    kind.hit_points = {0, 0, 100};
    REQUIRE(field.simulation->add_creature(creature, kind, simulation::NpcScript(script.code, 0, 0), field.actions));
    return number;
}

// Somebody who talks with the player from the first update on.
ScriptBuilder talking_script() { return ScriptBuilder().then(talk, {1}).then(delay, {600000}); }

} // namespace

TEST_CASE("a held creature that comes at the player stands where it is, and goes on from there") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Field field(steam);
        field.add(start + Vec3{0.0F, 0.0F, 9000.0F}, first);
        field.live(1.0F);
        REQUIRE(field.target_of(first) == me);
        const auto stood_at = field.actor(first).creature.position;
        CHECK(field.from_player(first) < 9000.0F);
        REQUIRE(field.actor(first).life.walks());
        field.simulation->hold_creatures(true);
        field.live(10.0F);
        CHECK(!field.actor(first).life.walks());
        CHECK(field.actor(first).creature.position == stood_at);
        CHECK(field.target_of(first) == me);
        field.simulation->hold_creatures(false);
        field.live(frame);
        CHECK(field.actor(first).life.walks());
        CHECK(length(field.actor(first).creature.position - stood_at) < 200.0F);
        field.live(10.0F);
        CHECK(field.character.hit_points < 100000);
    }
}

TEST_CASE("the hit that is under way lands while the creatures are held, and no attack follows until they are not") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Field field(steam);
        field.add(start + Vec3{0.0F, 0.0F, 1000.0F}, first);
        // In the Collector's Edition it can miss.
        for (int tries = 0; tries < 20 && field.character.hit_points == 100000; ++tries) {
            field.simulation->hold_creatures(false);
            for (float left = 10.0F; left > 0.0F && !field.actor(first).life.strikes(); left -= frame) {
                field.live(frame);
            }
            REQUIRE(field.actor(first).life.strikes());
            REQUIRE(field.character.hit_points == 100000);
            field.simulation->hold_creatures(true);
            field.live(2.0F);
            CHECK(!field.actor(first).life.strikes());
        }
        const auto left = field.character.hit_points;
        CHECK(left < 100000);
        field.live(20.0F);
        CHECK(field.character.hit_points == left);
        field.simulation->hold_creatures(false);
        field.live(10.0F);
        CHECK(field.character.hit_points < left);
    }
}

TEST_CASE("a held creature notices nobody") {
    Field field;
    field.add(start + Vec3{0.0F, 0.0F, 3000.0F}, first, monster, {.speed = 0, .strike = 0});
    field.simulation->hold_creatures(true);
    field.live(5.0F);
    CHECK(!field.target_of(first));
    field.simulation->hold_creatures(false);
    field.live(1.0F);
    CHECK(field.target_of(first) == me);
}

TEST_CASE("a creature under the ground wakes and rises while it is held, and comes at the player afterwards") {
    Field field;
    level::Creature creature;
    creature.body_type = 1;
    creature.position = start + Vec3{0.0F, 0.0F, 3000.0F};
    creature.heading = 512.0F;
    creature.number = first;
    creature.hides = creature.dormant = creature.wakes_on_approach = true;
    formats::MonsterRecord kind;
    kind.speed = 64;
    kind.hit_points = {0, 0, 100};
    REQUIRE(field.simulation->add_creature(creature, kind, std::nullopt, field.actions));
    const auto& life = field.actor(first).life;
    REQUIRE(life.position().y < start.y);
    field.simulation->hold_creatures(true);
    field.live(10.0F);
    CHECK(!life.hidden());
    CHECK(life.position() == creature.position);
    CHECK(field.target_of(first) == me);
    field.simulation->hold_creatures(false);
    field.live(3.0F);
    CHECK(field.from_player(first) < 2900.0F);
}

TEST_CASE("in a conversation an NPC with bit 1 goes on while the creatures are held, and no other") {
    const auto sent_off = [] {
        return ScriptBuilder().then(go_to_position, {simulation::overworld_level, 480, 0, 520});
    };
    for (const bool in_conversation : {false, true}) {
        CAPTURE(in_conversation);
        Field field;
        const auto at = [](float x) { return start + Vec3{x, 0.0F, 60000.0F}; };
        auto keeps_going = ScriptBuilder().then(set_bit, {1, 1});
        keeps_going.code.push_back(sent_off().code.front());
        keeps_going.code.back().offset = 10;
        add_npc(field, at(0.0F), first, keeps_going);
        add_npc(field, at(9000.0F), second, sent_off());
        if (in_conversation) {
            add_npc(field, start + Vec3{1000.0F, 0.0F, 0.0F}, second + 1, talking_script());
            field.live(1.0F);
            REQUIRE(field.actor(second + 1).life.script()->talks());
        }
        const auto before = std::pair(field.actor(first).creature.position, field.actor(second).creature.position);
        field.simulation->hold_creatures(true);
        field.live(3.0F);
        CHECK((field.actor(first).creature.position != before.first) == in_conversation);
        CHECK(field.actor(second).creature.position == before.second);
        field.simulation->hold_creatures(false);
        field.live(3.0F);
        CHECK(field.actor(second).creature.position != before.second);
    }
}
