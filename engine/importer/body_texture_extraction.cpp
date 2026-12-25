#include "engine/importer/body_texture_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/attachment_extraction.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace odl::importer {

using data::BodyTextureTable;
using data::TextureSwap;
using formats::FormatError;

namespace {

// The folder that the routine which dresses a creature takes the textures of its variants from.
constexpr std::string_view variant_folder = "grn_texture/monster/";
// The first body of the table of variants.
constexpr std::int32_t first_body_with_variants = 24;
constexpr std::uint32_t names_of_a_slot = 1 + BodyTextureTable::variants_of_a_slot;
constexpr std::uint32_t variant_table_size = 4 * names_of_a_slot * BodyTextureTable::variant_slots;
constexpr std::uint32_t longest_routine = 0x4000;
constexpr std::uint64_t step_limit = 100'000;
// A body that none of the game's tables holds.
constexpr std::uint32_t other_body = 0x7FF0;
// The routine that names a substitute takes two numbers and three places for a text on the stack.
constexpr std::uint32_t naming_stack_bytes = 20;
constexpr std::uint32_t texts_at = 0x60000000;
constexpr std::uint32_t text_room = 0x100;

std::optional<std::string> text_at(const X86Machine& machine, std::uint32_t address) {
    std::string text;
    for (; text.size() <= BodyTextureTable::max_name; ++address) {
        const auto c = static_cast<char>(machine.read(address, 1).front());
        if (c == '\0') {
            return text;
        }
        text.push_back(c);
    }
    return std::nullopt;
}

// What the routine at `entry` names for a kind of armour and a part of a body, for a creature
// that is not of the party: nothing when it is not one that names the texture, the folder and
// the substitute. A routine of the Steam release calls the check of its stack as it leaves.
std::optional<TextureSwap> named_by(const PeImage& image, std::uint32_t entry, std::uint32_t body,
                                    std::uint32_t kind, std::uint32_t part) {
    try {
        X86Machine machine(image);
        machine.map(texts_at, 3 * text_room);
        machine.set_reg(X86Machine::ECX, body);
        machine.set_reg(X86Machine::EDX, 0);
        const auto stack = machine.reg(X86Machine::ESP) - naming_stack_bytes;
        machine.set_reg(X86Machine::ESP, stack);
        machine.write_u32(stack, kind);
        machine.write_u32(stack + 4, part);
        for (std::uint32_t text = 0; text < 3; ++text) {
            machine.write_u32(stack + 8 + 4 * text, texts_at + text * text_room);
        }
        machine.call(entry, step_limit);
        const auto original = text_at(machine, texts_at);
        const auto folder = text_at(machine, texts_at + text_room);
        const auto substitute = text_at(machine, texts_at + 2 * text_room);
        if (!original || !folder || !substitute || original->empty() || substitute->empty() ||
            !BodyTextureTable::valid_name(*original) || !BodyTextureTable::valid_name(*substitute) ||
            !BodyTextureTable::valid_folder(*folder)) {
            return std::nullopt;
        }
        return TextureSwap{*original, *folder, *substitute};
    } catch (const FormatError&) {
        return std::nullopt;
    }
}

std::optional<BodyTextureTable::ArmourSet> armour_named_by(const PeImage& image, std::uint32_t entry,
                                                           std::uint32_t body) {
    BodyTextureTable::ArmourSet set;
    for (std::uint32_t kind = 1; kind <= BodyTextureTable::armour_kinds; ++kind) {
        for (std::uint32_t part = 0; part < BodyTextureTable::armour_parts; ++part) {
            auto named = named_by(image, entry, body, kind, part);
            if (!named) {
                return std::nullopt;
            }
            set[kind - 1][part] = std::move(*named);
        }
    }
    return set;
}

void read_armour(const PeImage& image, const X86Flow& dresser, std::size_t body_count, BodyTextureTable& table) {
    auto candidates = dresser.call_targets;
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    std::optional<std::uint32_t> naming;
    for (const auto entry : candidates) {
        try {
            if (x86_read_routine(image, entry).stack_release != naming_stack_bytes) {
                continue;
            }
        } catch (const FormatError&) {
            continue;
        }
        if (!armour_named_by(image, entry, other_body)) {
            continue;
        }
        if (naming) {
            throw FormatError("body textures: more than one routine names the textures of a kind of armour");
        }
        naming = entry;
    }
    if (!naming) {
        throw FormatError("body textures: no routine in the executable names the textures of a kind of armour");
    }
    const auto set_of = [&](std::uint32_t body) {
        const auto set = armour_named_by(image, *naming, body);
        if (!set) {
            throw FormatError("body textures: a body without textures of armour");
        }
        const auto found = std::find(table.armour_sets.begin(), table.armour_sets.end(), *set);
        if (found == table.armour_sets.end() && table.armour_sets.size() == BodyTextureTable::max_armour_sets) {
            throw FormatError("body textures: more kinds of bodies than the importer takes");
        }
        const auto number = static_cast<std::uint16_t>(found - table.armour_sets.begin());
        if (found == table.armour_sets.end()) {
            table.armour_sets.push_back(*set);
        }
        return number;
    };
    table.armour_set_of_other_bodies = set_of(other_body);
    for (std::size_t body = 0; body < body_count; ++body) {
        table.armour_set_of.push_back(set_of(static_cast<std::uint32_t>(body)));
    }
}

std::optional<std::uint32_t> number_at(const PeImage& image, std::uint32_t address) {
    if (image.section_at(address) == nullptr || image.section_at(address + 3) == nullptr) {
        return std::nullopt;
    }
    std::uint32_t number = 0;
    for (std::uint32_t i = 0; i < 4; ++i) {
        number |= std::uint32_t{image.byte_at(address + i)} << (8 * i);
    }
    return number;
}

// The name that an entry of a table points to, which can be no name at all.
std::optional<std::string> name_at(const PeImage& image, std::uint32_t entry) {
    const auto pointer = number_at(image, entry);
    if (!pointer) {
        return std::nullopt;
    }
    std::string name;
    for (auto address = *pointer; name.size() <= BodyTextureTable::max_name; ++address) {
        if (image.section_at(address) == nullptr) {
            return std::nullopt;
        }
        const auto c = static_cast<char>(image.byte_at(address));
        if (c == '\0') {
            return BodyTextureTable::valid_name(name) ? std::optional(name) : std::nullopt;
        }
        name.push_back(c);
    }
    return std::nullopt;
}

bool mentioned_by(const PeImage& image, std::uint32_t routine, std::string_view text) {
    for (const auto address : find_text(image, text)) {
        for (const auto& section : image.sections()) {
            if (!section.executable) {
                continue;
            }
            const auto mentions = mentions_of(image, section, address);
            if (std::any_of(mentions.begin(), mentions.end(), [routine](std::uint32_t mention) {
                    return mention >= routine && mention - routine < longest_routine;
                })) {
                return true;
            }
        }
    }
    return false;
}

// The routine that dresses a creature picks a variant's texture from a table of names with a
// register, and goes through the table of one body until it comes to the table's end: the
// table holds those of one body after another, each slot's texture before its substitutes.
void read_variants(const PeImage& image, std::uint32_t routine, const X86Flow& dresser, BodyTextureTable& table) {
    if (!mentioned_by(image, routine, variant_folder)) {
        throw FormatError("body textures: the routine that dresses a creature names no folder of variants");
    }
    table.variant_folder = variant_folder;
    for (const auto start : dresser.indexed_tables) {
        const auto* section = image.section_at(start);
        const auto first = name_at(image, start);
        if (section == nullptr || section->executable || !first || first->empty()) {
            continue;
        }
        std::optional<std::uint32_t> end;
        for (const auto compared : dresser.compared_numbers) {
            if (compared > start && (compared - start) % variant_table_size == 0 &&
                image.section_at(compared - 1) == section && (!end || compared < *end)) {
                end = compared;
            }
        }
        if (!end) {
            continue;
        }
        for (auto at = start; at < *end; at += variant_table_size) {
            BodyTextureTable::Variants variants;
            variants.body = first_body_with_variants + static_cast<std::int32_t>((at - start) / variant_table_size);
            for (std::uint32_t slot = 0; slot < BodyTextureTable::variant_slots; ++slot) {
                const auto names = at + 4 * names_of_a_slot * slot;
                const auto original = name_at(image, names);
                if (!original) {
                    throw FormatError("body textures: a variant without a texture's name");
                }
                variants.slots[slot].original = *original;
                for (std::uint32_t variant = 0; variant < BodyTextureTable::variants_of_a_slot; ++variant) {
                    const auto substitute = name_at(image, names + 4 * (1 + variant));
                    if (!substitute) {
                        throw FormatError("body textures: a variant without a substitute's name");
                    }
                    variants.slots[slot].substitutes[variant] = *substitute;
                }
            }
            table.variants.push_back(std::move(variants));
        }
        return;
    }
    throw FormatError("body textures: the routine that dresses a creature reads no table of variants");
}

} // namespace

BodyTextureTable extract_body_textures(const PeImage& image, std::size_t body_count) {
    if (body_count > BodyTextureTable::max_bodies) {
        throw FormatError("body textures: more bodies than the importer takes");
    }
    const auto routine = dress_routine(image);
    const auto dresser = x86_follow_routine(image, routine);
    BodyTextureTable table;
    read_armour(image, dresser, body_count, table);
    read_variants(image, routine, dresser, table);
    return table;
}

} // namespace odl::importer
