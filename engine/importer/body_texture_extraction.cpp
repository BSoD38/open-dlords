#include "engine/importer/body_texture_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/attachment_extraction.h"
#include "engine/importer/code.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_decode.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace odl::importer {

using data::BodyTextureTable;
using data::Look;
using data::TextureSwap;
using formats::FormatError;

namespace {

// The folder that the routine which dresses a creature takes the textures of its variants from.
constexpr std::string_view variant_folder = "grn_texture/monster/";
constexpr std::int32_t first_body_type_with_variants = 24;
constexpr std::uint32_t names_per_slot = 1 + BodyTextureTable::variants_per_slot;
constexpr std::uint32_t variant_table_size = 4 * names_per_slot * BodyTextureTable::variant_slots;
constexpr std::uint32_t max_routine_size = 0x4000;
constexpr std::uint64_t step_limit = 100'000;
// A body type that is in none of the game's tables.
constexpr std::uint32_t other_body_type = 0x7FF0;
// The routine that names a substitute takes two numbers and three text buffer pointers on the stack.
constexpr std::uint32_t naming_stack_bytes = 20;
constexpr std::uint32_t texts_at = 0x60000000;
constexpr std::uint32_t text_room = 0x100;
// The routine that names the textures of a head takes a body type, a skin and a colour of hair on the
// stack, and the one that replaces a texture the texture's name.
constexpr std::uint32_t head_stack_bytes = 12;
constexpr std::uint32_t replacing_stack_bytes = 4;
constexpr std::uint64_t head_step_limit = 1'000'000;
// The format string that the game builds the path of a substitute texture with.
constexpr std::string_view path_format = "%s%s.bmp";

// Runs the routine at `entry` for a kind of armour, a part of a body and a skin (0 for a creature outside
// the player) and returns the texture it names, the folder and the substitute. Returns nothing if `entry` is not a
// routine that names these. The routine of the Steam release calls its stack check as it returns.
std::optional<TextureSwap> read_texture_swap(const PeImage& image, std::uint32_t entry, std::uint32_t body_type,
                                             std::uint32_t kind, std::uint32_t part, std::uint32_t skin = 0) {
    try {
        X86Machine machine(image);
        machine.map(texts_at, 3 * text_room);
        machine.set_reg(X86Machine::ECX, body_type);
        machine.set_reg(X86Machine::EDX, skin);
        const auto stack = machine.reg(X86Machine::ESP) - naming_stack_bytes;
        machine.set_reg(X86Machine::ESP, stack);
        machine.write_u32(stack, kind);
        machine.write_u32(stack + 4, part);
        for (std::uint32_t text = 0; text < 3; ++text) {
            machine.write_u32(stack + 8 + 4 * text, texts_at + text * text_room);
        }
        machine.call(entry, step_limit);
        const auto original = machine.text(texts_at, BodyTextureTable::max_name);
        const auto folder = machine.text(texts_at + text_room, BodyTextureTable::max_name);
        const auto substitute = machine.text(texts_at + 2 * text_room, BodyTextureTable::max_name);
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
                                                           std::uint32_t body_type) {
    BodyTextureTable::ArmourSet set;
    for (std::uint32_t kind = 1; kind <= BodyTextureTable::armour_kinds; ++kind) {
        for (std::uint32_t part = 0; part < BodyTextureTable::armour_parts; ++part) {
            auto named = read_texture_swap(image, entry, body_type, kind, part);
            if (!named) {
                return std::nullopt;
            }
            set[kind - 1][part] = std::move(*named);
        }
    }
    return set;
}

// Reads the armour textures and returns the routine that names them.
std::uint32_t read_armour(const PeImage& image, const X86Flow& dresser, std::size_t body_type_count,
                          BodyTextureTable& table) {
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
        if (!armour_named_by(image, entry, other_body_type)) {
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
    const auto set_of = [&](std::uint32_t body_type) {
        const auto set = armour_named_by(image, *naming, body_type);
        if (!set) {
            throw FormatError("body textures: a body type without textures of armour");
        }
        const auto found = std::find(table.armour_sets.begin(), table.armour_sets.end(), *set);
        if (found == table.armour_sets.end() && table.armour_sets.size() == BodyTextureTable::max_armour_sets) {
            throw FormatError("body textures: more kinds of body types than the importer takes");
        }
        const auto number = static_cast<std::uint16_t>(found - table.armour_sets.begin());
        if (found == table.armour_sets.end()) {
            table.armour_sets.push_back(*set);
        }
        return number;
    };
    table.armour_set_of_other_body_types = set_of(other_body_type);
    for (std::size_t body_type = 0; body_type < body_type_count; ++body_type) {
        table.armour_set_of.push_back(set_of(static_cast<std::uint32_t>(body_type)));
    }
    return *naming;
}

// The texture swaps that the routine at `entry` makes on the head of a player character, in the game's order.
// Returns nothing if `entry` does not name textures this way. Every routine it calls is replaced. The call
// that gets the format of a path supplies the folder and the substitute, and a call with one stack argument
// supplies the name of the texture to replace. The game only renames what changed since the last time, so a
// different look is applied first.
std::optional<std::vector<TextureSwap>> head_named_by(Code& code, std::uint32_t entry, std::uint32_t body_type,
                                                      std::uint32_t skin, std::uint32_t colour) {
    const auto text_at = [](const X86Machine& machine, std::uint32_t pointer) {
        return machine.pointed_text(pointer, BodyTextureTable::max_name);
    };
    try {
        X86Machine machine(code.image());
        machine.map(texts_at, text_room);
        std::vector<TextureSwap> swaps;
        TextureSwap named;
        bool is_valid = true;
        bool kept = false;
        machine.replace_calls([&](X86Machine& m, std::uint32_t target) {
            const auto stack = m.reg(X86Machine::ESP);
            const auto release = code.stack_release_of(target);
            if (m.pointed_text(stack + 4, path_format.size()) == path_format) {
                named.folder = text_at(m, stack + 8).value_or("");
                named.substitute = text_at(m, stack + 12).value_or("");
            } else if (release == replacing_stack_bytes) {
                named.original = text_at(m, stack).value_or("");
                is_valid = is_valid && !named.original.empty() && !named.substitute.empty() &&
                           BodyTextureTable::valid_name(named.original) &&
                           BodyTextureTable::valid_name(named.substitute) &&
                           BodyTextureTable::valid_folder(named.folder);
                if (kept) {
                    swaps.push_back(std::exchange(named, {}));
                }
            } else if (release != 0) {
                is_valid = false;
            }
            m.set_reg(X86Machine::ESP, stack + release);
            // The return value expected from a routine that loads an image.
            m.set_reg(X86Machine::EAX, texts_at);
            return true;
        });
        const auto name = [&](std::uint32_t skin_number, std::uint32_t colour_number) {
            const auto stack = machine.reg(X86Machine::ESP) - head_stack_bytes;
            machine.set_reg(X86Machine::ESP, stack);
            machine.write_u32(stack, body_type);
            machine.write_u32(stack + 4, skin_number);
            machine.write_u32(stack + 8, colour_number);
            machine.set_reg(X86Machine::ECX, 0);
            machine.set_reg(X86Machine::EDX, texts_at);
            machine.call(entry, head_step_limit);
        };
        name(static_cast<std::uint32_t>((skin + 1) % Look::skins),
             static_cast<std::uint32_t>((colour + 1) % Look::hair_colours));
        kept = true;
        name(skin, colour);
        return is_valid ? std::optional(swaps) : std::nullopt;
    } catch (const FormatError&) {
        return std::nullopt;
    }
}

// The textures of the body types that a player character can have. The routine that dresses a player and the one that
// dresses the figure of the screen on which a character is made both call the routine that names the textures of
// armour, and both call one that names those of the head.
void read_players(Code& code, std::uint32_t dresser, std::uint32_t naming, std::size_t body_type_count,
                  BodyTextureTable& table) {
    std::optional<std::set<std::uint32_t>> shared;
    for (const auto& [caller, calls] : code.callers_of(naming)) {
        if (caller == dresser) {
            continue;
        }
        const auto called = code.routines_called_by(caller);
        std::set<std::uint32_t> kept;
        for (const auto routine : called) {
            if (!shared || shared->contains(routine)) {
                kept.insert(routine);
            }
        }
        shared = std::move(kept);
    }
    std::vector<std::uint32_t> candidates;
    for (const auto routine : shared.value_or(std::set<std::uint32_t>{})) {
        if (code.stack_release_of(routine) == head_stack_bytes) {
            candidates.push_back(routine);
        }
    }
    const auto& image = code.image();
    std::optional<std::uint32_t> head;
    for (const auto entry : candidates) {
        for (std::size_t body_type = 0; body_type < body_type_count; ++body_type) {
            const auto named = head_named_by(code, entry, static_cast<std::uint32_t>(body_type), 0, 0);
            if (!named) {
                break;
            }
            if (named->empty()) {
                continue;
            }
            if (head) {
                throw FormatError("body textures: more than one routine names the textures of a player's head");
            }
            head = entry;
            break;
        }
    }
    if (!head) {
        throw FormatError("body textures: no routine in the executable names the textures of a player's head");
    }
    for (std::size_t body_type = 0; body_type < body_type_count; ++body_type) {
        const auto number = static_cast<std::uint32_t>(body_type);
        BodyTextureTable::PlayerBody player_body;
        player_body.body_type = static_cast<std::int32_t>(body_type);
        bool has_head = false;
        for (std::uint32_t skin = 0; skin < Look::skins; ++skin) {
            for (std::uint32_t colour = 0; colour < Look::hair_colours; ++colour) {
                auto named = head_named_by(code, *head, number, skin, colour);
                if (!named || named->size() > BodyTextureTable::max_head_swaps) {
                    throw FormatError("body textures: a head without the textures of a look");
                }
                has_head = has_head || !named->empty();
                player_body.head[skin][colour] = std::move(*named);
            }
        }
        if (!has_head) {
            continue;
        }
        for (std::uint32_t skin = 0; skin < Look::skins; ++skin) {
            for (std::uint32_t kind = 0; kind <= BodyTextureTable::armour_kinds; ++kind) {
                for (std::uint32_t part = 0; part < BodyTextureTable::armour_parts; ++part) {
                    auto named = read_texture_swap(image, naming, number, kind, part, skin);
                    if (!named) {
                        throw FormatError("body textures: a player without the textures of a skin");
                    }
                    player_body.armour[skin][kind][part] = std::move(*named);
                }
            }
        }
        table.player_bodies.push_back(std::move(player_body));
    }
}

// The name that a table entry points to. Returns nothing if it is not a valid name.
std::optional<std::string> name_at(const X86Machine& memory, std::uint32_t entry) {
    const auto name = memory.pointed_text(entry, BodyTextureTable::max_name);
    return name && BodyTextureTable::valid_name(*name) ? name : std::nullopt;
}

bool is_mentioned(const PeImage& image, std::uint32_t routine, std::string_view text) {
    for (const auto address : find_text(image, text)) {
        for (const auto& section : image.sections()) {
            if (!section.executable) {
                continue;
            }
            const auto mentions = mentions_of(image, section, address);
            if (std::any_of(mentions.begin(), mentions.end(), [routine](std::uint32_t mention) {
                    return mention >= routine && mention - routine < max_routine_size;
                })) {
                return true;
            }
        }
    }
    return false;
}

// The routine that dresses a creature indexes a table of names with a register for the texture of a
// variant, and walks the table of one body type until it reaches the end of the table. The table stores one
// body type after another, and for each slot the original texture followed by its substitutes.
void read_variants(const PeImage& image, std::uint32_t routine, const X86Flow& dresser, BodyTextureTable& table) {
    if (!is_mentioned(image, routine, variant_folder)) {
        throw FormatError("body textures: the routine that dresses a creature names no folder of variants");
    }
    table.variant_folder = variant_folder;
    const X86Machine memory(image);
    for (const auto start : dresser.indexed_tables) {
        const auto* section = image.section_at(start);
        const auto first = name_at(memory, start);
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
            variants.body_type =
                first_body_type_with_variants + static_cast<std::int32_t>((at - start) / variant_table_size);
            for (std::uint32_t slot = 0; slot < BodyTextureTable::variant_slots; ++slot) {
                const auto names = at + 4 * names_per_slot * slot;
                const auto original = name_at(memory, names);
                if (!original) {
                    throw FormatError("body textures: a variant without a texture's name");
                }
                variants.slots[slot].original = *original;
                for (std::uint32_t variant = 0; variant < BodyTextureTable::variants_per_slot; ++variant) {
                    const auto substitute = name_at(memory, names + 4 * (1 + variant));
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

BodyTextureTable extract_body_textures(const PeImage& image, std::size_t body_type_count) {
    if (body_type_count > BodyTextureTable::max_body_types) {
        throw FormatError("body textures: more body types than the importer takes");
    }
    const auto routine = dress_routine(image);
    const auto dresser = x86_follow_routine(image, routine);
    BodyTextureTable table;
    const auto naming = read_armour(image, dresser, body_type_count, table);
    read_variants(image, routine, dresser, table);
    Code code(image);
    read_players(code, routine, naming, body_type_count, table);
    return table;
}

} // namespace odl::importer
