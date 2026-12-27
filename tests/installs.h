#pragma once

#include "temporary_directory.h"

#include "engine/importer/import.h"

#include <doctest/doctest.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

struct CollectorsEdition {
    static constexpr const char* variable = "DLORDS_COLLECTORS_DIR";
};

struct SteamEdition {
    static constexpr const char* variable = "DLORDS_STEAM_DIR";
};

// ctest runs each test in a process of its own, and takes this line for a skipped test.
struct SkippedWithoutInstalls {
    bool asked = false;
    bool found = false;

    ~SkippedWithoutInstalls() {
        if (asked && !found) {
            std::puts("odl: skipped, no install of the game");
        }
    }
};

inline std::vector<std::filesystem::path> install_dirs(std::initializer_list<const char*> variables) {
    static SkippedWithoutInstalls skipped;
    skipped.asked = true;
    std::vector<std::filesystem::path> dirs;
    for (const char* variable : variables) {
        const char* value = std::getenv(variable);
        if (value == nullptr || *value == '\0') {
            continue;
        }
        if (!std::filesystem::is_directory(value)) {
            throw std::runtime_error(std::string(variable) + " is not a folder: " + value);
        }
        dirs.emplace_back(value);
        skipped.found = true;
    }
    return dirs;
}

inline std::vector<std::filesystem::path> install_dirs() {
    return install_dirs({CollectorsEdition::variable, SteamEdition::variable});
}

// The install of one release, or nothing.
template <typename Release>
std::vector<std::filesystem::path> install_dirs() {
    return install_dirs({Release::variable});
}

// What the importer writes from an install: the import that ctest made for the tests of its run, or else one made
// here, once for all the tests of the process.
inline const std::filesystem::path& imported_from(const std::filesystem::path& install) {
    if (const char* shared = std::getenv("ODL_TEST_IMPORTS"); shared != nullptr) {
        static std::map<std::filesystem::path, std::filesystem::path> shared_imports;
        for (const char* variable : {CollectorsEdition::variable, SteamEdition::variable}) {
            if (const char* value = std::getenv(variable); value != nullptr && std::filesystem::path(value) == install) {
                return shared_imports.try_emplace(install, std::filesystem::path(shared) / variable).first->second;
            }
        }
    }
    static std::map<std::filesystem::path, TemporaryDirectory> imports;
    const auto [place, added] = imports.try_emplace(install);
    if (added) {
        try {
            odl::importer::import_game(install, place->second.path);
        } catch (...) {
            imports.erase(place);
            throw;
        }
    }
    return place->second.path;
}

TYPE_TO_STRING_AS("Collector's Edition", CollectorsEdition);
TYPE_TO_STRING_AS("Steam Edition", SteamEdition);

// A test case of its own for each release, so that the two run side by side: it walks
// `install_dirs<Release>()`.
#define RELEASE_TEST_CASE(name) TEST_CASE_TEMPLATE(name, Release, CollectorsEdition, SteamEdition)
