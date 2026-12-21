#include "odl/formats/io.h"

#include <algorithm>
#include <cctype>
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

void write_file(const std::filesystem::path& path, std::span<const std::byte> bytes) {
    std::ofstream stream(path, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!stream) {
        throw std::runtime_error("cannot write " + path.string());
    }
}

std::optional<std::filesystem::path> find_file_ignoring_case(const std::filesystem::path& directory, std::string_view name) {
    const auto same_letter = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        const auto candidate = entry.path().filename().string();
        if (std::equal(candidate.begin(), candidate.end(), name.begin(), name.end(), same_letter)) {
            return entry.path();
        }
    }
    return std::nullopt;
}

} // namespace odl::formats
