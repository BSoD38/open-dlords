#include "engine/data/body_texture_table.h"

#include "engine/data/imported_file.h"

#include <algorithm>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'X'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 2;

bool is_valid(const TextureSwap& swap) {
    const bool named = BodyTextureTable::valid_name(swap.original) && BodyTextureTable::valid_name(swap.substitute) &&
                       (swap.folder.empty() || BodyTextureTable::valid_folder(swap.folder));
    return named && (swap.substitute.empty() || (!swap.original.empty() && !swap.folder.empty()));
}

bool is_valid(const BodyTextureTable::Variants::Slot& slot) {
    const bool named = BodyTextureTable::valid_name(slot.original) &&
                       std::all_of(slot.substitutes.begin(), slot.substitutes.end(), BodyTextureTable::valid_name);
    const bool replaces = std::any_of(slot.substitutes.begin(), slot.substitutes.end(),
                                      [](const std::string& substitute) { return !substitute.empty(); });
    return named && (!slot.original.empty() || !replaces);
}

void require_valid(const BodyTextureTable& table) {
    if (table.armour_sets.size() > BodyTextureTable::max_armour_sets ||
        table.armour_set_of.size() > BodyTextureTable::max_body_types ||
        table.variants.size() > BodyTextureTable::max_body_types ||
        table.members.size() > BodyTextureTable::max_body_types) {
        throw FormatError("body texture table: more than the table takes");
    }
    const auto has_its_set = [&table](std::uint16_t set) { return set < table.armour_sets.size(); };
    const bool no_armour = table.armour_sets.empty() && table.armour_set_of.empty() &&
                           table.armour_set_of_other_body_types == 0;
    if (!no_armour && (!has_its_set(table.armour_set_of_other_body_types) ||
                       !std::all_of(table.armour_set_of.begin(), table.armour_set_of.end(), has_its_set))) {
        throw FormatError("body texture table: a body type with armour that the table does not have");
    }
    for (const auto& set : table.armour_sets) {
        for (const auto& kind : set) {
            if (!std::all_of(kind.begin(), kind.end(), [](const TextureSwap& swap) { return is_valid(swap); })) {
                throw FormatError("body texture table: a texture of armour without the names it takes");
            }
        }
    }
    if (!table.variants.empty() && !BodyTextureTable::valid_folder(table.variant_folder)) {
        throw FormatError("body texture table: variants without a folder");
    }
    for (const auto& variants : table.variants) {
        if (!std::all_of(variants.slots.begin(), variants.slots.end(),
                         [](const BodyTextureTable::Variants::Slot& slot) { return is_valid(slot); })) {
            throw FormatError("body texture table: a variant without the names it takes");
        }
    }
    const auto named = [](const TextureSwap& swap) { return is_valid(swap); };
    for (const auto& member : table.members) {
        for (std::size_t skin = 0; skin < Look::skins; ++skin) {
            for (const auto& kind : member.armour[skin]) {
                if (!std::all_of(kind.begin(), kind.end(), named)) {
                    throw FormatError("body texture table: a texture of a member without the names it takes");
                }
            }
            for (const auto& swaps : member.head[skin]) {
                if (swaps.size() > BodyTextureTable::max_head_swaps ||
                    !std::all_of(swaps.begin(), swaps.end(), [&](const TextureSwap& swap) {
                        return named(swap) && !swap.substitute.empty();
                    })) {
                    throw FormatError("body texture table: a texture of a head without the names it takes");
                }
            }
        }
    }
}

void append_swap(std::vector<std::byte>& file, const TextureSwap& swap) {
    append_text(file, swap.original);
    append_text(file, swap.folder);
    append_text(file, swap.substitute);
}

TextureSwap read_swap(ByteReader& reader) {
    TextureSwap swap;
    swap.original = read_text(reader);
    swap.folder = read_text(reader);
    swap.substitute = read_text(reader);
    return swap;
}

std::uint32_t read_count(ByteReader& reader, std::size_t max_count) {
    const auto count = reader.read<std::uint32_t>();
    if (count > max_count) {
        throw FormatError("body texture table: more than the table takes");
    }
    return count;
}

} // namespace

const TextureSwap* BodyTextureTable::armour(std::int32_t body_type, std::size_t kind, ArmourPart part) const {
    if (kind < 1 || kind > armour_kinds || part >= armour_parts) {
        return nullptr;
    }
    const auto set = body_type >= 0 && static_cast<std::size_t>(body_type) < armour_set_of.size()
                         ? armour_set_of[static_cast<std::size_t>(body_type)]
                         : armour_set_of_other_body_types;
    if (set >= armour_sets.size()) {
        return nullptr;
    }
    const auto& swap = armour_sets[set][kind - 1][part];
    return swap.substitute.empty() ? nullptr : &swap;
}

const BodyTextureTable::Member* BodyTextureTable::member(std::int32_t body_type) const {
    const auto found = std::find_if(members.begin(), members.end(),
                                    [body_type](const Member& member) { return member.body_type == body_type; });
    return found != members.end() ? &*found : nullptr;
}

std::optional<TextureSwap> BodyTextureTable::variant(std::int32_t body_type, VariantSlot slot,
                                                     std::size_t variant) const {
    const auto found = std::find_if(variants.begin(), variants.end(), [body_type](const Variants& of_a_body_type) {
        return of_a_body_type.body_type == body_type;
    });
    if (found == variants.end() || slot >= variant_slots || variant < 1 || variant > variants_of_a_slot) {
        return std::nullopt;
    }
    const auto& names = found->slots[slot];
    const auto& substitute = names.substitutes[variant - 1];
    if (substitute.empty()) {
        return std::nullopt;
    }
    return TextureSwap{names.original, variant_folder, substitute};
}

bool BodyTextureTable::valid_name(std::string_view name) {
    return name.size() <= max_name && name != "." && name != ".." &&
           std::all_of(name.begin(), name.end(),
                       [](char c) { return c >= ' ' && c <= '~' && c != '/' && c != '\\' && c != ':'; });
}

bool BodyTextureTable::valid_folder(std::string_view folder) {
    if (folder.empty() || folder.size() > max_name || folder.back() != '/') {
        return false;
    }
    for (std::size_t start = 0; start < folder.size();) {
        const auto end = folder.find('/', start);
        const auto part = folder.substr(start, end - start);
        if (part.empty() || !valid_name(part)) {
            return false;
        }
        start = end + 1;
    }
    return true;
}

BodyTextureTable BodyTextureTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    BodyTextureTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "body texture table");
    table.armour_sets.resize(read_count(reader, max_armour_sets));
    for (auto& set : table.armour_sets) {
        for (auto& kind : set) {
            for (auto& swap : kind) {
                swap = read_swap(reader);
            }
        }
    }
    table.armour_set_of_other_body_types = reader.read<std::uint16_t>();
    table.armour_set_of.resize(read_count(reader, max_body_types));
    for (auto& set : table.armour_set_of) {
        set = reader.read<std::uint16_t>();
    }
    table.variant_folder = read_text(reader);
    table.variants.resize(read_count(reader, max_body_types));
    for (auto& variants : table.variants) {
        variants.body_type = reader.read<std::int32_t>();
        for (auto& slot : variants.slots) {
            slot.original = read_text(reader);
            for (auto& substitute : slot.substitutes) {
                substitute = read_text(reader);
            }
        }
    }
    table.members.resize(read_count(reader, max_body_types));
    for (auto& member : table.members) {
        member.body_type = reader.read<std::int32_t>();
        for (std::size_t skin = 0; skin < Look::skins; ++skin) {
            for (auto& kind : member.armour[skin]) {
                for (auto& swap : kind) {
                    swap = read_swap(reader);
                }
            }
            for (auto& swaps : member.head[skin]) {
                swaps.resize(read_count(reader, max_head_swaps));
                for (auto& swap : swaps) {
                    swap = read_swap(reader);
                }
            }
        }
    }
    if (!reader.at_end()) {
        throw FormatError("body texture table: more data than the table takes");
    }
    require_valid(table);
    return table;
}

std::vector<std::byte> BodyTextureTable::serialize() const {
    require_valid(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, armour_sets.size(), 4);
    for (const auto& set : armour_sets) {
        for (const auto& kind : set) {
            for (const auto& swap : kind) {
                append_swap(file, swap);
            }
        }
    }
    append(file, armour_set_of_other_body_types, 2);
    append(file, armour_set_of.size(), 4);
    for (const auto set : armour_set_of) {
        append(file, set, 2);
    }
    append_text(file, variant_folder);
    append(file, variants.size(), 4);
    for (const auto& of_a_body_type : variants) {
        append(file, static_cast<std::uint32_t>(of_a_body_type.body_type), 4);
        for (const auto& slot : of_a_body_type.slots) {
            append_text(file, slot.original);
            for (const auto& substitute : slot.substitutes) {
                append_text(file, substitute);
            }
        }
    }
    append(file, members.size(), 4);
    for (const auto& member : members) {
        append(file, static_cast<std::uint32_t>(member.body_type), 4);
        for (std::size_t skin = 0; skin < Look::skins; ++skin) {
            for (const auto& kind : member.armour[skin]) {
                for (const auto& swap : kind) {
                    append_swap(file, swap);
                }
            }
            for (const auto& swaps : member.head[skin]) {
                append(file, swaps.size(), 4);
                for (const auto& swap : swaps) {
                    append_swap(file, swap);
                }
            }
        }
    }
    return file;
}

} // namespace odl::data
