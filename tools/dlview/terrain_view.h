#pragma once

#include "engine/render/device.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>

struct TerrainOptions {
    std::filesystem::path game_dir;
    std::optional<std::filesystem::path> shot;
    VkExtent2D size{1280, 720};
    // In world units, looking along the world's z. Without it the camera stands where the party
    // arrives, turned as the party is.
    std::optional<glm::dvec3> position;
    // One of the entries the game brings the party to the overworld by.
    std::optional<std::uint8_t> arrival;
    std::optional<float> yaw;
    std::optional<float> pitch;
    // In radians, from the bottom of the frame to its top. Without it, what the game shows.
    std::optional<float> field_of_view;
    bool textured = true;
    bool lit = true;
    bool roads = true;
    bool water = true;
    // The props of the scenery, which need the game's models.
    bool props = true;
    // The sprites of the scenery. There are none without the props.
    bool cover = true;
    // The props among what is placed on the overworld by hand. There are none without the props
    // either.
    bool placed = true;
    // The monsters and the items among what is placed on it by hand. None without the props.
    bool monsters = true;
    // What the monsters wear and hold.
    bool gear = true;
    bool items = true;
    bool fog = true;
    // The stars, the moon and the clouds.
    bool sky = true;
    // Of the day, from 0 to 24.
    float hour = 12.0F;
    // How long the overworld's clock has run when a shot is taken.
    float seconds = 0.0F;
    // How far the ground is drawn, in cells. Without it, as far as the game's view goes. The fog
    // starts and ends as many times as far as the game's as the reach is of the game's.
    std::optional<float> reach;
    std::filesystem::path import_dir;
    // In a window, how many frames to show before leaving; with a shot, how many times to draw
    // the picture, to say how long a frame takes.
    std::optional<std::uint64_t> frames;
    // In a window: show frames at the display's rate, not as fast as they are drawn.
    bool wait_for_display = true;
    odl::render::DeviceOptions device;
};

// Both return the viewer's exit code. `shoot_terrain` writes `options.shot` without a window.
int shoot_terrain(const TerrainOptions& options);
int show_terrain(const TerrainOptions& options);
