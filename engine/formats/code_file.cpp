#include "engine/formats/code_file.h"

#include "engine/formats/byte_reader.h"

namespace odl::formats {

CodeFile CodeFile::parse(std::span<const std::byte> data) {
    ByteReader reader(data);
    CodeFile file;
    while (!reader.at_end()) {
        const auto bytecode_offset = reader.read<std::uint32_t>();
        const auto length = reader.read<std::uint32_t>();
        file.lines.push_back({bytecode_offset, c_string(reader.read_bytes(length))});
    }
    return file;
}

} // namespace odl::formats
