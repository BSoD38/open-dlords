#include "byte_builder.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/event_scripts.h"
#include "engine/formats/scene_tables.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace odl::formats;

namespace {

ByteBuilder table_header(std::uint32_t count, std::size_t record_size) {
    ByteBuilder file;
    file.u32(count).pad_to(record_size);
    return file;
}

ByteBuilder bounds_record(std::int16_t level, std::uint8_t repeat, std::uint8_t watch) {
    ByteBuilder record;
    record.i16(7).i16(level).i16(12).u8(1).u8(0).u8(repeat).u8(watch);
    record.f32(-16).f32(-32).f32(-48).f32(16).f32(32).f32(48).u32(200018);
    return record;
}

ByteBuilder trigger_record(std::string_view event, std::uint8_t repeat, std::uint8_t condition) {
    ByteBuilder record;
    record.fixed_text(event, 40).u32(162).i16(3).i16(9).u8(1).u8(0).u8(repeat).u8(2).u8(condition).fill(3, 0);
    record.i32(100005).i32(-4).pad_to(SceneTriggers::record_size);
    return record;
}

struct Declarations {
    struct Event {
        std::string name;
        std::string description;
        std::vector<std::string> arguments;
        std::uint32_t code_offset = 0;
    };
    std::vector<Event> events;

    std::vector<std::byte> bytes() const {
        constexpr std::size_t name_size = 42;
        ByteBuilder offsets, names, first_arguments, argument_counts, description_offsets, descriptions, argument_names;
        std::uint32_t argument_total = 0;
        for (const auto& event : events) {
            offsets.u32(event.code_offset);
            names.fixed_text(event.name, name_size);
            first_arguments.u32(argument_total);
            argument_counts.u32(static_cast<std::uint32_t>(event.arguments.size()));
            description_offsets.u32(static_cast<std::uint32_t>(descriptions.bytes.size()));
            descriptions.c_string(event.description);
            for (const auto& argument : event.arguments) {
                argument_names.fixed_text(argument, name_size);
                ++argument_total;
            }
        }
        const std::size_t table_size = EventScripts::max_events * 4;
        ByteBuilder file;
        file.i32(static_cast<std::int32_t>(events.size()));
        file.append(offsets.pad_to(table_size));
        file.append(names.pad_to(EventScripts::max_events * name_size));
        file.append(first_arguments.pad_to(table_size));
        file.append(argument_counts.pad_to(table_size));
        file.append(description_offsets.pad_to(table_size));
        file.u32(static_cast<std::uint32_t>(descriptions.bytes.size())).append(descriptions);
        file.u32(argument_total).append(argument_names.pad_to(2048 * name_size));
        return file.bytes;
    }
};

// if state[arg 2] then { queued 5(arg 0, arg 1) } else stop; end
ByteBuilder door_code() {
    ByteBuilder code;
    code.u16(4).i16(1).u16(2).u32(14);
    code.u16(2).i16(0);
    code.u16(0x8005).i16(2).u16(0).u16(1).u32(26);
    code.u16(1).i16(0);
    return code;
}

Declarations door_declarations() {
    return {{{"@OPENIFSTATE", "Open a door when a state is set", {"DOOR", "SPEED", "!STATE"}, 0}}};
}

} // namespace

TEST_CASE("scene object ids split into a level slot and a record number") {
    const SceneObjectId id{300036};
    CHECK(id.level() == 3);
    CHECK(id.record() == 36);
    CHECK(SceneObjectId{428}.level() == 0);
}

TEST_CASE("scene tables: a file holding only the count is empty") {
    ByteBuilder file;
    file.u32(0);
    CHECK(SceneBounds::parse(file.bytes).areas.empty());
    CHECK(SceneSpecials::parse(file.bytes).specials.empty());
    CHECK(SceneSwitches::parse(file.bytes).switches.empty());
    CHECK(SceneTraps::parse(file.bytes).traps.empty());
    CHECK(SceneTriggers::parse(file.bytes).triggers.empty());
}

TEST_CASE("scene bounds: fields are read and bytes after the counted records are ignored") {
    auto file = table_header(1, SceneBounds::record_size);
    file.append(bounds_record(2, 1, 4)).fill(11, 0xEE);
    const auto bounds = SceneBounds::parse(file.bytes);
    REQUIRE(bounds.areas.size() == 1);
    const auto& area = bounds.areas[0];
    CHECK(area.state == 7);
    CHECK(area.level == 2);
    CHECK(area.trigger == 12);
    CHECK(area.active);
    CHECK(area.repeat == SceneRepeat::Once);
    CHECK(area.watch == SceneBounds::Watch::NamedCreature);
    CHECK(area.min == Vec3{-16, -32, -48});
    CHECK(area.max == Vec3{16, 32, 48});
    CHECK(area.creature.level() == 2);
    CHECK(area.creature.record() == 18);
}

TEST_CASE("scene bounds: bad records are refused") {
    const auto parse = [](const ByteBuilder& record, std::uint32_t count = 1) {
        auto file = table_header(count, SceneBounds::record_size);
        file.append(record);
        return SceneBounds::parse(file.bytes);
    };
    CHECK_THROWS_AS(parse(bounds_record(16, 0, 0)), FormatError);
    CHECK_THROWS_AS(parse(bounds_record(-2, 0, 0)), FormatError);
    CHECK_THROWS_AS(parse(bounds_record(1, 3, 0)), FormatError);
    CHECK_THROWS_AS(parse(bounds_record(1, 0, 7)), FormatError);
    CHECK_THROWS_AS(parse(bounds_record(1, 0, 0), 2), FormatError);
    CHECK_THROWS_AS(parse(bounds_record(1, 0, 0), 280), FormatError);
    CHECK_NOTHROW(parse(bounds_record(SceneBounds::terrain, 2, 6)));
}

TEST_CASE("scene specials: fields are read") {
    auto file = table_header(1, SceneSpecials::record_size);
    file.i16(58).i16(-1).i16(-1).u8(2).u8(1).u8(0).u8(1).u32(479).u32(100007).u32(0).u32(0);
    const auto specials = SceneSpecials::parse(file.bytes);
    REQUIRE(specials.specials.size() == 1);
    const auto& special = specials.specials[0];
    CHECK(special.state == 58);
    CHECK(special.level == -1);
    CHECK(special.trigger == -1);
    CHECK(special.kind == SceneSpecials::Kind::CreaturesGone);
    CHECK(special.active);
    CHECK(special.once);
    CHECK(special.values == std::array<std::uint32_t, 4>{479, 100007, 0, 0});

    auto unknown_kind = table_header(1, SceneSpecials::record_size);
    unknown_kind.i16(0).i16(1).i16(1).u8(4).pad_to(2 * SceneSpecials::record_size);
    CHECK_THROWS_AS(SceneSpecials::parse(unknown_kind.bytes), FormatError);
}

TEST_CASE("scene switches: fields are read") {
    auto file = table_header(2, SceneSwitches::record_size);
    file.u32(100026).u32(2).i16(-15).i16(4).i16(328).i16(99).u8(0).u8(0x12).u8(1).u8(0).u8(1);
    file.u32(100027).u32(1).i16(33).i16(0).i16(0).i16(0).u8(1).u8(0).u8(0).u8(1).u8(0);
    const auto switches = SceneSwitches::parse(file.bytes);
    REQUIRE(switches.switches.size() == 2);
    const auto& first = switches.switches[0];
    CHECK(first.object.record() == 26);
    CHECK(first.next == 2);
    CHECK(first.target == -15);
    CHECK(first.sound == 4);
    CHECK(first.key == 328);
    CHECK_FALSE(first.level_part);
    CHECK(first.flags == (SceneSwitches::ConsumesKey | SceneSwitches::StaysUnlocked));
    CHECK(first.enabled);
    CHECK_FALSE(first.on);
    CHECK(first.once);
    const auto& second = switches.switches[1];
    CHECK(second.target == 33);
    CHECK(second.level_part);
    CHECK_FALSE(second.enabled);
    CHECK(second.on);
}

TEST_CASE("scene switches: a ring or a state flag outside the table is refused") {
    auto bad_ring = table_header(1, SceneSwitches::record_size);
    bad_ring.u32(1).u32(2).pad_to(2 * SceneSwitches::record_size);
    CHECK_THROWS_AS(SceneSwitches::parse(bad_ring.bytes), FormatError);

    auto bad_state = table_header(1, SceneSwitches::record_size);
    bad_state.u32(1).u32(0).i16(256).pad_to(2 * SceneSwitches::record_size);
    CHECK_THROWS_AS(SceneSwitches::parse(bad_state.bytes), FormatError);
}

TEST_CASE("scene traps: fields are read") {
    auto file = table_header(1, SceneTraps::record_size);
    file.u32(100015).u32(0x3FFE).u32(0).i16(1).i16(264).i16(5).i16(0).u8(8).u8(1).fill(6, 0);
    file.u8(100).u8(50).i16(582).u8(1).fill(3, 0);
    const auto traps = SceneTraps::parse(file.bytes);
    REQUIRE(traps.traps.size() == 1);
    const auto& trap = traps.traps[0];
    CHECK(trap.object.level() == 1);
    CHECK(trap.object.record() == 15);
    CHECK(trap.effects == 0x3FFE);
    CHECK(trap.armed);
    CHECK(trap.treasure == 264);
    CHECK(trap.state == 5);
    CHECK(trap.level == 8);
    CHECK(trap.wears_out);
    CHECK(trap.harmless_chance == 100);
    CHECK(trap.ambush_chance == 50);
    CHECK(trap.ambush_monster == 582);
    CHECK(trap.flags == 1);

    auto unknown_effect = table_header(1, SceneTraps::record_size);
    unknown_effect.u32(1).u32(0x4000).pad_to(2 * SceneTraps::record_size);
    CHECK_THROWS_AS(SceneTraps::parse(unknown_effect.bytes), FormatError);
}

TEST_CASE("scene triggers: fields are read") {
    auto file = table_header(1, SceneTriggers::record_size);
    file.append(trigger_record("@SETASWITCH", 1, 1));
    const auto triggers = SceneTriggers::parse(file.bytes);
    REQUIRE(triggers.triggers.size() == 1);
    const auto& trigger = triggers.triggers[0];
    CHECK(trigger.event == "@SETASWITCH");
    CHECK(trigger.state == 9);
    CHECK(trigger.active);
    CHECK(trigger.repeat == SceneRepeat::Once);
    CHECK(trigger.argument_count == 2);
    CHECK(trigger.condition == SceneTriggers::Condition::Rising);
    CHECK(trigger.arguments[0] == 100005);
    CHECK(trigger.arguments[1] == -4);
    CHECK(trigger.arguments[31] == 0);
}

TEST_CASE("scene triggers: bad records are refused") {
    const auto parse = [](const ByteBuilder& record) {
        auto file = table_header(1, SceneTriggers::record_size);
        file.append(record);
        return SceneTriggers::parse(file.bytes);
    };
    CHECK_THROWS_AS(parse(trigger_record("@X", 3, 0)), FormatError);
    CHECK_THROWS_AS(parse(trigger_record("@X", 0, 3)), FormatError);
    auto cut_short = table_header(1, SceneTriggers::record_size);
    cut_short.append(trigger_record("@X", 0, 0));
    cut_short.bytes.pop_back();
    CHECK_THROWS_AS(SceneTriggers::parse(cut_short.bytes), FormatError);
}

TEST_CASE("event scripts: declarations and code are joined") {
    const auto scripts = EventScripts::parse(door_declarations().bytes(), door_code().bytes);
    REQUIRE(scripts.events.size() == 1);
    const auto& event = scripts.events[0];
    CHECK(event.name == "@OPENIFSTATE");
    CHECK(event.description == "Open a door when a state is set");
    CHECK(event.arguments == std::vector<std::string>{"DOOR", "SPEED", "!STATE"});
    REQUIRE(event.instructions.size() == 4);

    CHECK(event.instructions[0].opcode == EventScripts::JumpIfState);
    CHECK(event.instructions[0].arguments == std::vector<std::uint16_t>{2});
    CHECK(event.instructions[0].jump == 2);
    CHECK(event.instructions[1].opcode == EventScripts::Stop);
    CHECK_FALSE(event.instructions[1].jump.has_value());
    CHECK(event.instructions[2].opcode == 5);
    CHECK(event.instructions[2].queued);
    CHECK(event.instructions[2].arguments == std::vector<std::uint16_t>{0, 1});
    CHECK(event.instructions[3].opcode == EventScripts::End);

    CHECK(scripts.find("@OPENIFSTATE") == &event);
    CHECK(scripts.find("@MISSING") == nullptr);
}

TEST_CASE("event scripts: code that does not fit its declaration is refused") {
    const auto declarations = door_declarations().bytes();

    ByteBuilder jump_into_an_instruction;
    jump_into_an_instruction.u16(4).i16(1).u16(2).u32(12).u16(1).i16(0);
    CHECK_THROWS_AS(EventScripts::parse(declarations, jump_into_an_instruction.bytes), FormatError);

    ByteBuilder undeclared_argument;
    undeclared_argument.u16(8).i16(2).u16(2).u16(3).u16(1).i16(0);
    CHECK_THROWS_AS(EventScripts::parse(declarations, undeclared_argument.bytes), FormatError);

    ByteBuilder wrong_resume_offset;
    wrong_resume_offset.u16(0x8007).i16(1).u16(0).u32(0).u16(1).i16(0);
    CHECK_THROWS_AS(EventScripts::parse(declarations, wrong_resume_offset.bytes), FormatError);

    ByteBuilder no_end;
    no_end.u16(2).i16(0);
    CHECK_THROWS_AS(EventScripts::parse(declarations, no_end.bytes), FormatError);

    auto too_many_events = door_declarations().bytes();
    too_many_events[1] = std::byte{0x10};
    CHECK_THROWS_AS(EventScripts::parse(too_many_events, door_code().bytes), FormatError);
}
