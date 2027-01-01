#pragma once

#include "byte_builder.h"
#include "character_rules_data.h"

#include "engine/rules/encounters.h"
#include "engine/simulation/simulation.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

inline constexpr float frame = 1.0F / 30.0F;
inline constexpr std::uint32_t me = odl::level::player_number;
inline constexpr std::uint16_t monster = 1;
// A spell that summons one creature.
inline constexpr std::size_t beast = 50;

inline constexpr odl::formats::Vec3 start{500000.0F, 0.0F, 500000.0F};

// Every monster comes in groups of four at the most.
inline odl::formats::RecordTable monsters_in_fours() {
    using odl::formats::MonsterRecord;
    constexpr std::uint32_t count = 810;
    ByteBuilder table;
    table.u32(count).pad_to(MonsterRecord::size);
    for (std::uint32_t i = 0; i < count; ++i) {
        ByteBuilder record;
        record.fixed_text("monster", 22).pad_to(0x13C).u32(0).u32(0).u32(4).pad_to(MonsterRecord::size);
        table.bytes.insert(table.bytes.end(), record.bytes.begin(), record.bytes.end());
    }
    return odl::formats::RecordTable::parse(table.bytes, MonsterRecord::size);
}

// How the test makes a creature. Those of one body type spare each other.
struct Fighting {
    std::size_t body_type = 1;
    std::uint32_t hit_points = 1000;
    std::uint32_t flags = 0;
    std::uint32_t speed = 64;
    std::uint16_t bow = 0;
    // What it casts whenever it can.
    std::uint16_t spell = 0;
    std::int8_t strike = 100;
    std::int8_t leap = 0;
    std::int8_t steal = 0;
    std::int16_t sounds = 0;
};

// An overworld of flat ground without random encounters, and a player who looks along z.
struct Field {
    enum : std::uint16_t { club = 1, bow, arrow };

    odl::data::EncounterTable places;
    odl::formats::RecordTable monsters = monsters_in_fours();
    odl::data::ActionTable actions;
    odl::data::ItemTable items;
    odl::data::ItemModelTable item_models;
    odl::data::CharacterRules character_rules = test_character_rules();
    odl::simulation::WorldFlags flags;
    odl::data::Character character;
    std::optional<odl::simulation::Simulation> simulation;
    double now = 0.0;

    explicit Field(bool steam = false, std::function<bool(const odl::formats::Vec3&)> wet = {},
                   odl::simulation::SceneEvents* events = nullptr) {
        for (std::size_t i = 0; i < places.cell_order.size(); ++i) {
            places.cell_order[i] = static_cast<std::uint8_t>(i);
        }
        actions.actions.resize(200);
        items.items.resize(arrow);
        items.items[club - 1U].damage = {0, 0, 20};
        auto& shoots = items.items[bow - 1U];
        shoots.kind = 2;
        shoots.reach = 100;
        shoots.range = 16384;
        shoots.projectile_item = arrow;
        auto& flies = items.items[arrow - 1U];
        flies.category = odl::data::ItemRecord::Ammunition;
        flies.damage = {0, 0, 20};
        flies.range = 16384;
        flies.world_model = 1;
        item_models.models = {{"", 0.0F}, {"arrow.gr2", 1.0F}};
        character.level = 5;
        character.hit_points = 100000;
        simulation.emplace([](const odl::formats::Vec3&, const odl::simulation::Obstacles&) { return 0.0F; },
                           std::move(wet), flags, events);
        simulation->set_combat_rules(odl::rules::CombatRules(steam), items);
        simulation->set_growth_rules(odl::rules::Growth(steam, character_rules));
        simulation->set_loot_rules({odl::formats::RecordTable{}, odl::formats::RecordTable{}, items}, item_models);
        simulation->set_spawning({&places, &monsters, odl::rules::Encounters(steam), 0, true, {}});
        simulation->set_player({30, start, 0.0F, actions});
        simulation->player()->character = &character;
    }
    Field(const Field&) = delete;

    std::uint32_t add(const odl::formats::Vec3& feet, std::uint32_t number, std::uint16_t which = monster,
                      const Fighting& how = {}, float heading = 512.0F) {
        odl::level::Creature creature;
        creature.kind = which;
        creature.body_type = how.body_type;
        creature.position = feet;
        creature.heading = heading;
        creature.number = number;
        creature.weapon = club;
        creature.reach = 1536.0F;
        creature.ranged_weapon = how.bow;
        odl::formats::MonsterRecord kind;
        kind.speed = how.speed;
        kind.attack = 200;
        kind.hit_points = {0, 0, how.hit_points};
        kind.experience = 70;
        kind.flags = how.flags;
        kind.chances.strike = how.strike;
        kind.chances.leap = how.leap;
        kind.chances.steal = how.steal;
        kind.sound_set = how.sounds;
        if (how.spell != 0) {
            kind.magic.fill(1000);
            kind.near_spells[0] = {how.spell, 0, 100};
        }
        REQUIRE(simulation->add_creature(creature, kind, std::nullopt, actions,
                                         how.bow == 0 ? &items.item(club) : nullptr));
        return number;
    }
    // Adds what has been summoned, as a scene does.
    std::vector<std::uint32_t> bring(const Fighting& how = {.body_type = 2}) {
        std::vector<std::uint32_t> numbers;
        for (const auto& spawn : simulation->take_spawns()) {
            numbers.push_back(add(spawn.position, spawn.number, spawn.monster, how, spawn.angles.y));
        }
        return numbers;
    }
    std::uint32_t summon_one(std::size_t spell = beast, const Fighting& how = {.body_type = 2}) {
        REQUIRE(simulation->summon(me, spell, 0) == 1);
        return bring(how).front();
    }
    odl::simulation::Actor& actor(std::uint32_t number) {
        const auto actors = simulation->actors();
        const auto found = std::ranges::find_if(
            actors, [&](const odl::simulation::Actor& actor) { return actor.creature.number == number; });
        REQUIRE(found != actors.end());
        return *found;
    }
    std::optional<std::uint32_t> target_of(std::uint32_t number) { return actor(number).life.target(); }
    std::int32_t hit_points_of(std::uint32_t number) { return actor(number).state().hit_points; }
    void live(float seconds) {
        for (float left = seconds; left > frame / 2; left -= frame) {
            now += double{frame};
            simulation->update(frame, now, std::nullopt);
        }
    }
    // No creature sees as far as this.
    void send_the_player_away() {
        simulation->player()->movement.set_position(start - odl::formats::Vec3{0.0F, 0.0F, 60000.0F});
    }
    float from_the_player(std::uint32_t number) {
        return length(actor(number).creature.position - simulation->player()->movement.feet());
    }
};

inline constexpr std::uint32_t first = odl::level::first_placed_creature;
inline constexpr std::uint32_t second = first + 1;
