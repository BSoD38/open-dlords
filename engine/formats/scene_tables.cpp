#include "engine/formats/scene_tables.h"

#include "engine/formats/level_reading.h"

#include <string>

namespace odl::formats {

namespace {

// Record 0 holds the count. Files may be cut after it when empty, or carry
// leftover bytes after the counted records.
std::vector<ByteReader> counted_records(std::span<const std::byte> data, std::size_t record_size, std::size_t max_count,
                                        const char* table) {
    ByteReader header(data);
    const std::size_t count = header.read<std::uint32_t>();
    if (count > max_count) {
        throw FormatError(std::string(table) + ": too many records");
    }
    if (count != 0 && data.size() / record_size < count + 1) {
        throw FormatError(std::string(table) + ": file is shorter than its record count");
    }
    std::vector<ByteReader> records;
    records.reserve(count);
    for (std::size_t number = 1; number <= count; ++number) {
        records.emplace_back(data.subspan(number * record_size, record_size));
    }
    return records;
}

bool read_bool(ByteReader& reader) {
    return reader.read<std::uint8_t>() != 0;
}

std::int16_t read_state(ByteReader& reader, const char* table) {
    const auto state = reader.read<std::int16_t>();
    if (state < 0 || static_cast<std::size_t>(state) >= scene_state_count) {
        throw FormatError(std::string(table) + ": state flag outside the segment's flags");
    }
    return state;
}

SceneRepeat read_repeat(ByteReader& reader, const char* table) {
    const auto repeat = reader.read<std::uint8_t>();
    if (repeat > static_cast<std::uint8_t>(SceneRepeat::OncePerPartyMember)) {
        throw FormatError(std::string(table) + ": unknown repeat mode");
    }
    return static_cast<SceneRepeat>(repeat);
}

} // namespace

SceneBounds SceneBounds::parse(std::span<const std::byte> data) {
    constexpr auto table = "scene bounds";
    SceneBounds result;
    for (auto& reader : counted_records(data, record_size, max_areas, table)) {
        Area area;
        area.state = read_state(reader, table);
        area.level = reader.read<std::int16_t>();
        if (area.level < terrain || area.level > scene_max_level) {
            throw FormatError("scene bounds: level slot out of range");
        }
        area.trigger = reader.read<std::int16_t>();
        area.active = read_bool(reader);
        reader.read<std::uint8_t>();
        area.repeat = read_repeat(reader, table);
        const auto watch = reader.read<std::uint8_t>();
        if (watch > static_cast<std::uint8_t>(Watch::WholeParty)) {
            throw FormatError("scene bounds: unknown watch mode");
        }
        area.watch = static_cast<Watch>(watch);
        area.min = read_vec3(reader);
        area.max = read_vec3(reader);
        area.creature.value = reader.read<std::uint32_t>();
        result.areas.push_back(area);
    }
    return result;
}

SceneSpecials SceneSpecials::parse(std::span<const std::byte> data) {
    constexpr auto table = "scene specials";
    SceneSpecials result;
    for (auto& reader : counted_records(data, record_size, max_specials, table)) {
        Special special;
        special.state = read_state(reader, table);
        special.level = reader.read<std::int16_t>();
        special.trigger = reader.read<std::int16_t>();
        const auto kind = reader.read<std::uint8_t>();
        if (kind > static_cast<std::uint8_t>(Kind::PartyItem)) {
            throw FormatError("scene specials: unknown kind");
        }
        special.kind = static_cast<Kind>(kind);
        special.active = read_bool(reader);
        reader.read<std::uint8_t>();
        special.once = read_bool(reader);
        for (auto& value : special.values) {
            value = reader.read<std::uint32_t>();
        }
        result.specials.push_back(special);
    }
    return result;
}

SceneSwitches SceneSwitches::parse(std::span<const std::byte> data) {
    constexpr auto table = "scene switches";
    SceneSwitches result;
    const auto records = counted_records(data, record_size, max_switches, table);
    for (auto reader : records) {
        Switch entry;
        entry.object.value = reader.read<std::uint32_t>();
        entry.next = reader.read<std::uint32_t>();
        if (entry.next > records.size()) {
            throw FormatError("scene switches: ring points past the last switch");
        }
        entry.target = reader.read<std::int16_t>();
        if (entry.target >= 0 && static_cast<std::size_t>(entry.target) >= scene_state_count) {
            throw FormatError("scene switches: state flag outside the segment's flags");
        }
        entry.sound = reader.read<std::int16_t>();
        entry.key = reader.read<std::int16_t>();
        reader.read<std::int16_t>();
        const auto kind = reader.read<std::uint8_t>();
        if (kind > 1) {
            throw FormatError("scene switches: unknown kind");
        }
        entry.level_part = kind == 1;
        entry.flags = reader.read<std::uint8_t>();
        entry.enabled = read_bool(reader);
        entry.on = read_bool(reader);
        entry.once = read_bool(reader);
        result.switches.push_back(entry);
    }
    return result;
}

SceneTraps SceneTraps::parse(std::span<const std::byte> data) {
    constexpr auto table = "scene traps";
    SceneTraps result;
    for (auto& reader : counted_records(data, record_size, max_traps, table)) {
        Trap trap;
        trap.object.value = reader.read<std::uint32_t>();
        trap.effects = reader.read<std::uint32_t>();
        if (trap.effects >> effect_count != 0) {
            throw FormatError("scene traps: unknown effect bit");
        }
        reader.read<std::uint32_t>();
        const auto status = reader.read<std::int16_t>();
        if (status < 0 || status > 1) {
            throw FormatError("scene traps: unknown status");
        }
        trap.armed = status == 1;
        trap.treasure = reader.read<std::int16_t>();
        trap.state = read_state(reader, table);
        reader.read<std::int16_t>();
        trap.level = reader.read<std::int8_t>();
        trap.wears_out = read_bool(reader);
        reader.read_bytes(6);
        trap.harmless_chance = reader.read<std::int8_t>();
        trap.ambush_chance = reader.read<std::int8_t>();
        trap.ambush_monster = reader.read<std::int16_t>();
        trap.flags = reader.read<std::uint8_t>();
        result.traps.push_back(trap);
    }
    return result;
}

SceneTriggers SceneTriggers::parse(std::span<const std::byte> data) {
    constexpr auto table = "scene triggers";
    constexpr std::size_t name_size = 40;
    SceneTriggers result;
    for (auto& reader : counted_records(data, record_size, max_triggers, table)) {
        Trigger trigger;
        trigger.event = c_string(reader.read_bytes(name_size));
        // Code offset and event number, skipped: the game looks both up by name.
        reader.read_bytes(6);
        trigger.state = read_state(reader, table);
        trigger.active = read_bool(reader);
        reader.read<std::uint8_t>();
        trigger.repeat = read_repeat(reader, table);
        trigger.argument_count = reader.read<std::uint8_t>();
        if (trigger.argument_count > max_arguments) {
            throw FormatError("scene triggers: too many arguments");
        }
        const auto condition = reader.read<std::uint8_t>();
        if (condition > static_cast<std::uint8_t>(Condition::Falling)) {
            throw FormatError("scene triggers: unknown condition");
        }
        trigger.condition = static_cast<Condition>(condition);
        reader.read_bytes(3);
        for (auto& argument : trigger.arguments) {
            argument = reader.read<std::int32_t>();
        }
        result.triggers.push_back(trigger);
    }
    return result;
}

} // namespace odl::formats
