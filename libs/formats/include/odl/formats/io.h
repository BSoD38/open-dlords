#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <vector>

namespace odl::formats {

std::vector<std::byte> read_file(const std::filesystem::path& path);
void write_file(const std::filesystem::path& path, std::span<const std::byte> bytes);

} // namespace odl::formats
