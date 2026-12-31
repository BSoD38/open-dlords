#pragma once

#include <algorithm>
#include <atomic>
#include <concepts>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <thread>
#include <utility>
#include <vector>

namespace odl::assets {

// Reads each of `files` on all cores. A file that cannot be read is left out.
template <typename Contents, std::invocable<const std::filesystem::path&> Read>
std::map<std::filesystem::path, Contents> read_all(const std::set<std::filesystem::path>& files, Read read) {
    std::vector<std::pair<const std::filesystem::path*, std::optional<Contents>>> contents;
    for (const auto& file : files) {
        contents.emplace_back(&file, std::nullopt);
    }
    std::atomic<std::size_t> next = 0;
    {
        std::vector<std::jthread> workers(std::max(std::thread::hardware_concurrency(), 1U));
        for (auto& worker : workers) {
            worker = std::jthread([&] {
                for (auto i = next++; i < contents.size(); i = next++) {
                    try {
                        contents[i].second = read(*contents[i].first);
                    } catch (const std::exception&) {
                        // Reported when something asks for the file.
                    }
                }
            });
        }
    }
    std::map<std::filesystem::path, Contents> all;
    for (auto& [file, read_contents] : contents) {
        if (read_contents) {
            all.emplace(*file, std::move(*read_contents));
        }
    }
    return all;
}

} // namespace odl::assets
