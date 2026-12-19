#include "odl/formats/io.h"

#include <fstream>
#include <stdexcept>

namespace odl::formats {

std::vector<std::byte> read_file(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) {
        throw std::runtime_error("cannot open " + path.string());
    }
    std::vector<std::byte> data(static_cast<std::size_t>(stream.tellg()));
    stream.seekg(0);
    stream.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!stream) {
        throw std::runtime_error("cannot read " + path.string());
    }
    return data;
}

} // namespace odl::formats
