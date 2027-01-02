#include "field.h"
#include "flagged_events.h"

#include "engine/data/scene_rules.h"
#include "engine/data/spell_table.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

using namespace odl;
using data::Condition;
using data::Status;
using formats::EventScripts;
using formats::Vec3;

namespace {

constexpr std::int32_t segment = 0;
constexpr std::int32_t shadow_ruins = 45;
constexpr std::int32_t overworld = formats::SceneBounds::terrain;
constexpr std::int32_t on_x = 500000;

// Rows 0 to 2 of either table: those of `data::PoolKind` and `data::FireKind` in order, so that a row is a kind.
data::SceneRules hazards() {
    data::SceneRules rules;
    const auto row = [](std::uint8_t kind, std::uint8_t level, std::uint32_t interval, std::uint32_t damage) {
        return data::Hazard{kind, level, interval, {0, 0, damage}};
    };
    rules.pools = {row(data::PoolHeals, 0, 5000, 0), row(data::PoolHurts, 0, 3000, 8), row(data::PoolPoisons, 15, 2000, 8)};
    rules.fires = {row(data::FireBurns, 0, 500, 40), row(data::FireHeals, 0, 500, 3),
                   row(data::UnlimitedFireRange, 0, 500, 40), row(data::FirePoisons, 15, 250, 8),
                   row(data::FireKills, 0, 250, 0)};
    return rules;
}

// A field whose events do what `logic` says.
struct Haunted {
    data::SceneRules rules = hazards();
    data::SpellTable spells;
    simulation::WorldFlags flags;
    FlaggedEvents logic;
    std::optional<simulation::SceneEvents> events;
    std::optional<Field> field;

    void begin(std::int32_t in_segment = segment, bool steam = false) {
        events.emplace(in_segment, logic.tables, logic.scripts, flags);
        field.emplace(steam, std::function<bool(const Vec3&)>{}, &*events);
        field->simulation->set_spell_rules(spells, field->character_rules);
        field->simulation->set_scene_rules(rules);
        resist(0);
    }
    void resist(std::uint8_t percent) {
        for (auto& race : field->character_rules.races) {
            race.resistances.fill(percent);
        }
    }
    void set(std::int32_t flag) {
        flags.set(events->segment(), flag, 1);
        field->live(frame);
    }
    std::int32_t lost() const { return 100000 - field->character.hit_points; }
    // How many sounds with this number there were since the last call.
    std::ptrdiff_t times_heard(std::int32_t number) {
        using SoundStart = simulation::Simulation::SoundStart;
        return std::ranges::count(field->simulation->take_sounds(), number, &SoundStart::number);
    }
    data::StatusEffects& on() { return field->character.status_effects; }
};

} // namespace

TEST_CASE("a pool hurts the player who stands in it after two seconds and then at each interval") {
    Haunted world;
    world.logic.advance_near(start, 1000.0F, EventScripts::ActAsPool, {data::PoolHurts, overworld, 0, 0, 0, 0});
    world.begin();
    world.field->live(1.9F);
    CHECK(world.lost() == 0);
    world.field->live(0.2F);
    CHECK(world.lost() == 8);
    world.field->live(2.7F);
    CHECK(world.lost() == 8);
    world.field->live(0.5F);
    CHECK(world.lost() == 16);
    CHECK(world.times_heard(55) == 2);
    // Whoever has been out for a frame has two seconds again.
    auto& movement = world.field->simulation->player()->movement;
    movement.set_position(start + Vec3{5000.0F, 0.0F, 0.0F});
    world.field->live(frame);
    movement.set_position(start);
    world.field->live(1.9F);
    CHECK(world.lost() == 16);
    world.field->live(0.2F);
    CHECK(world.lost() == 24);
    CHECK(world.on().burn.left == 0.0F);
}

TEST_CASE("a pool poisons, and another heals and undoes stone") {
    Haunted world;
    world.logic.advance_near(start, 1000.0F, EventScripts::ActAsPool, {data::PoolPoisons, overworld, 0, 0, 0, 0});
    world.logic.advance_near(start + Vec3{9000.0F, 0.0F, 0.0F}, 1000.0F, EventScripts::ActAsPool,
                             {data::PoolHeals, overworld, 0, 0, 0, 0});
    world.begin();
    world.field->live(2.1F);
    CHECK(world.on().poison == 15);
    CHECK(world.lost() >= 8);
    world.on() = {};
    world.on().stone = true;
    world.field->character.hit_points = 5;
    world.field->simulation->player()->movement.set_position(start + Vec3{9000.0F, 0.0F, 0.0F});
    world.field->live(2.2F);
    CHECK(!world.on().stone);
    CHECK(world.field->character.hit_points > 5);
    CHECK(world.times_heard(10) == 1);
}

TEST_CASE("a fire burns at once and sets the player on fire, less far from its centre and not one who is fireproof") {
    Haunted world;
    world.logic.advance_near(start, 5000.0F, EventScripts::ActAsFire,
                             {data::FireBurns, overworld, 1000, on_x, 0, on_x});
    world.begin();
    world.field->live(frame);
    CHECK(world.lost() == 40);
    CHECK(world.times_heard(11) == 1);
    CHECK(world.on().burn.strength == 20);
    CHECK(world.on().burn.left > 4.0F);

    const auto damage_at = [&](float away) {
        world.field->simulation->player()->movement.set_position(start + Vec3{9000.0F, 0.0F, 0.0F});
        world.field->live(frame);
        world.field->character.hit_points = 100000;
        world.on() = {};
        world.field->simulation->player()->movement.set_position(start + Vec3{away, 0.0F, 0.0F});
        world.field->live(frame);
        return world.lost();
    };
    CHECK(damage_at(1000.0F) == 40);
    CHECK(damage_at(1500.0F) == 20);
    CHECK(damage_at(2000.0F) == 0);
    world.resist(100);
    CHECK(damage_at(0.0F) == 0);
    world.resist(0);
    world.on().statuses = {{Status::FireProof, 60.0F}};
    world.field->character.hit_points = 100000;
    world.field->simulation->player()->movement.set_position(start);
    world.field->live(1.0F);
    CHECK(world.lost() == 0);
    CHECK(world.on().burn.left == 0.0F);
}

TEST_CASE("a fire burns the same at any distance, heals by its roll or gives gas and poison") {
    for (const auto kind : {data::UnlimitedFireRange, data::FireHeals, data::FirePoisons}) {
        CAPTURE(static_cast<int>(kind));
        Haunted world;
        world.logic.advance_near(start, 5000.0F, EventScripts::ActAsFire,
                                 {kind, overworld, 1000, on_x + 1500, 0, on_x});
        world.begin();
        world.field->character.hit_points = kind == data::FireHeals ? 5 : 100000;
        world.field->live(frame);
        if (kind == data::FireHeals) {
            CHECK(world.field->character.hit_points == 8);
            CHECK(world.times_heard(10) == 1);
        } else if (kind == data::FirePoisons) {
            // 7 of the 15 levels, and half of 8.
            CHECK(world.on().poison == 7);
            CHECK(world.lost() >= 4);
            CHECK(world.lost() <= 5);
        } else {
            CHECK(world.lost() == 40);
        }
    }
}

TEST_CASE("the fire under the shadow ruins consumes who falls into it and has the dead put on the first level") {
    for (const auto in_segment : {segment, shadow_ruins}) {
        CAPTURE(in_segment);
        Haunted world;
        // The fire is in area 255, the first of those that count the dead in the shadow ruins.
        world.logic.tables.bounds.areas.resize(254);
        world.logic.advance_near(start, 1000.0F, EventScripts::ActAsFire, {data::FireKills, -1, 0, 0, 0, 0});
        world.begin(in_segment);
        world.field->live(frame);
        CHECK(world.lost() == 32);
        CHECK(world.on().burn.strength == 32);
        CHECK(world.on().burn.left > 7.0F);
        CHECK(!world.events->take_player_teleport());
        world.field->character.hit_points = 32;
        world.on() = {};
        world.field->live(0.3F);
        CHECK(world.field->simulation->player()->dead());
        const auto moved = world.events->take_player_teleport();
        CHECK(moved.has_value() == (in_segment == shadow_ruins));
        if (moved) {
            CHECK(moved->level == 1);
            CHECK(moved->position == Vec3{27392.0F, 256.0F, -19712.0F});
        }
        // The fire finds one who lies dead in it as well.
        world.field->live(0.3F);
        CHECK(world.events->take_player_teleport().has_value() == (in_segment == shadow_ruins));
    }
}

TEST_CASE("a blast pushes everybody near it away, but for one creature and for those of a body too big") {
    constexpr std::uint32_t spared = second + 1;
    constexpr std::uint32_t giant = second + 2;
    constexpr std::size_t giants = 36;
    Haunted world;
    const auto centre = start + Vec3{0.0F, 0.0F, 1000.0F};
    world.logic.on_change(
        1, EventScripts::PushAway,
        {static_cast<std::int32_t>(centre.x), 0, static_cast<std::int32_t>(centre.z), overworld, 3072, 4, spared});
    world.begin();
    const Fighting still{.speed = 0, .strike = 0};
    world.field->add(centre + Vec3{0.0F, 0.0F, 2000.0F}, first, monster, still);
    world.field->add(centre + Vec3{0.0F, 0.0F, 4000.0F}, second, monster, still);
    world.field->add(centre + Vec3{2000.0F, 0.0F, 0.0F}, spared, monster, still);
    world.field->add(centre + Vec3{-2000.0F, 0.0F, 0.0F}, giant, monster, {.body_type = giants, .speed = 0, .strike = 0});
    world.field->live(frame);
    const auto direction_of = [&](std::uint32_t number, const Vec3& from) {
        return world.field->actor(number).creature.position - from;
    };
    const auto was = world.field->actor(first).creature.position;
    const auto far = world.field->actor(second).creature.position;
    world.set(1);
    world.field->live(3.0F);
    const auto pushed = direction_of(first, was);
    CHECK(pushed.z > 1000.0F);
    CHECK(std::abs(pushed.x) < 1.0F);
    CHECK(direction_of(second, far) == Vec3{});
    CHECK(direction_of(giant, centre) == Vec3{-2000.0F, 0.0F, 0.0F});
    CHECK(world.field->simulation->player()->movement.feet().z < start.z - 1000.0F);
}

TEST_CASE("an event fully heals a player and cures it, unless healing has been stopped") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Haunted world;
        world.logic.on_change(1, EventScripts::SetGameStatus, {1, 1});
        world.logic.on_change(2, EventScripts::SetGameStatus, {1, 0});
        world.logic.advance_near(start + Vec3{9000.0F, 0.0F, 0.0F}, 1000.0F, EventScripts::GiveToPlayer, {0, 0, 0});
        world.begin(segment, steam);
        auto& character = world.field->character;
        const auto most =
            world.field->simulation->player() != nullptr ? rules::CombatRules(steam).max_hit_points(character) : 0;
        const auto hurt_and_step_in = [&] {
            character.hit_points = 1;
            character.mana = 0;
            world.on() = {};
            world.on().poison = 3;
            world.on().next_poison = 100.0F;
            world.on().poison_wanes = 100.0F;
            world.on().conditions[static_cast<std::size_t>(Condition::Blind)] = 60.0F;
            world.field->simulation->player()->movement.set_position(start + Vec3{9000.0F, 0.0F, 0.0F});
            world.field->live(frame);
            world.field->simulation->player()->movement.set_position(start);
        };
        hurt_and_step_in();
        CHECK(character.hit_points == most);
        CHECK(character.mana == rules::CombatRules(steam).max_mana(character));
        CHECK(world.on().poison == 0);
        CHECK(!world.on().has(Condition::Blind));

        world.set(1);
        CHECK(world.events->state().stops_healing);
        hurt_and_step_in();
        // The game fills the hit points itself, and only its cures ask.
        CHECK(character.hit_points == most);
        CHECK(world.on().poison == 3);
        world.set(2);
        CHECK(!world.events->stops_healing());
        hurt_and_step_in();
        CHECK(world.on().poison == 0);
    }
}
