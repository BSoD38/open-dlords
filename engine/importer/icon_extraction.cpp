#include "engine/importer/icon_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/text.h"
#include "engine/importer/code_search.h"
#include "engine/importer/x86_machine.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace odl::importer {

using data::IconTable;
using formats::FormatError;

namespace {

constexpr std::string_view path_pattern = "interface/icons/%s";
constexpr std::string_view extension = ".bmp";
// In bytes of code, from where the loop hands the pattern to the formatter: how far back it names the table,
// and how far on it compares its offset into the table with the size of the table.
constexpr std::uint32_t named_before = 32;
constexpr std::uint32_t compared_after = 64;

// The names of bitmaps that the pointers from `address` on point to, up to the first pointer to anything else.
std::vector<std::string> bitmaps_named_at(const X86Machine& memory, std::uint32_t address) {
    std::vector<std::string> names;
    for (;; address += 4) {
        auto name = memory.pointed_text(address, IconTable::max_file_length);
        const bool is_a_bitmap =
            name && name->size() > extension.size() && IconTable::valid_file(*name) &&
            formats::same_ignoring_case(std::string_view(*name).substr(name->size() - extension.size()), extension);
        if (!is_a_bitmap) {
            return names;
        }
        if (names.size() == IconTable::max_item_icons) {
            throw FormatError("icons: more icons of items than the importer takes");
        }
        names.push_back(std::move(*name));
    }
}

// The 32-bit number at each address of the file of `section` from `first` up to `end`.
std::vector<std::uint32_t> numbers_between(const PeImage& image, const PeImage::Section& section, std::uint64_t first,
                                           std::uint64_t end) {
    first = std::max<std::uint64_t>(first, section.address);
    end = std::min<std::uint64_t>(end, std::uint64_t{section.address} + section.file_size);
    std::vector<std::uint32_t> numbers;
    for (auto at = first; at + 4 <= end; ++at) {
        numbers.push_back(image.number_at(static_cast<std::uint32_t>(at)));
    }
    return numbers;
}

} // namespace

IconTable extract_icons(const PeImage& image) {
    IconTable table;
    const X86Machine memory(image);
    std::optional<std::uint32_t> found;
    const auto take_the_table_of = [&](const PeImage::Section& code, std::uint32_t mention) {
        for (const auto address : numbers_between(image, code, mention - std::min(mention, named_before), mention)) {
            const auto* section = image.section_at(address);
            if (section == nullptr || section->executable || found == address) {
                continue;
            }
            auto names = bitmaps_named_at(memory, address);
            if (names.empty()) {
                continue;
            }
            if (found) {
                throw FormatError("icons: the game loads the icons of its items from more than one table");
            }
            const auto compared = numbers_between(image, code, std::uint64_t{mention} + 4,
                                                  std::uint64_t{mention} + 4 + compared_after);
            if (std::ranges::find(compared, 4 * names.size()) == compared.end()) {
                throw FormatError("icons: the game does not load as many icons of items as its table names");
            }
            found = address;
            table.item_icons = std::move(names);
        }
    };
    const auto patterns = find_text(image, path_pattern);
    for (const auto& section : image.sections()) {
        for (const auto pattern : patterns) {
            if (section.executable) {
                for (const auto mention : mentions_of(image, section, pattern)) {
                    take_the_table_of(section, mention);
                }
            }
        }
    }
    if (!patterns.empty() && !found) {
        throw FormatError("icons: the game loads the icons of its items in a way that the importer does not know");
    }
    return table;
}

} // namespace odl::importer
