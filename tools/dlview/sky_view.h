#pragma once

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
#include <filesystem>
#include <optional>
#include <vector>

class ModelLibrary;

// Out of 1, where the game's table has it out of 255.
odl::level::Colour as_colour(const odl::data::FogColour::Rgb& rgb);

// The sky over a view of an install: the Steam release's models of it, the stars, the moon and
// the clouds.
class SkyView {
public:
    // A sky texture that the install lacks is reported and skipped.
    SkyView(const odl::render::Device& device, VkRenderPass render_pass, const std::filesystem::path& game_dir,
            bool steam_release);

    // The models that the Steam release draws as the sky; the sky has none before. One that the
    // install lacks or that cannot be read is reported and skipped.
    void load_models(const ModelLibrary& library);

    void advance(float seconds);

    // Where the party is, and when.
    struct Moment {
        std::size_t segment = 0;
        // In world units.
        double x = 0;
        double z = 0;
        // From 0 to 24.
        float hour = 12.0F;
        // As the segment table has it for the hour.
        float daylight = 1.0F;
        // Of the Steam release, from 0 to 3.
        std::size_t weather = odl::sky::fair_weather;
        // Out of 255.
        std::array<std::uint8_t, 3> fog{};
    };
    // To be called inside the render pass before anything else is drawn. `view_projection` takes
    // camera-relative positions to clip space.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection, const Moment& moment);

private:
    SkyView(const odl::render::Device& device, VkRenderPass render_pass, bool steam_release,
            const odl::render::SkyRenderer::Textures& images);

    odl::render::SkyRenderer renderer_;
    odl::sky::Rules rules_;
    odl::terrain::Rules day_rules_;
    odl::sky::Clouds clouds_;
    double seconds_ = 0.0;

    odl::data::SkyModelTable sky_models_;
    std::vector<odl::sky::Dome> domes_;
    // For each file of the table, the index of its dome. Nothing for one that could not be read.
    std::vector<std::optional<std::size_t>> dome_of_file_;
    odl::data::LightFactors light_factors_;
    // Nothing before the first frame.
    std::optional<odl::sky::SkyModels> models_in_the_sky_;
    float seconds_since_drawn_ = 0.0F;
};
