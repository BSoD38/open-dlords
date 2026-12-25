#pragma once

#include "engine/render/device.h"
#include "engine/render/sky_renderer.h"
#include "engine/sky/sky.h"
#include "engine/terrain/rules.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>

// The stars, the moon and the clouds over a view of an install.
class SkyView {
public:
    // A sky texture that the install lacks is reported and skipped.
    SkyView(const odl::render::Device& device, VkRenderPass render_pass, const std::filesystem::path& game_dir,
            bool steam_release);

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
};
