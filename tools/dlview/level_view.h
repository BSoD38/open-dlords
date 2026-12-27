#pragma once

#include "engine/effects/light.h"
#include "engine/render/device.h"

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
    // The vertical field of view in radians. Without it, the game's.
    std::optional<float> field_of_view;
    bool textured = true;
    bool lit = true;
    bool lightmaps_where_taken = false;
    // Without them the level has no objects placed in it, nothing is imported from the game's
    // executable, and `import_dir` is not used.
    bool props = true;
    bool monsters = true;
    // What the monsters wear and hold.
    bool gear = true;
    bool items = true;
    // Whether the creatures take the camera for a member of the party.
    bool noticed = true;
    // How far open the doors are at first, from 0 for shut to 1 for open.
    float doors = 0.0F;
    // Whether the props that can be turned on are, from the moment the level is shown.
    bool props_on = false;
    // An effect to launch from the camera as the level is shown.
    std::optional<odl::effects::EffectKind> launch;
    // A kind of particle emitter to make ahead of the camera as the level is shown.
    std::optional<std::size_t> emit;
    bool water = true;
    // The light that a member of the party would carry at the camera position.
    bool party_light = true;
    bool fog = true;
    // The stars, the moon and the clouds over a level under the sky.
    bool sky = true;
    // Of the day, from 0 to 24: what a level under the sky colours its fog by.
    float hour = 12.0F;
    // Of the Steam release, from 0 to 3.
    std::size_t weather = 0;
    // How long the level's clock has run when a screenshot is taken.
    float seconds = 0.0F;
    std::filesystem::path import_dir;
    std::optional<std::uint64_t> frames;
    odl::render::DeviceOptions device;
};

// Both return the viewer's exit code. `shoot_level` writes `options.shot` without a window.
int shoot_level(const LevelOptions& options);
int show_level(const LevelOptions& options);
