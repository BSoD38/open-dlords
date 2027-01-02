#pragma once

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"
#include "engine/importer/pe_image.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace odl::importer {

// Returns the table at the only place in the image's data where `read` succeeds and whose address the code
// holds, or nothing. `read` returns nothing for a place without such a table. The code may hold the address
// of a field of the first row, `field_offset` bytes into it, instead of the address of the row.
template <typename Read>
auto search_table(const PeImage& image, const std::string& file, const std::string& what, Read read,
                  std::uint32_t field_offset = 0) {
    decltype(read(std::declval<formats::ByteReader&>())) found;
    for (const auto& section : image.sections()) {
        if (section.executable) {
            continue;
        }
        const auto data = image.file_data(section);
        for (std::size_t at = 0; at < data.size();) {
            formats::ByteReader reader(data.subspan(at));
            const auto address = section.address + static_cast<std::uint32_t>(at);
            at += 2;
            decltype(found) table;
            try {
                table = read(reader);
            } catch (const formats::FormatError&) {
                continue;
            }
            if (!table || !code_mentions(image, address + field_offset)) {
                continue;
            }
            if (found) {
                throw formats::FormatError(file + ": more than one place in the executable looks like " + what);
            }
            found = std::move(table);
            // Skip the later rows, which also look like a table.
            at = std::max(at, address - section.address + reader.position());
        }
    }
    return found;
}

template <typename Read>
auto find_table(const PeImage& image, const std::string& file, const std::string& what, Read read,
                std::uint32_t field_offset = 0) {
    auto found = search_table(image, file, what, read, field_offset);
    if (!found) {
        throw formats::FormatError(file + ": nothing in the executable looks like " + what);
    }
    return std::move(*found);
}

} // namespace odl::importer
