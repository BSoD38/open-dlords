#pragma once

#include "odl/data/source_id.h"
#include "odl/formats/byte_reader.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace odl::data {

using FileMagic = std::array<std::byte, 4>;

inline void append(std::vector<std::byte>& bytes, std::uint64_t value, std::size_t width) {
    for (std::size_t i = 0; i < width; ++i) {
        bytes.push_back(static_cast<std::byte>(value >> (8 * i)));
    }
}

// Every imported file starts with what it is, the version of its layout and the
// executable it was taken from.
inline std::vector<std::byte> start_imported_file(const FileMagic& magic, std::uint32_t version, const SourceId& source) {
    std::vector<std::byte> file(magic.begin(), magic.end());
    append(file, version, 4);
    append(file, source.size, 8);
    append(file, source.hash, 8);
    return file;
}

inline SourceId read_imported_file_start(formats::ByteReader& reader, const FileMagic& magic, std::uint32_t version,
                                         const std::string& what) {
    const auto file_magic = reader.read_bytes(magic.size());
    if (!std::equal(file_magic.begin(), file_magic.end(), magic.begin())) {
        throw formats::FormatError(what + ": not an imported file of this kind");
    }
    if (reader.read<std::uint32_t>() != version) {
        throw formats::FormatError(what + ": written by a different version of the importer");
    }
    SourceId source;
    source.size = reader.read<std::uint64_t>();
    source.hash = reader.read<std::uint64_t>();
    return source;
}

} // namespace odl::data
