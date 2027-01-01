#pragma once

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/data/look.h"
#include "engine/level/creatures.h"
#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/scene/portrait.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>

namespace odl::scene {

// The new character that stands on the screen where the player makes it:
// docs/systems/ui/new-character.md#the-hero-on-the-screen.
class HeroFigure {
public:
    // All arguments must outlive the figure.
    HeroFigure(const render::Device& device, VkRenderPass render_pass, const assets::Install& install,
               const assets::Tables& tables, const assets::ModelLibrary& models);

    // Does nothing when the figure has these looks already.
    void show(std::uint8_t race, bool is_female, data::Look look);
    void advance(float seconds);
    // To be called inside the render pass, once per frame. Covers what is drawn already, whatever its depth, and
    // clears the depth of the whole target.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const HeroShot& hero);

private:
    struct Shown {
        std::size_t body_type = 0;
        data::Look look;

        bool operator==(const Shown&) const = default;
    };
    struct Hair {
        std::size_t model = 0;
        // Without a bone it has a skeleton of its own, which the animation of the body poses.
        std::optional<std::size_t> bone;
        float scale_relative_to_body = 1.0F;
    };
    void load(const Shown& wanted);
    model::Pose pose_of(std::size_t model) const;

    const assets::Install& install_;
    const assets::Tables& tables_;
    const assets::ModelLibrary& models_;
    render::ModelRenderer renderer_;
    std::optional<Shown> shown_;
    float seconds_ = 0;
    std::optional<std::size_t> body_;
    std::optional<Hair> hair_;
    level::Creature creature_;
    // Of the bounding sphere of the body: the centre in model space, and the radius in world units.
    glm::vec4 centre_{0.0F, 0.0F, 0.0F, 1.0F};
    float radius_ = 0;
};

} // namespace odl::scene
