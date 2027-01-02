#include "engine/importer/effect_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace odl::importer {

using data::EffectTable;
using data::EmitterKind;
using formats::FormatError;

namespace {

constexpr std::string_view unloaded_message = "ERROR: EFXCACHE GetItemData( %d ) == NULL";
constexpr std::uint32_t max_mention_from_entry = 0x400;
constexpr std::uint64_t naming_step_limit = 10'000;
constexpr std::uint32_t text_at = 0x7E000000;
constexpr std::uint32_t text_room = 0x200;
// How many numbers are tried to recognise the routine that names the textures, and how many of them it must
// name.
constexpr std::uint32_t max_number_tried = 16;
constexpr std::uint32_t numbers_to_name = 8;

// A kind's record in the game's memory.
constexpr std::uint32_t record_size = 0x60;
constexpr std::size_t min_instructions = 2 * record_size / 4;
constexpr std::uint64_t set_up_step_limit = 1'000'000;
constexpr std::uint32_t min_kinds = 2;

// A routine that names the file of an effect texture, and the registers it takes the number of
// the texture and the buffer for the path in: they differ between the releases.
struct Naming {
    std::uint32_t entry = 0;
    X86Machine::Register number = X86Machine::ECX;
    X86Machine::Register text = X86Machine::EDX;
};

constexpr std::array<std::array<X86Machine::Register, 2>, 6> argument_registers{{
    {X86Machine::ECX, X86Machine::EDX},
    {X86Machine::EAX, X86Machine::ECX},
    {X86Machine::EAX, X86Machine::EDX},
    {X86Machine::ECX, X86Machine::EAX},
    {X86Machine::EDX, X86Machine::EAX},
    {X86Machine::EDX, X86Machine::ECX},
}};

// The path the routine writes for a number, with forward slashes.
std::optional<std::string> read_texture_name(const PeImage& image, const Naming& naming, std::uint32_t number) {
    try {
        X86Machine machine(image);
        machine.map(text_at, text_room);
        for (const auto other : {X86Machine::EAX, X86Machine::ECX, X86Machine::EDX}) {
            machine.set_reg(other, 0);
        }
        machine.set_reg(naming.number, number);
        machine.set_reg(naming.text, text_at);
        machine.call(naming.entry, naming_step_limit);
        if (auto path = machine.text(text_at, text_room - 1)) {
            std::replace(path->begin(), path->end(), '\\', '/');
            return EffectTable::valid_texture(*path) ? path : std::nullopt;
        }
    } catch (const FormatError&) {
    }
    return std::nullopt;
}

std::optional<Naming> naming_at(const PeImage& image, std::uint32_t entry) {
    for (const auto& registers : argument_registers) {
        const Naming naming{entry, registers[0], registers[1]};
        std::uint32_t named = 0;
        for (std::uint32_t number = 1; number <= max_number_tried; ++number) {
            named += read_texture_name(image, naming, number) ? 1 : 0;
        }
        if (named >= numbers_to_name) {
            return naming;
        }
    }
    return std::nullopt;
}

std::optional<Naming> naming_routine(const PeImage& image) {
    for (const auto& mention : find_mentions(image, find_text(image, unloaded_message), max_mention_from_entry)) {
        const auto keeper = x86_follow_routine(image, mention.entry);
        for (const auto called : keeper.call_targets) {
            if (const auto naming = naming_at(image, called)) {
                return naming;
            }
        }
    }
    return std::nullopt;
}

std::vector<std::string> find_texture_names(const PeImage& image, const Naming& routine) {
    std::vector<std::string> textures(EffectTable::max_textures);
    std::size_t count = 0;
    for (std::uint32_t number = 0; number < textures.size(); ++number) {
        if (auto path = read_texture_name(image, routine, number)) {
            textures[number] = std::move(*path);
            count = number + 1;
        }
    }
    textures.resize(count);
    return textures;
}

float as_float(std::uint32_t bits) {
    return std::bit_cast<float>(bits);
}

EmitterKind kind_at(const X86Machine& memory, std::uint32_t record) {
    const auto number = [&](std::uint32_t offset) { return memory.read_u32(record + offset); };
    const auto integer = [&](std::uint32_t offset) { return static_cast<std::int32_t>(number(offset)); };
    EmitterKind kind;
    kind.flags = number(0x04);
    kind.max_particles = number(0x08);
    kind.direction = {as_float(number(0x0C)), as_float(number(0x10)), as_float(number(0x14))};
    kind.spread = integer(0x18);
    kind.jitter = integer(0x1C);
    kind.seconds = as_float(number(0x20));
    kind.gravity = as_float(number(0x24));
    kind.interval = as_float(number(0x28));
    kind.phase_seconds = {as_float(number(0x2C)), as_float(number(0x30)), as_float(number(0x34))};
    kind.speed = integer(0x38);
    kind.speed_range = integer(0x3C);
    kind.size = integer(0x40);
    kind.size_range = integer(0x44);
    if (const auto next = integer(0x48); next != -1) {
        if (next < 0 || next >= 0xFFFF) {
            throw FormatError("effects: a kind of emitter that is followed by one the importer cannot number");
        }
        kind.next = static_cast<std::uint16_t>(next);
    }
    for (std::uint32_t slot = 0; slot < EmitterKind::max_textures; ++slot) {
        const auto texture = integer(0x50 + 4 * slot);
        if (texture == -1) {
            break;
        }
        if (texture < 0 || texture >= 0xFFFF) {
            throw FormatError("effects: a kind of emitter with a texture the importer cannot number");
        }
        kind.textures.push_back(static_cast<std::uint16_t>(texture));
    }
    switch (number(0x5C)) {
    case 0: kind.blend = EmitterKind::Blend::Additive; break;
    case 1: kind.blend = EmitterKind::Blend::Alpha; break;
    case 2: kind.blend = EmitterKind::Blend::Multiply; break;
    default: throw FormatError("effects: a kind of emitter that blends in a way the importer does not know");
    }
    return kind;
}

// The kinds that the routine at `entry` sets up: records whose first number is their index in the table.
// Empty if it sets up no such table.
std::vector<EmitterKind> find_emitter_kinds(const PeImage& image, std::uint32_t entry) {
    try {
        X86Machine machine(image);
        std::map<std::uint32_t, std::uint32_t> stored;
        machine.watch_stores([&](std::uint32_t address, std::uint32_t value) { stored[address] = value; });
        machine.call(entry, set_up_step_limit);
        std::uint32_t table = 0;
        std::uint32_t count = 0;
        for (const auto& [address, value] : stored) {
            std::uint32_t run = 0;
            for (auto record = stored.find(address); record != stored.end() && record->second == run;
                 record = stored.find(address + run * record_size)) {
                ++run;
            }
            if (value == 0 && run > count) {
                table = address;
                count = run;
            }
        }
        if (count < min_kinds || count > EffectTable::max_emitters) {
            return {};
        }
        std::vector<EmitterKind> kinds;
        for (std::uint32_t i = 0; i < count; ++i) {
            kinds.push_back(kind_at(machine, table + i * record_size));
        }
        return kinds;
    } catch (const FormatError&) {
        return {};
    }
}

// Returns the longest table found, because an unrelated routine can store two numbers that look like the
// start of a table.
std::vector<EmitterKind> emitter_kinds(const PeImage& image) {
    std::vector<EmitterKind> longest;
    for (const auto& section : image.sections()) {
        if (!section.executable) {
            continue;
        }
        for (const auto entry : call_targets_in(image, section)) {
            const auto flow = x86_follow_routine(image, entry);
            if (!flow.complete || !flow.call_targets.empty() || !flow.compared_numbers.empty() ||
                flow.instructions < min_instructions) {
                continue;
            }
            if (auto kinds = find_emitter_kinds(image, entry); kinds.size() > longest.size()) {
                longest = std::move(kinds);
            }
        }
    }
    return longest;
}

} // namespace

EffectTable extract_effects(const PeImage& image) {
    EffectTable table;
    const auto naming = naming_routine(image);
    if (!naming) {
        throw FormatError("effects: no routine in the executable names the file of an effect texture");
    }
    table.textures = find_texture_names(image, *naming);
    table.emitters = emitter_kinds(image);
    if (table.emitters.empty()) {
        throw FormatError("effects: no routine in the executable sets up the kinds of particle emitter");
    }
    for (const auto& kind : table.emitters) {
        if ((kind.next && *kind.next >= table.emitters.size()) ||
            std::any_of(kind.textures.begin(), kind.textures.end(),
                        [&](std::uint16_t texture) { return texture >= table.textures.size(); })) {
            throw FormatError("effects: a kind of emitter with a texture or a next kind that the game does not have");
        }
    }
    return table;
}

} // namespace odl::importer
