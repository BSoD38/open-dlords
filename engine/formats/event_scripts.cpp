#include "engine/formats/event_scripts.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>
#include <array>

namespace odl::formats {

namespace {

constexpr std::size_t name_size = 42;
constexpr std::uint16_t queued_bit = 0x8000;
constexpr std::array<std::uint16_t, 12> jump_opcodes{3, 4, 30, 43, 44, 50, 51, 60, 67, 81, 85, 106};

std::vector<std::uint32_t> read_u32_table(ByteReader& reader) {
    std::vector<std::uint32_t> values(EventScripts::max_events);
    for (auto& value : values) {
        value = reader.read<std::uint32_t>();
    }
    return values;
}

struct RawInstruction {
    EventScripts::Instruction instruction;
    std::size_t offset = 0;
    std::optional<std::uint32_t> jump_offset;
};

std::vector<EventScripts::Instruction> read_instructions(std::span<const std::byte> code, std::size_t start,
                                                         std::size_t argument_count) {
    ByteReader reader(code);
    reader.seek(start);
    std::vector<RawInstruction> raw;
    for (;;) {
        RawInstruction entry;
        entry.offset = reader.position();
        const auto word = reader.read<std::uint16_t>();
        entry.instruction.queued = (word & queued_bit) != 0;
        entry.instruction.opcode = static_cast<std::uint16_t>(word & ~queued_bit);
        const auto count = reader.read<std::int16_t>();
        if (count < 0 || static_cast<std::size_t>(count) > EventScripts::max_arguments) {
            throw FormatError("event scripts: bad argument count in an instruction");
        }
        for (int i = 0; i < count; ++i) {
            const auto index = reader.read<std::uint16_t>();
            if (index >= argument_count) {
                throw FormatError("event scripts: instruction uses an argument the event does not declare");
            }
            entry.instruction.arguments.push_back(index);
        }
        if (entry.instruction.queued) {
            const auto resume = reader.read<std::uint32_t>();
            if (resume != reader.position()) {
                throw FormatError("event scripts: a queued instruction does not resume at the next one");
            }
        }
        if (EventScripts::has_jump(entry.instruction.opcode)) {
            entry.jump_offset = reader.read<std::uint32_t>();
        }
        const bool last = entry.instruction.opcode == EventScripts::End;
        raw.push_back(std::move(entry));
        if (last) {
            break;
        }
    }

    std::vector<EventScripts::Instruction> instructions;
    instructions.reserve(raw.size());
    for (auto& entry : raw) {
        if (entry.jump_offset) {
            const auto target = std::find_if(raw.begin(), raw.end(),
                                             [&](const RawInstruction& other) { return other.offset == *entry.jump_offset; });
            if (target == raw.end()) {
                throw FormatError("event scripts: jump does not land on an instruction of its event");
            }
            entry.instruction.jump = static_cast<std::size_t>(target - raw.begin());
        }
        instructions.push_back(std::move(entry.instruction));
    }
    return instructions;
}

} // namespace

bool EventScripts::has_jump(std::uint16_t opcode) {
    return std::find(jump_opcodes.begin(), jump_opcodes.end(), opcode) != jump_opcodes.end();
}

const EventScripts::Event* EventScripts::find(std::string_view name) const {
    const auto found = std::find_if(events.begin(), events.end(), [&](const Event& event) { return event.name == name; });
    return found == events.end() ? nullptr : &*found;
}

EventScripts EventScripts::parse(std::span<const std::byte> declarations, std::span<const std::byte> code) {
    ByteReader reader(declarations);
    const auto count = reader.read<std::int32_t>();
    if (count < 0 || static_cast<std::size_t>(count) >= max_events) {
        throw FormatError("event scripts: event count out of range");
    }
    const auto code_offsets = read_u32_table(reader);
    const auto names = reader.read_bytes(max_events * name_size);
    const auto first_arguments = read_u32_table(reader);
    const auto argument_counts = read_u32_table(reader);
    // The game reads no further; what follows describes the events to their editor.
    const auto description_offsets = read_u32_table(reader);
    const auto descriptions = reader.read_bytes(reader.read<std::uint32_t>());
    reader.read<std::uint32_t>();
    const auto argument_names = reader.read_bytes(reader.remaining());
    const std::size_t argument_name_count = argument_names.size() / name_size;

    EventScripts result;
    result.events.reserve(static_cast<std::size_t>(count));
    for (std::size_t i = 0; i < static_cast<std::size_t>(count); ++i) {
        Event event;
        event.name = c_string(names.subspan(i * name_size, name_size));
        if (description_offsets[i] >= descriptions.size()) {
            throw FormatError("event scripts: description outside the text block");
        }
        event.description = c_string(descriptions.subspan(description_offsets[i]));
        const std::size_t first = first_arguments[i];
        const std::size_t argument_count = argument_counts[i];
        if (argument_count > max_arguments || first > argument_name_count || argument_count > argument_name_count - first) {
            throw FormatError("event scripts: arguments outside the name table");
        }
        for (std::size_t k = 0; k < argument_count; ++k) {
            event.arguments.push_back(c_string(argument_names.subspan((first + k) * name_size, name_size)));
        }
        event.instructions = read_instructions(code, code_offsets[i], argument_count);
        result.events.push_back(std::move(event));
    }
    return result;
}

} // namespace odl::formats
