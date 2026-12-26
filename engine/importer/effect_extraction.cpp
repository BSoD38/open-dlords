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
constexpr std::uint32_t farthest_mention_from_entry = 0x400;
constexpr std::uint64_t naming_step_limit = 10'000;
constexpr std::uint32_t text_at = 0x7E000000;
constexpr std::uint32_t text_room = 0x200;
// Numbers tried to tell the routine that names the textures from the others.
constexpr std::uint32_t numbers_tried = 16;
constexpr std::uint32_t numbers_to_name = 8;

// A kind's record in the game's memory.
constexpr std::uint32_t record_size = 0x60;
constexpr std::size_t fewest_instructions = 2 * record_size / 4;
constexpr std::uint64_t set_up_step_limit = 1'000'000;
constexpr std::uint32_t fewest_kinds = 2;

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
std::optional<std::string> named_by(const PeImage& image, const Naming& naming, std::uint32_t number) {
    try {
        X86Machine machine(image);
        machine.map(text_at, text_room);
        for (const auto other : {X86Machine::EAX, X86Machine::ECX, X86Machine::EDX}) {
            machine.set_reg(other, 0);
        }
        machine.set_reg(naming.number, number);
        machine.set_reg(naming.text, text_at);
        machine.call(naming.entry, naming_step_limit);
        std::string path;
        for (std::uint32_t address = text_at; address < text_at + text_room; ++address) {
            const auto c = static_cast<char>(machine.read(address, 1).front());
            if (c == '\0') {
                return EffectTable::valid_texture(path) ? std::optional(path) : std::nullopt;
            }
            path.push_back(c == '\\' ? '/' : c);
        }
    } catch (const FormatError&) {
    }
    return std::nullopt;
}

std::optional<Naming> naming_at(const PeImage& image, std::uint32_t entry) {
    for (const auto& registers : argument_registers) {
        const Naming naming{entry, registers[0], registers[1]};
        std::uint32_t named = 0;
        for (std::uint32_t number = 1; number <= numbers_tried; ++number) {
            named += named_by(image, naming, number) ? 1 : 0;
        }
        if (named >= numbers_to_name) {
            return naming;
        }
    }
    return std::nullopt;
}

std::optional<Naming> naming_routine(const PeImage& image) {
    for (const auto message : find_text(image, unloaded_message)) {
        for (const auto& section : image.sections()) {
            if (!section.executable) {
                continue;
            }
            for (const auto mention : mentions_of(image, section, message)) {
                for (const auto keeper : call_targets_up_to(image, section, mention)) {
                    if (mention - keeper > farthest_mention_from_entry) {
                        break;
                    }
                    X86Flow flow;
                    try {
                        flow = x86_follow_routine(image, keeper);
                    } catch (const FormatError&) {
                        continue;
                    }
                    for (const auto called : flow.call_targets) {
                        if (const auto naming = naming_at(image, called)) {
                            return naming;
                        }
                    }
                }
            }
        }
    }
    return std::nullopt;
}

std::vector<std::string> textures_named_by(const PeImage& image, const Naming& routine) {
    std::vector<std::string> textures(EffectTable::max_textures);
    std::size_t count = 0;
    for (std::uint32_t number = 0; number < textures.size(); ++number) {
        if (auto path = named_by(image, routine, number)) {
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
    const auto whole = [&](std::uint32_t offset) { return static_cast<std::int32_t>(number(offset)); };
    EmitterKind kind;
    kind.flags = number(0x04);
    kind.max_particles = number(0x08);
    kind.direction = {as_float(number(0x0C)), as_float(number(0x10)), as_float(number(0x14))};
    kind.spread = whole(0x18);
    kind.jitter = whole(0x1C);
    kind.seconds = as_float(number(0x20));
    kind.gravity = as_float(number(0x24));
    kind.interval = as_float(number(0x28));
    kind.phase_seconds = {as_float(number(0x2C)), as_float(number(0x30)), as_float(number(0x34))};
    kind.speed = whole(0x38);
    kind.speed_range = whole(0x3C);
    kind.size = whole(0x40);
    kind.size_range = whole(0x44);
    if (const auto next = whole(0x48); next != -1) {
        if (next < 0 || next >= 0xFFFF) {
            throw FormatError("effects: a kind of emitter that is followed by one the importer cannot number");
        }
        kind.next = static_cast<std::uint16_t>(next);
    }
    for (std::uint32_t slot = 0; slot < EmitterKind::max_textures; ++slot) {
        const auto texture = whole(0x50 + 4 * slot);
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

// The kinds that the routine at `entry` sets up: records whose first number is their place in
// the table. Empty when it sets up no such table.
std::vector<EmitterKind> kinds_set_up_by(const PeImage& image, std::uint32_t entry) {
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
        if (count < fewest_kinds || count > EffectTable::max_emitters) {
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

// A routine that happens to store two numbers that look like the start of a table is no match
// for the routine that sets up the game's: the longest table found is the one.
std::vector<EmitterKind> emitter_kinds(const PeImage& image) {
    std::vector<EmitterKind> longest;
    for (const auto& section : image.sections()) {
        if (!section.executable) {
            continue;
        }
        for (const auto entry : call_targets_in(image, section)) {
            X86Flow flow;
            try {
                flow = x86_follow_routine(image, entry);
            } catch (const FormatError&) {
                continue;
            }
            if (!flow.whole || !flow.call_targets.empty() || !flow.compared_numbers.empty() ||
                flow.instructions < fewest_instructions) {
                continue;
            }
            if (auto kinds = kinds_set_up_by(image, entry); kinds.size() > longest.size()) {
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
    table.textures = textures_named_by(image, *naming);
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
