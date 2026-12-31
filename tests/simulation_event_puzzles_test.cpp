#include "field.h"
#include "flagged_events.h"
#include "script_builder.h"
#include "walled_level.h"

#include "engine/data/scene_rules.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

using namespace odl;
using data::Behaviour;
using formats::EventScripts;
using formats::Vec3;
using simulation::SceneEvents;

namespace {

constexpr std::int32_t the_shadow_ruins = 45;
constexpr std::int32_t no_more_moves = 48;
constexpr std::int32_t somebody_is_free = 49;
constexpr std::int32_t to_the_board = 67;
constexpr std::int16_t reset = 66;
// The flags that have the men 0 to 3 move here.
constexpr std::int16_t moves = 100;
// The men, by their numbers among the objects of level 1.
constexpr std::int32_t first_man = 6;

constexpr std::int32_t taken(std::int32_t row, std::int32_t square) { return 50 + 4 * row + square; }

struct Board {
    simulation::WorldFlags flags;
    FlaggedEvents logic;
    std::optional<SceneEvents> events;

    void begin(std::int32_t segment = the_shadow_ruins) {
        for (std::int16_t man = 0; man < 4; ++man) {
            logic.on_change(static_cast<std::int16_t>(moves + man), EventScripts::MoveChessman, {first_man + man, man, 0});
        }
        logic.on_change(reset, EventScripts::ResetChess, {first_man, first_man + 1, first_man + 2, first_man + 3});
        events.emplace(segment, logic.tables, logic.scripts, flags);
    }
    int flag(std::int32_t number) const { return flags.get(events->segment(), number); }
    void set(std::int32_t number, std::int32_t value = 1) { flags.set(events->segment(), number, value); }
    SceneEvents::Outcome after_change_of(std::int32_t number) {
        set(number, flag(number) == 0 ? 1 : 0);
        events->update(frame, 1, {}, [](formats::SceneObjectId) { return false; });
        return events->take_outcome(1);
    }
    std::optional<SceneEvents::ChessMove> move(std::int32_t man) {
        const auto made = after_change_of(moves + man).chess_moves;
        return made.empty() ? std::nullopt : std::optional(made.front());
    }
    std::int32_t square_after_move(std::int32_t man) {
        const auto made = move(man);
        REQUIRE(made);
        CHECK(!made->set_free);
        return made->square.value_or(-1);
    }
};

// Clear of the wall and the pit of `walled_level`.
constexpr Vec3 beside_the_board{-30000.0F, 0.0F, 0.0F};

data::SceneRules board_rules() {
    data::SceneRules rules;
    for (std::size_t man = 0; man < 4; ++man) {
        const float x = beside_the_board.x + 2560.0F * static_cast<float>(man);
        rules.chess.men_start[man] = {x, 700.0F, 30000.0F};
        for (std::size_t square = 0; square < 4; ++square) {
            rules.chess.squares[man][square] = {x, 0.0F, 6000.0F + 2560.0F * static_cast<float>(square)};
        }
    }
    rules.chess.party_start[0] = beside_the_board + Vec3{0.0F, 256.0F, -4000.0F};
    return rules;
}

// The board with its men, who do at first what their script in the game has them do.
struct Match {
    data::SceneRules rules = board_rules();
    Board board;
    formats::LevelBsp bsp = walled_level();
    formats::LevelNavigation waypoints = round_the_wall();
    data::ActionTable actions;
    data::ItemTable items;
    data::Character character;
    std::optional<simulation::Simulation> simulation;
    double now = 0.0;

    Match() {
        board.begin();
        actions.actions.resize(200);
        character.hit_points = 100000;
        simulation.emplace(bsp, waypoints, level::MovingDoors(), 1, board.flags, &*board.events);
        simulation->set_combat_rules(rules::CombatRules(false), items);
        simulation->set_scene_rules(rules);
        simulation->set_leader({30, beside_the_board, 0.0F, actions});
        simulation->leader()->character = &character;
        for (std::uint32_t man = 0; man < 4; ++man) {
            add({.monster = monster, .position = rules.chess.men_start[man], .angles = {0.0F, 512.0F, 0.0F},
                 .number = first + man, .instance = man + 1, .object = first_man + man});
        }
        live(frame);
    }
    Match(const Match&) = delete;

    void add(const level::Spawn& spawn) {
        constexpr std::uint8_t vulnerable = 0x45;
        constexpr std::uint8_t set_mode = 0x26;
        constexpr std::uint8_t ignore = 0x27;
        constexpr std::uint8_t delay = 0x21;
        const auto script =
            ScriptBuilder().then(vulnerable, {1}).then(set_mode, {-1}).then(ignore, {1}).then(delay, {30000});
        level::Creature creature;
        creature.kind = spawn.monster;
        creature.body_type = 1;
        creature.position = spawn.position;
        creature.heading = spawn.angles.y;
        creature.number = spawn.number;
        creature.object = spawn.object;
        creature.instance = spawn.instance;
        formats::MonsterRecord kind;
        kind.speed = 64;
        kind.hit_points = {0, 0, 50};
        REQUIRE(simulation->add_creature(
            creature, kind, simulation::CharacterScript(script.code, static_cast<std::int32_t>(spawn.instance)),
            actions));
    }
    void live(float seconds) {
        for (float left = seconds; left > frame / 2; left -= frame) {
            now += double{frame};
            simulation->update(frame, now, std::nullopt);
        }
    }
    void change(std::int32_t flag) {
        board.set(flag, board.flag(flag) == 0 ? 1 : 0);
        live(frame);
    }
    simulation::Actor& with_number(std::uint32_t number) {
        const auto actors = simulation->actors();
        const auto found = std::ranges::find_if(
            actors, [&](const simulation::Actor& actor) { return actor.creature.number == number; });
        REQUIRE(found != actors.end());
        return *found;
    }
    simulation::Actor& man(std::uint32_t man) { return with_number(first + man); }
};

} // namespace

TEST_CASE("a chessman goes to and fro over the four squares of his row, one at each move") {
    Board board;
    board.begin();
    std::vector<std::int32_t> squares;
    for (int i = 0; i < 9; ++i) {
        squares.push_back(board.square_after_move(1));
    }
    CHECK(squares == std::vector<std::int32_t>{0, 1, 2, 3, 2, 1, 0, 1, 2});
    CHECK(board.flag(41) == 1);
    CHECK(board.flag(40) == 0);
    CHECK(board.square_after_move(0) == 0);

    const auto state = board.events->state();
    board.events.emplace(the_shadow_ruins, board.logic.tables, board.logic.scripts, board.flags, &state);
    CHECK(board.square_after_move(1) == 3);
    CHECK(board.square_after_move(0) == 1);
}

TEST_CASE("a chessman is set free by a member before him or beside him, and then nobody moves any more") {
    struct Case {
        std::int32_t man;
        std::int32_t row;
        std::int32_t square;
        bool set_free;
        // Where he goes from square 0.
        std::optional<std::int32_t> to;
    };
    for (const auto& [man, row, square, set_free, to] : {
             Case{1, 1, 1, true, std::nullopt}, Case{1, 1, 2, true, 1}, Case{1, 0, 1, true, 1}, Case{1, 2, 1, true, 1},
             Case{1, 1, 3, false, 1}, Case{1, 1, 0, false, 1}, Case{1, 0, 0, false, 1}, Case{1, 3, 1, false, 1},
             Case{0, 3, 1, false, 1}, Case{3, 0, 1, false, 1}, Case{0, 1, 1, true, 1}, Case{3, 2, 1, true, 1}}) {
        CAPTURE(man);
        CAPTURE(row);
        CAPTURE(square);
        Board board;
        board.begin();
        board.set(to_the_board);
        CHECK(board.square_after_move(man) == 0);
        board.set(taken(row, square));
        const auto move = board.move(man);
        REQUIRE(move);
        CHECK(move->set_free == set_free);
        CHECK(move->square == to);
        CHECK(board.flag(44 + man) == (set_free ? 1 : 0));
        CHECK(board.flag(somebody_is_free) == (set_free ? 1 : 0));
        CHECK(board.flag(to_the_board) == (set_free ? 0 : 1));
        CHECK(board.move(man).has_value() != set_free);
    }
}

TEST_CASE("the chessmen begin again after a reset, and only move in their own segment") {
    Board board;
    board.begin();
    board.square_after_move(2);
    board.square_after_move(2);
    const auto men = board.after_change_of(reset).chess_reset;
    REQUIRE(men);
    CHECK(men->at(3) == formats::SceneObjectId::in_segment(the_shadow_ruins, first_man + 3));
    CHECK(board.flag(42) == 0);
    CHECK(board.flag(to_the_board) == 1);
    CHECK(!board.after_change_of(200).chess_reset);
    CHECK(board.square_after_move(2) == 0);
    board.set(no_more_moves);
    CHECK(!board.move(2));

    Board elsewhere;
    elsewhere.begin(7);
    CHECK(!elsewhere.move(2));
    CHECK(!elsewhere.after_change_of(reset).chess_reset);
    CHECK(elsewhere.flag(to_the_board) == 0);
}

TEST_CASE("a chessman walks to his square and minds nobody until he is set free") {
    Match match;
    CHECK(match.man(0).life.behaviour().mode == Behaviour::stays);
    // As the script of the game would.
    match.man(0).life.set_position(match.rules.chess.squares[0][0] - Vec3{0.0F, 0.0F, 2500.0F});
    match.change(moves);
    match.live(4.0F);
    CHECK(length(match.man(0).creature.position - match.rules.chess.squares[0][0]) < 200.0F);
    CHECK(!match.man(0).life.target());
    CHECK(!match.man(0).life.can_be_hurt());

    match.board.set(taken(0, 1));
    match.change(moves);
    match.live(1.0F);
    CHECK(match.man(0).life.target() == me);
    CHECK(!match.man(0).life.script()->orders().destination);
    CHECK(!match.man(1).life.target());
}

TEST_CASE("a reset takes the men and the party back, and respawns a man who can be hurt or is dead") {
    Match match;
    auto& simulation = *match.simulation;
    const auto& beginning = match.rules.chess.men_start;
    for (std::uint32_t man = 0; man < 4; ++man) {
        match.man(man).life.set_position(match.rules.chess.squares[man][0]);
        match.man(man).life.face(100.0F);
    }
    match.man(1).life.set_can_be_hurt(true);
    match.man(2).life.set_can_be_hurt(true);
    match.man(2).be_hurt(1000, true);
    match.live(frame);
    REQUIRE(match.man(2).life.dead());
    const auto left_from = simulation.leader()->movement.feet();
    match.change(reset);
    match.live(frame);
    const auto shown = simulation.effect_launches();
    REQUIRE(shown.size() == 2);
    CHECK(shown[0].from == left_from);
    const auto came_to = shown[1].from;

    for (const std::uint32_t man : {0U, 3U}) {
        const auto& position = match.man(man).creature.position;
        CHECK(std::hypot(position.x - beginning[man].x, position.z - beginning[man].z) < 1.0F);
        CHECK(match.man(man).creature.heading == 512.0F);
        CHECK(match.man(man).life.behaviour().mode == Behaviour::stays);
    }
    const auto spawns = simulation.take_spawns();
    REQUIRE(spawns.size() == 2);
    for (std::size_t i = 0; i < spawns.size(); ++i) {
        const auto man = static_cast<std::uint32_t>(i) + 1;
        CHECK(match.man(man).life.gone());
        CHECK(spawns[i].monster == monster);
        CHECK(spawns[i].object == first_man + man);
        CHECK(spawns[i].instance == man + 1);
        CHECK(spawns[i].position.x == beginning[man].x);
        CHECK(spawns[i].position.y < 10.0F);
        match.add(spawns[i]);
    }
    match.live(frame);
    CHECK(!match.with_number(spawns[1].number).life.can_be_hurt());
    const auto saved = simulation.state();
    CHECK(saved.creatures.size() == 4);
    CHECK(saved.spawned.empty());
    CHECK(std::ranges::none_of(saved.creatures, [](const auto& creature) { return creature.lies_for.has_value(); }));

    const auto moved = match.board.events->take_party_teleport();
    REQUIRE(moved);
    CHECK(!moved->creature);
    CHECK(moved->position.x == beside_the_board.x);
    CHECK(moved->position.y < 10.0F);
    CHECK(moved->position.z == -4000.0F);
    CHECK(came_to == moved->position);
}

TEST_CASE("an item that an event places over a prop is there until somebody takes it or an event removes it") {
    constexpr std::int32_t pylon = 9;
    constexpr std::int32_t slot = 3;
    constexpr std::int32_t arrow = Field::arrow;
    constexpr std::int16_t places = 1;
    constexpr std::int16_t frees = 2;
    constexpr std::int16_t removes = 3;
    simulation::WorldFlags flags;
    FlaggedEvents logic;
    logic.on_change(places, EventScripts::PlaceItem, {arrow, pylon, 10, 1280, -20, slot, 128, 1});
    logic.on_change(places, EventScripts::PlaceItem, {Field::bow, pylon, 0, 0, 0, slot, 0, 0});
    logic.on_change(places, EventScripts::PlaceItem, {arrow, pylon, 0, 0, 0, 8, 0, 0});
    logic.on_change(frees, EventScripts::SetPlacedItemUsable, {slot, 1});
    logic.on_change(removes, EventScripts::RemovePlacedItem, {slot});
    SceneEvents events(0, logic.tables, logic.scripts, flags);
    std::optional<Field> field(std::in_place, false, std::function<bool(const Vec3&)>{}, &events);
    const auto change = [&](std::int32_t flag) {
        flags.set(0, flag, flags.get(0, flag) == 0 ? 1 : 0);
        field->live(frame);
    };
    const auto lying = [&] { return field->simulation->items().all(); };
    change(places);
    // Nobody has seen the prop yet.
    CHECK(lying().empty());
    CHECK(events.placed_items().size() == 1);
    field->simulation->place_prop(pylon, start);
    field->live(frame);
    REQUIRE(lying().size() == 1);
    CHECK(lying()[0].ground_item.item == arrow);
    CHECK(lying()[0].ground_item.position == start + Vec3{10.0F, 1280.0F, -20.0F});
    CHECK(lying()[0].ground_item.angles == Vec3{0.0F, 128.0F, 0.0F});
    CHECK(!field->simulation->can_be_picked_up(lying()[0]));
    CHECK(field->simulation->state().dropped.empty());

    // It is still there for whoever comes back.
    const auto state = events.state();
    REQUIRE(state.placed_items.size() == 1);
    SceneEvents again(0, logic.tables, logic.scripts, flags, &state);
    field.emplace(false, std::function<bool(const Vec3&)>{}, &again);
    field->simulation->place_prop(pylon, start);
    field->live(frame);
    REQUIRE(lying().size() == 1);

    change(frees);
    REQUIRE(lying().size() == 1);
    CHECK(field->simulation->can_be_picked_up(lying()[0]));
    CHECK(field->simulation->pick_up(lying()[0].id));
    CHECK(field->character.carries(arrow));
    CHECK(again.placed_items().empty());
    field->live(frame);
    CHECK(lying().empty());

    change(places);
    CHECK(lying().size() == 1);
    change(removes);
    CHECK(lying().empty());
    CHECK(again.placed_items().empty());
}

TEST_CASE("an event asks whether a slot is free, and whether it holds an item") {
    constexpr std::int32_t totem = 323;
    struct Case {
        EventScripts::Opcode opcode;
        std::vector<std::int32_t> arguments;
        bool holds_while_free;
        bool holds_while_occupied;
    };
    for (const auto& [opcode, arguments, holds_while_free, holds_while_occupied] :
         {Case{EventScripts::JumpIfSlotFree, {2}, true, false}, Case{EventScripts::JumpIfSlotFree, {1}, true, true},
          Case{EventScripts::JumpIfSlotHolds, {2, totem}, false, true},
          Case{EventScripts::JumpIfSlotHolds, {2, -1}, false, true},
          Case{EventScripts::JumpIfSlotHolds, {2, totem + 1}, false, false},
          Case{EventScripts::JumpIfSlotHolds, {1, -1}, false, false}}) {
        CAPTURE(static_cast<int>(opcode));
        CAPTURE(arguments.front());
        simulation::WorldFlags flags;
        FlaggedEvents logic;
        logic.on_change(1, opcode, arguments);
        // Toggles flag 30 where the jump lands.
        auto& asks = logic.scripts.events.back().instructions;
        asks.front().jump = 2;
        asks.push_back({EventScripts::End, false, {}, {}});
        asks.push_back({EventScripts::ToggleState, false, {9}, {}});
        logic.tables.triggers.triggers.back().arguments[9] = 30;
        logic.on_change(2, EventScripts::PlaceItem, {totem, 345, 0, 0, 0, 2, 0, 0});
        SceneEvents events(0, logic.tables, logic.scripts, flags);
        const auto jumps_after = [&](std::int32_t flag) {
            const auto was = flags.get(0, 30);
            flags.set(0, flag, flags.get(0, flag) == 0 ? 1 : 0);
            events.update(frame, formats::SceneBounds::terrain, {}, [](formats::SceneObjectId) { return false; });
            return flags.get(0, 30) != was;
        };
        CHECK(jumps_after(1) == holds_while_free);
        jumps_after(2);
        CHECK(jumps_after(1) == holds_while_occupied);
    }
}

TEST_CASE("a character's script puts its character elsewhere, with an effect where it was and where it comes to") {
    constexpr std::uint8_t teleport = 0x6B;
    constexpr std::uint8_t play_effect = 0x6C;
    constexpr std::uint8_t go_to_position = 0x6E;
    constexpr std::uint8_t delay = 0x21;
    constexpr std::int32_t tall = 1000;
    // In tenths of a cell.
    constexpr std::int32_t there = 4900;
    Field field;
    const auto script = ScriptBuilder()
                            .then(go_to_position, {-1, 0, 0, 0})
                            .then(play_effect, {123, 54, -1})
                            .then(teleport, {-1, there, 10, there, 1})
                            .then(play_effect, {123, 54, -1})
                            .then(delay, {30000});
    level::Creature creature;
    creature.kind = monster;
    creature.body_type = 1;
    creature.position = start + Vec3{0.0F, 0.0F, 5000.0F};
    creature.number = first;
    formats::MonsterRecord kind;
    kind.speed = 64;
    kind.radius = 100;
    kind.height = tall;
    kind.hit_points = {0, 0, 50};
    REQUIRE(field.simulation->add_creature(creature, kind, simulation::CharacterScript(script.code, 0), field.actions));
    field.live(frame);
    const float at = static_cast<float>(there) * 102.4F;
    const auto shown = field.simulation->effect_launches();
    REQUIRE(shown.size() == 2);
    CHECK(shown[0].kind == 123);
    CHECK(std::hypot(shown[0].from.x - creature.position.x, shown[0].from.z - creature.position.z) < 200.0F);
    CHECK(shown[0].to.y - shown[0].from.y == doctest::Approx(750.0F));
    CHECK(length(shown[1].from - Vec3{at, 0.0F, at}) < 1.0F);
    field.live(3.0F);
    // It is where it was sent.
    CHECK(length(field.actor(first).creature.position - Vec3{at, 0.0F, at}) < 200.0F);
}
