#include "engine/formats/io.h"

#include "engine/formats/text.h"

#include <fstream>
#include <stdexcept>

namespace odl::formats {

std::string text_of(const std::filesystem::path& path) {
    const auto utf8 = path.u8string();
    return {utf8.begin(), utf8.end()};
}

std::filesystem::path path_of(std::string_view utf8) {
    return std::u8string(utf8.begin(), utf8.end());
}

std::vector<std::byte> read_file(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) {
        throw std::runtime_error("cannot open " + text_of(path));
    }
    std::vector<std::byte> data(static_cast<std::size_t>(stream.tellg()));
    stream.seekg(0);
    stream.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!stream) {
        throw std::runtime_error("cannot read " + text_of(path));
    }
    return data;
}

std::vector<std::byte> read_file_part(const std::filesystem::path& path, std::uint64_t offset, std::size_t size) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) {
        throw std::runtime_error("cannot open " + text_of(path));
    }
    const auto file_size = static_cast<std::uint64_t>(stream.tellg());
    if (offset > file_size || size > file_size - offset) {
        throw std::runtime_error(text_of(path) + " ends before the part to read");
    }
    std::vector<std::byte> data(size);
    stream.seekg(static_cast<std::streamoff>(offset));
    stream.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!stream) {
        throw std::runtime_error("cannot read " + text_of(path));
    }
    return data;
}

void write_file(const std::filesystem::path& path, std::span<const std::byte> bytes) {
    std::ofstream stream(path, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    // What is still in the stream's buffer is written here.
    stream.close();
    if (!stream) {
        throw std::runtime_error("cannot write " + text_of(path));
    }
}

void replace_file(const std::filesystem::path& path, std::span<const std::byte> bytes) {
    auto unfinished = path;
    unfinished += ".new";
    write_file(unfinished, bytes);
    std::filesystem::rename(unfinished, path);
}

std::optional<std::filesystem::path> find_file_ignoring_case(const std::filesystem::path& directory, std::string_view name) {
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        if (same_ignoring_case(text_of(entry.path().filename()), name)) {
            return entry.path();
        }
    }
    return std::nullopt;
}

} // namespace odl::formats
