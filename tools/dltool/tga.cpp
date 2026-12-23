#include "tga.h"

#include "engine/formats/io.h"

#include <vector>

void write_tga(const std::filesystem::path& path, std::uint32_t width, std::uint32_t height, std::span<const std::byte> bgra) {
    const auto low = [](std::uint32_t value) { return static_cast<std::byte>(value & 0xFF); };
    const auto high = [](std::uint32_t value) { return static_cast<std::byte>((value >> 8) & 0xFF); };
    // Uncompressed true-colour, 32 bits, top-left origin, 8 alpha bits.
    std::vector<std::byte> file = {
        std::byte{0}, std::byte{0}, std::byte{2},  std::byte{0},    std::byte{0}, std::byte{0},
        std::byte{0}, std::byte{0}, std::byte{0},  std::byte{0},    std::byte{0}, std::byte{0},
        low(width),   high(width),  low(height),   high(height),    std::byte{32}, std::byte{0x28},
    };
    file.insert(file.end(), bgra.begin(), bgra.end());
    odl::formats::write_file(path, file);
}
