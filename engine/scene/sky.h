#pragma once

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/data/model_table.h"
#include "engine/data/segment_table.h"
#include "engine/data/sky_model_table.h"
#include "engine/level/lighting.h"
#include "engine/render/device.h"
#include "engine/render/sky_renderer.h"
#include "engine/sky/sky.h"
#include "engine/sky/sky_models.h"
#include "engine/terrain/rules.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace odl::scene {

// Converts a colour from the range 0 to 255, as in the game's table, to 0 to 1.
level::Colour as_colour(const data::FogColour::Rgb& rgb);

// The sky of a game: the Steam release's models of it, the stars, the moon and the clouds.
class Sky {
public:
    Sky(const render::Device& device, VkRenderPass render_pass, const assets::Install& install);

    // Loads the models that the Steam release draws as the sky. The sky has none before this call.
    void load_models(const assets::Tables& tables, const assets::ModelLibrary& library);

    void advance(float seconds);

    // Where the player is, and when.
    struct Moment {
        std::size_t segment = 0;
        // In world units.
        double x = 0;
        double z = 0;
        // From 0 to 24.
        float hour = 12.0F;
        // From the segment table for the hour.
        float daylight = 1.0F;
        // Steam release only, from 0 to 3.
        std::size_t weather = sky::fair_weather;
        // 0 to 255.
        std::array<std::uint8_t, 3> fog{};
        // Whether the camera is under water: the game then draws no stars, no moon and no clouds.
        bool under_water = false;
    };
    // To be called inside the render pass before anything else is drawn. `view_projection` takes
    // camera-relative positions to clip space.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection, const Moment& moment);

private:
    Sky(const render::Device& device, VkRenderPass render_pass, bool steam_version, const sky::Textures& images);

    render::SkyRenderer renderer_;
    sky::Rules rules_;
    terrain::Rules day_rules_;
    sky::Clouds clouds_;
    double seconds_ = 0.0;

    data::SkyModelTable sky_models_;
    std::vector<sky::Dome> domes_;
    // The dome index for each file of the table. Empty for a file that could not be read.
    std::vector<std::optional<std::size_t>> dome_of_file_;
    data::LightFactors light_factors_;
    // Empty before the first frame.
    std::optional<sky::SkyModels> loaded_sky_models_;
    float seconds_since_drawn_ = 0.0F;
};

} // namespace odl::scene
