#pragma once

#include "engine/effects/light.h"
#include "engine/render/device.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>

struct TerrainOptions {
    std::filesystem::path game_dir;
    std::optional<std::filesystem::path> shot;
    VkExtent2D size{1280, 720};
    // The camera position in world units; the camera then looks along the world's z. Without it, the camera is placed
    // where the player arrives, facing as the player does.
    std::optional<glm::dvec3> position;
    // One of the game's arrival entries for the overworld.
    std::optional<std::uint8_t> arrival;
    std::optional<float> yaw;
    std::optional<float> pitch;
    // The vertical field of view in radians. Without it, the game's.
    std::optional<float> field_of_view;
    bool textured = true;
    bool lit = true;
    bool roads = true;
    bool water = true;
    // Scenery props. They need the game's models.
    bool props = true;
    // Scenery sprites. Not shown when `props` is off.
    bool cover = true;
    // Hand-placed props on the overworld. Also not shown when `props` is off.
    bool placed = true;
    // Hand-placed monsters. Not shown when `props` is off.
    bool monsters = true;
    // What the monsters wear and hold.
    bool gear = true;
    // Hand-placed items. Not shown when `props` is off.
    bool items = true;
    // Whether creatures treat the camera as a player character.
    bool noticed = true;
    bool fog = true;
    // The light that a player character carries. Here the camera carries it.
    bool player_light = true;
    // An effect to launch from the camera as the overworld is shown.
    std::optional<odl::effects::EffectKind> launch;
    // A particle emitter kind to create ahead of the camera as the overworld is shown.
    std::optional<std::size_t> emit;
    // The stars, the moon and the clouds.
    bool sky = true;
    // Time of day, from 0 to 24.
    float hour = 12.0F;
    // Steam release weather, from 0 to 3.
    std::size_t weather = 0;
    // Seconds that the overworld's clock has run when a screenshot is taken.
    float seconds = 0.0F;
    // The view distance of the ground, in cells. Without it, the game's. The fog's start and end
    // are scaled by its ratio to the game's.
    std::optional<float> view_distance;
    std::filesystem::path import_dir;
    // In a window, how many frames to present before exiting; with a screenshot, how many times
    // to render the frame, to report the frame time.
    std::optional<std::uint64_t> frames;
    // In a window: present frames at the display's refresh rate, not as fast as they are rendered.
    bool vsync = true;
    odl::render::DeviceOptions device;
};

// Both return the viewer's exit code. `shoot_terrain` writes `options.shot` without a window.
int shoot_terrain(const TerrainOptions& options);
int show_terrain(const TerrainOptions& options);
