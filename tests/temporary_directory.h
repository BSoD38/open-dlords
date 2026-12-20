#pragma once

#include <filesystem>
#include <random>
#include <string>
#include <system_error>

struct TemporaryDirectory {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / ("odl-test-" + std::to_string(std::random_device()()));

    TemporaryDirectory() { std::filesystem::create_directories(path); }
    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;
    ~TemporaryDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};
