#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>

namespace odl::formats {

std::vector<std::byte> read_file(const std::filesystem::path& path);

} // namespace odl::formats
