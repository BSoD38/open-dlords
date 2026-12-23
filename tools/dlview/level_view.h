#pragma once

#include "odl/render/device.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

struct LevelOptions {
    std::filesystem::path game_dir;
    std::string level; // empty for the first of the install
    std::optional<std::filesystem::path> shot;
    VkExtent2D size{1280, 720};
    std::optional<glm::vec3> position;
    std::optional<std::size_t> waypoint;
    std::optional<float> yaw;
    std::optional<float> pitch;
    bool textured = true;
    bool lit = true;
    bool lightmaps_where_taken = false;
    // Without them nothing is imported from the game's executable, and `import_dir` is not used.
    bool props = true;
    // How far open the doors stand at first, from 0 for shut to 1 for open.
    float doors = 0.0F;
    bool water = true;
    // How long the level's clock has run when a shot is taken.
    float seconds = 0.0F;
    std::filesystem::path import_dir;
    std::optional<std::uint64_t> frames;
    odl::render::DeviceOptions device;
};

// Both return the viewer's exit code. `shoot_level` writes `options.shot` without a window.
int shoot_level(const LevelOptions& options);
int show_level(const LevelOptions& options);
