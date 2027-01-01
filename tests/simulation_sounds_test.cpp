#include "field.h"
#include "flagged_events.h"
#include "scene_rules_data.h"
#include "script_builder.h"
#include "solid_level.h"

#include "engine/simulation/simulation.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <vector>

using namespace odl;
using formats::EventScripts;
using formats::Vec3;
using simulation::SceneEvents;

namespace {

using SoundStart = simulation::Simulation::SoundStart;

constexpr std::int32_t bell = 7;
constexpr std::int32_t crate = 8;
constexpr std::int32_t sound_of_the_bell = 33;
const Vec3 bell_stands = start + Vec3{0.0F, 40.0F, 2000.0F};

// A field with a bell, which has a sound of its own, and a crate, which has none.
struct Belfry {
    simulation::WorldFlags flags;
    SceneEvents events;
    model::Drawable drawable;
    model::AnimationSet animations;
    Field field;

    explicit Belfry(const FlaggedEvents& logic)
        : events(0, logic.tables, logic.scripts, flags), field(false, {}, &events) {
        for (const auto object : {bell, crate}) {
            simulation::ModelledProp prop;
            prop.prop.object = static_cast<std::uint32_t>(object);
            prop.prop.position = bell_stands;
            prop.kind.flags = formats::PropRecord::Sized;
            prop.kind.height = 300.0F;
            prop.kind.sound = static_cast<std::int16_t>(object == bell ? sound_of_the_bell : 0);
            prop.model = {&drawable, &animations, std::nullopt};
            field.simulation->add_prop(prop, field.now);
        }
    }
    std::vector<SoundStart> after_change_of(std::int32_t flag) {
        flags.set(0, flag, flags.get(0, flag) == 0 ? 1 : 0);
        field.live(2.0F * frame);
        return field.simulation->take_sounds();
    }
};

} // namespace

TEST_CASE("an event plays a sound everywhere, at a prop, or the own sound of a prop that it turns") {
    constexpr std::int32_t turn_on = 19;
    constexpr std::int32_t nowhere = 99;
    FlaggedEvents logic;
    logic.on_change(1, EventScripts::PlaySound, {520});
    logic.on_change(2, EventScripts::PlaySoundAtProp, {402, bell});
    logic.on_change(3, EventScripts::TurnProp, {bell, turn_on});
    logic.on_change(4, EventScripts::TurnProp, {crate, turn_on});
    logic.on_change(5, EventScripts::PlaySoundAtProp, {402, nowhere});
    logic.on_change(6, EventScripts::PlaySoundAtProp, {0, bell});
    logic.on_change(7, EventScripts::PlaySound, {-1});
    Belfry belfry(logic);

    const auto everywhere = belfry.after_change_of(1);
    REQUIRE(everywhere.size() == 1);
    CHECK(everywhere[0].number == 520);
    CHECK_FALSE(everywhere[0].from);

    const auto at_the_bell = belfry.after_change_of(2);
    REQUIRE(at_the_bell.size() == 1);
    CHECK(at_the_bell[0].number == 402);
    CHECK(at_the_bell[0].from == bell_stands + Vec3{0.0F, 300.0F, 0.0F});
    CHECK(at_the_bell[0].full_within == 1024.0F);
    CHECK(at_the_bell[0].silent_beyond == 49152.0F);

    const auto of_the_bell = belfry.after_change_of(3);
    REQUIRE(of_the_bell.size() == 1);
    CHECK(of_the_bell[0].number == sound_of_the_bell);
    for (const std::int32_t silent : {4, 5, 6, 7}) {
        CAPTURE(silent);
        CHECK(belfry.after_change_of(silent).empty());
    }
}

TEST_CASE("an event's effect is heard where it goes to, also when there is a sound alone") {
    constexpr std::int32_t terrain = formats::SceneBounds::terrain;
    FlaggedEvents logic;
    logic.on_change(1, EventScripts::LaunchAtProp, {121, 63, 0, bell, 500});
    logic.on_change(2, EventScripts::LaunchFromPlace, {-1, 54, 0, 500, 0, 600, 0, 128, 0, terrain});
    Belfry belfry(logic);

    const auto over_the_bell = belfry.after_change_of(1);
    REQUIRE(over_the_bell.size() == 1);
    CHECK(over_the_bell[0].number == 63);
    CHECK(over_the_bell[0].from == bell_stands + Vec3{0.0F, 500.0F, 0.0F});
    CHECK(over_the_bell[0].full_within == 5120.0F);
    CHECK(over_the_bell[0].silent_beyond == 98304.0F);

    const auto alone = belfry.after_change_of(2);
    REQUIRE(alone.size() == 1);
    CHECK(alone[0].number == 54);
    CHECK(alone[0].from == Vec3{500.0F, 128.0F, 600.0F});
    CHECK(belfry.field.simulation->effect_launches().empty());
}

TEST_CASE("a creature that an event spawns is heard, unless it is put exactly there") {
    constexpr std::int32_t exactly_there = SceneEvents::NewCreature::exactly_there;
    constexpr std::int32_t terrain = formats::SceneBounds::terrain;
    FlaggedEvents logic;
    logic.on_change(1, EventScripts::SpawnCreature, {monster, 520000, 0, 500000, terrain, 0, 0, 0, 60});
    logic.on_change(2, EventScripts::SpawnCreature, {monster, 540000, 0, 500000, terrain, 0, 0, exactly_there, 60});
    Belfry belfry(logic);
    const auto heard = belfry.after_change_of(1);
    REQUIRE(heard.size() == 1);
    CHECK(heard[0].number == 60);
    CHECK(heard[0].from == Vec3{520000.0F, 0.0F, 500000.0F});
    CHECK(belfry.after_change_of(2).empty());
    CHECK(belfry.field.simulation->take_spawns().size() == 2);
}

TEST_CASE("the script of an NPC plays a sound that stays with it, and one with an effect") {
    constexpr std::uint8_t play_effect = 0x6C;
    constexpr std::uint8_t play_sound = 0x6D;
    constexpr std::uint8_t delay = 0x21;
    Field field;
    const auto script = ScriptBuilder()
                            .then(play_sound, {45})
                            .then(play_sound, {0})
                            .then(play_effect, {123, 54, -1})
                            .then(delay, {30000});
    level::Creature creature;
    creature.kind = monster;
    creature.body_type = 1;
    creature.position = start + Vec3{0.0F, 0.0F, 5000.0F};
    creature.number = first;
    formats::MonsterRecord kind;
    kind.height = 1000;
    kind.hit_points = {0, 0, 50};
    REQUIRE(field.simulation->add_creature(creature, kind, simulation::NpcScript(script.code, 0), field.actions));
    field.live(frame);
    const auto heard = field.simulation->take_sounds();
    REQUIRE(heard.size() == 2);
    CHECK(heard[0].number == 45);
    CHECK(heard[0].creature == first);
    CHECK(heard[1].number == 54);
    CHECK_FALSE(heard[1].creature);
    REQUIRE(field.simulation->effect_launches().size() == 1);
    CHECK(heard[1].from == field.simulation->effect_launches()[0].to);
}

TEST_CASE("a door is heard as it starts to move and as it arrives, if the player is near") {
    constexpr std::uint32_t gate = 9;
    constexpr float units = formats::world_units_per_level_unit;
    // The rows of `test_scene_rules`.
    struct Row {
        std::int32_t number;
        std::vector<std::int32_t> heard;
    };
    for (const auto& [row, expected] : std::vector<Row>{{1, {11, 12}}, {7, {17}}, {0, {}}, {-1, {}}, {90, {}}}) {
        for (const bool is_near : {true, false}) {
            CAPTURE(row);
            CAPTURE(is_near);
            FlaggedEvents logic;
            logic.on_change(1, EventScripts::OpenDoor, {200000 + static_cast<std::int32_t>(gate), 8, 0, row});
            simulation::WorldFlags flags;
            SceneEvents events(5, logic.tables, logic.scripts, flags);
            auto bsp = solid_level({{box({-4000, -64, -4000}, {4000, 0, 4000})}, {box({-10, 0, -40}, {10, 120, 40})}});
            bsp.models[1].mins = {-10, 0, -40};
            bsp.models[1].maxs = {10, 120, 40};
            const formats::LevelNavigation navigation;
            const level::Door rises{1, gate, level::Door::Kind::Sliding, 1, 80.0F, {}};
            simulation::Simulation simulation(bsp, navigation, level::MovingDoors(bsp, {rises}, 0.0F), 2, flags,
                                              &events);
            const auto rules = test_scene_rules();
            simulation.set_scene_rules(rules, 5);
            data::ActionTable actions;
            actions.actions.resize(200);
            simulation.set_player({30, {(is_near ? 300.0F : 3500.0F) * units, 0.0F, 0.0F}, 0.0F, actions});
            flags.set(5, 1, 1);
            for (double now = 0.0; now < 2.0; now += double{frame}) {
                simulation.update(frame, now, std::nullopt);
            }
            const auto sounds = simulation.take_sounds();
            REQUIRE(sounds.size() == (is_near ? expected.size() : 0));
            for (std::size_t i = 0; i < sounds.size(); ++i) {
                CHECK(sounds[i].number == expected[i]);
                CHECK(sounds[i].door == gate);
                CHECK(sounds[i].ends_the_movement == (i == 1));
                CHECK(sounds[i].full_within == 2048.0F);
                CHECK(sounds[i].silent_beyond == 98304.0F);
            }
            if (sounds.size() == 2) {
                CHECK(sounds[0].from->y < 80.0F * units);
                CHECK(sounds[1].from == Vec3{0.0F, (60.0F + 80.0F) * units, 0.0F});
            }
        }
    }
}
