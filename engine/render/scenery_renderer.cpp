#include "engine/render/scenery_renderer.h"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <limits>
#include <string>
#include <utility>

namespace odl::render {

namespace {

glm::dvec3 in_doubles(const formats::Vec3& place) {
    return {place.x, place.y, place.z};
}

glm::vec3 as_glm(const formats::Vec3& v) {
    return {v.x, v.y, v.z};
}

Sun as_the_renderer_takes(const terrain::Sun& sun) {
    return {as_glm(sun.aside_by_radius), as_glm(sun.raised), sun.reach_by_radius, glm::make_vec3(sun.colour.data()),
            glm::make_vec3(sun.ambient.data()), sun.lift_in_shade, sun.lift_by_light};
}

} // namespace

SceneryRenderer::SceneryRenderer(const Device& device, VkRenderPass render_pass)
    : models_(device, render_pass), cover_(device, render_pass) {}

void SceneryRenderer::set_model(std::size_t number, model::Drawable drawable) {
    if (has_model(number)) {
        throw RenderError("the scenery has model " + std::to_string(number) + " already");
    }
    models_by_number_.emplace(number, models_.add(std::move(drawable)));
}

void SceneryRenderer::set_block(std::uint32_t number, const std::vector<terrain::SceneryProp>& props) {
    constexpr float full_light = 255.0F;
    Block block;
    block.low = glm::dvec3(std::numeric_limits<double>::max());
    block.high = glm::dvec3(std::numeric_limits<double>::lowest());
    block.props.reserve(props.size());
    for (const auto& prop : props) {
        const auto model = models_by_number_.find(prop.model);
        if (model == models_by_number_.end()) {
            throw RenderError("a prop of block " + std::to_string(number) + " is of model " +
                              std::to_string(prop.model) + ", which the scenery was not given");
        }
        auto turned = glm::make_mat4(prop.placement.data());
        turned[3] = glm::vec4(0.0F, 0.0F, 0.0F, 1.0F);
        const auto centre = in_doubles(prop.centre);
        const auto place = in_doubles(prop.position);
        block.props.push_back(
            {model->second, turned, place, centre, prop.radius, static_cast<float>(prop.shade) / full_light});
        block.low = glm::min(block.low, glm::min(centre - double{prop.radius}, place));
        block.high = glm::max(block.high, glm::max(centre + double{prop.radius}, place));
        // The leaves of a tree reach out of the ball the game takes it for.
        const auto drawn = models_.bound(model->second);
        const auto from_its_place = ModelRenderer::upright() * turned * glm::vec4(drawn.centre, 1.0F);
        const auto middle = place + glm::dvec3(glm::vec3(from_its_place));
        const double reach = double{drawn.radius} * glm::length(glm::vec3(turned[0]));
        block.low = glm::min(block.low, middle - reach);
        block.high = glm::max(block.high, middle + reach);
    }
    blocks_.insert_or_assign(number, std::move(block));
}

void SceneryRenderer::set_sprite_kind(std::size_t number, const formats::Picture& picture, float sway) {
    cover_.set_kind(number, picture, sway);
}

void SceneryRenderer::set_cover(std::uint32_t number, std::span<const terrain::CoverSprite> sprites) {
    cover_.set_block(number, sprites);
}

void SceneryRenderer::drop_block(std::uint32_t number) {
    blocks_.erase(number);
    cover_.drop_block(number);
}

std::size_t SceneryRenderer::prop_count() const {
    std::size_t count = 0;
    for (const auto& block : blocks_) {
        count += block.second.props.size();
    }
    return count;
}

void SceneryRenderer::advance(float seconds) {
    models_.advance(seconds);
    seconds_ += std::max(seconds, 0.0F);
}

void SceneryRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& eye_to_clip,
                           const glm::dvec3& eye) {
    placed_.clear();
    const double gone_at = terrain::prop_reach(view_distance).gone_at;
    for (const auto& held : blocks_) {
        const auto& block = held.second;
        if (!props_shown || block.props.empty() || gone_at < 0.0 ||
            out_of_sight(eye_to_clip, {glm::vec3(block.low - eye), glm::vec3(block.high - eye)})) {
            continue;
        }
        for (const auto& prop : block.props) {
            const glm::dvec3 from_eye = prop.position - eye;
            if (glm::dot(from_eye, from_eye) > gone_at * gone_at) {
                continue;
            }
            auto& copy = placed_.emplace_back();
            copy.model = prop.model;
            copy.placement = prop.turned;
            // In the axes of the model's file, as `model::placement` leaves it.
            copy.placement[3] = glm::vec4(static_cast<float>(from_eye.x), static_cast<float>(-from_eye.z),
                                          static_cast<float>(from_eye.y), 1.0F);
            if (lit) {
                copy.in_the_sun = {glm::vec3(prop.centre - eye), prop.radius, prop.shade};
            }
        }
    }

    View view;
    view.world = ModelRenderer::upright();
    view.projection = eye_to_clip;
    view.leaves = model::leaf_sway_at(seconds_);
    if (lit) {
        view.sun = as_the_renderer_takes(terrain::sun_of(rules, day.ground, hour, factors));
    }
    if (fog) {
        view.fog = Fog{glm::make_vec3(fog->colour.data()), fog->start, fog->end};
    }
    models_.draw(commands, extent, view, placed_);

    if (cover_shown) {
        CoverRenderer::View over_the_ground;
        over_the_ground.eye_to_clip = eye_to_clip;
        over_the_ground.eye = eye;
        if (lit) {
            over_the_ground.day = day.ground;
        }
        if (fog) {
            over_the_ground.fog = Fog{glm::make_vec3(fog->colour.data()), fog->wall_start, fog->wall_end};
        }
        over_the_ground.reach = terrain::cover_reach(view_distance);
        over_the_ground.sway = terrain::cover_sway_at(rules, seconds_);
        cover_.draw(commands, extent, over_the_ground);
    }
}

} // namespace odl::render
