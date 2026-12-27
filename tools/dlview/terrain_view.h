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
    // In world units, looking along the world's z. Without it the camera is placed where the
    // party arrives, facing as the party does.
    std::optional<glm::dvec3> position;
    // One of the entries the game brings the party to the overworld by.
    std::optional<std::uint8_t> arrival;
    std::optional<float> yaw;
    std::optional<float> pitch;
    // The vertical field of view in radians. Without it, the game's.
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
    // Whether the creatures take the camera for a member of the party.
    bool noticed = true;
    bool fog = true;
    // The light that a member of the party carries, which the camera carries here.
    bool party_light = true;
    // An effect to launch from the camera as the overworld is shown.
    std::optional<odl::effects::EffectKind> launch;
    // A kind of particle emitter to make ahead of the camera as the overworld is shown.
    std::optional<std::size_t> emit;
    // The stars, the moon and the clouds.
    bool sky = true;
    // Of the day, from 0 to 24.
    float hour = 12.0F;
    // Of the Steam release, from 0 to 3.
    std::size_t weather = 0;
    // How long the overworld's clock has run when a screenshot is taken.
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
