#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace odl::formats {

std::vector<std::byte> read_file(const std::filesystem::path& path);
// `size` bytes from `offset` on. A file that ends before that is an error.
std::vector<std::byte> read_file_part(const std::filesystem::path& path, std::uint64_t offset, std::size_t size);
void write_file(const std::filesystem::path& path, std::span<const std::byte> bytes);

// The game's files are named without regard to case.
std::optional<std::filesystem::path> find_file_ignoring_case(const std::filesystem::path& directory, std::string_view name);

} // namespace odl::formats
