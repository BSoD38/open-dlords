#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

// Rows from the top, four bytes per pixel in B G R A order.
void write_tga(const std::filesystem::path& path, std::uint32_t width, std::uint32_t height, std::span<const std::byte> bgra);
