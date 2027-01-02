#include "engine/importer/icon_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace odl::importer {

using data::IconTable;
using formats::FormatError;

namespace {

// A loop of the game that loads icons.
struct Loop {
    // What it builds the path of each icon with.
    std::string_view pattern;
    std::string what;
    std::vector<std::string> IconTable::* names;
    // For a table of pairs, a name in colour and then one in grey. The loop loads both icons of a pair in one round.
    std::vector<std::string> IconTable::* grey_names = nullptr;
};

// In bytes of code, from where a loop hands its pattern to the formatter: how far back it names its table, and how
// far on it can end.
constexpr std::uint32_t name_search_bytes = 32;
constexpr std::uint32_t ends_after = 96;

std::optional<std::string> name_at(const X86Machine& memory, std::uint32_t address) {
    auto name = memory.pointed_text(address, IconTable::max_file_length);
    return name && IconTable::valid_file(*name) ? std::move(name) : std::nullopt;
}

// What the loop around `mention` compares its register with before it goes on to the next icon: the size of its table
// in bytes, or the address after the table. 0 when the loop does not end like that.
std::uint32_t end_of_loop(const PeImage& image, const PeImage::Section& code, std::uint32_t mention) {
    constexpr std::uint32_t compare_and_jump = 7;
    const auto limit = std::min(mention + ends_after, code.address + static_cast<std::uint32_t>(code.file_size));
    for (auto at = mention + 4; at + compare_and_jump <= limit; ++at) {
        // CMP r32, imm32; JL
        if (image.byte_at(at) == 0x81 && image.byte_at(at + 1) >= 0xF8 && image.byte_at(at + 6) == 0x7C) {
            return image.number_at(at + 2);
        }
    }
    return 0;
}

std::vector<std::string> find_loaded_names(const Loop& loop, const PeImage& image) {
    const auto icons = "the icons of its " + loop.what;
    const X86Machine memory(image);
    std::optional<std::uint32_t> table;
    std::vector<std::string> names;
    bool loads_pairs = false;
    const auto find_icon_table = [&](const PeImage::Section& code, std::uint32_t mention) {
        for (auto at = mention - std::min(mention - code.address, name_search_bytes); at < mention; ++at) {
            const auto address = image.number_at(at);
            const auto* section = image.section_at(address);
            if (section == nullptr || section->executable || table == address || !name_at(memory, address)) {
                continue;
            }
            if (loop.grey_names != nullptr && table && address == *table + 4) {
                loads_pairs = true;
                continue;
            }
            if (table) {
                throw FormatError("icons: the game loads " + icons + " from more than one table");
            }
            table = address;
            const auto end = end_of_loop(image, code, mention);
            const auto count = (end > address ? end - address : end) / 4;
            if (count > IconTable::max_icons) {
                throw FormatError("icons: the game loads more of " + icons + " than the importer takes");
            }
            for (std::uint32_t i = 0; i < count; ++i) {
                auto name = name_at(memory, address + 4 * i);
                if (!name) {
                    throw FormatError("icons: the game loads more of " + icons + " than its table names");
                }
                names.push_back(std::move(*name));
            }
        }
    };
    const auto patterns = find_text(image, loop.pattern);
    for (const auto& section : image.sections()) {
        for (const auto pattern : patterns) {
            if (section.executable) {
                for (const auto mention : mentions_of(image, section, pattern)) {
                    find_icon_table(section, mention);
                }
            }
        }
    }
    const bool lacks_grey = loop.grey_names != nullptr && (!loads_pairs || names.size() % 2 != 0);
    if (!patterns.empty() && (names.empty() || lacks_grey)) {
        throw FormatError("icons: the game loads " + icons + " in a way that the importer does not know");
    }
    return names;
}

} // namespace

IconTable extract_icons(const PeImage& image) {
    const std::array loops{Loop{"interface/icons/%s", "items", &IconTable::item_icons},
                           Loop{"interface/ClassIcons/%s.bmp", "classes", &IconTable::class_icons},
                           Loop{"interface/skills/%s.bmp", "skills", &IconTable::skill_icons},
                           Loop{"interface/heraldry/%s.bmp", "heraldries", &IconTable::heraldry_icons},
                           Loop{"interface/spellicons/%s.bmp", "quick keys", &IconTable::small_icons,
                                &IconTable::grey_small_icons}};
    IconTable table;
    for (const auto& loop : loops) {
        auto names = find_loaded_names(loop, image);
        if (loop.grey_names == nullptr) {
            table.*loop.names = std::move(names);
            continue;
        }
        for (std::size_t i = 0; i < names.size(); i += 2) {
            (table.*loop.names).push_back(std::move(names[i]));
            (table.*loop.grey_names).push_back(std::move(names[i + 1]));
        }
    }
    return table;
}

} // namespace odl::importer
