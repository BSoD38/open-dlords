#include "engine/scene/hero_figure.h"

#include "engine/data/character.h"
#include "engine/level/gear.h"
#include "engine/level/props.h"
#include "engine/model/world_transform.h"

#include <glm/gtc/type_ptr.hpp>

#include <exception>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace odl::scene {

namespace {

// In the order of `data::BodyTextureTable::ArmourPart`. The hands are bare.
constexpr level::WornArmour clothes{2, 2, 0, 2, 2};

} // namespace

HeroFigure::HeroFigure(const render::Device& device, VkRenderPass render_pass, const assets::Install& install,
                       const assets::Tables& tables, const assets::ModelLibrary& models)
    : install_(install), tables_(tables), models_(models), renderer_(device, render_pass) {}

void HeroFigure::show(std::uint8_t race, bool is_female, data::Look look) {
    const Shown wanted{data::player_body_type(race, is_female), look};
    if (shown_ == wanted) {
        return;
    }
    if (!shown_ || shown_->body_type != wanted.body_type) {
        seconds_ = 0;
    }
    shown_ = wanted;
    body_.reset();
    hair_.reset();
    renderer_.clear();
    try {
        load(wanted);
    } catch (const std::exception& error) {
        install_.report("the new character of body type " + std::to_string(wanted.body_type) + ": " + error.what());
    }
}

void HeroFigure::load(const Shown& wanted) {
    const auto number = static_cast<std::int32_t>(wanted.body_type);
    auto body = models_.load_body(wanted.body_type);
    if (!body) {
        return;
    }
    models_.dress_player(*body, level::texture_swaps_of_player(number, wanted.look, clothes, tables_.body_textures));
    body_ = renderer_.add(std::move(*body));

    const auto& drawable = renderer_.drawable(*body_);
    creature_ = {};
    creature_.body_type = wanted.body_type;
    creature_.number = level::player_number;
    creature_.transform = level::transform_of(creature_, tables_.bodies);
    if (const auto sphere = level::bounding_sphere_of(drawable, drawable.initial_pose(), creature_.transform)) {
        const auto centre = sphere->centre * level::world_units_per_level_unit;
        centre_ = glm::inverse(render::ModelRenderer::axis_conversion() *
                               glm::make_mat4(creature_.transform.data())) *
                  glm::vec4(centre.x, centre.y, centre.z, 1.0F);
        radius_ = sphere->radius * level::world_units_per_level_unit;
    }

    const auto hair = level::hair_of(number, wanted.look, 0, tables_.gear());
    if (!hair) {
        return;
    }
    const auto bone = hair->socket ? drawable.bone_of(tables_.attachments.sockets[*hair->socket]) : std::nullopt;
    auto model = !hair->socket ? models_.load_worn(hair->model, wanted.body_type)
                 : bone        ? models_.load_item_model(hair->model)
                               : std::nullopt;
    if (model) {
        hair_ = {renderer_.add(std::move(*model)), bone,
                 model::size_against_body(tables_.item_models.find(hair->model)->scale,
                                          tables_.bodies.body_type(wanted.body_type).model.scale)};
    }
}

void HeroFigure::advance(float seconds) {
    seconds_ += seconds;
}

model::Pose HeroFigure::pose_of(std::size_t model) const {
    const auto& drawable = renderer_.drawable(model);
    return drawable.pose(drawable.animation ? &*drawable.animation : nullptr, seconds_);
}

void HeroFigure::draw(VkCommandBuffer commands, VkExtent2D extent, const HeroShot& hero) {
    if (!body_) {
        return;
    }
    const VkClearAttachment farthest{VK_IMAGE_ASPECT_DEPTH_BIT, 0, {.depthStencil = {0.0F, 0}}};
    const VkClearRect everywhere{{{0, 0}, extent}, 0, 1};
    vkCmdClearAttachments(commands, 1, &farthest, 1, &everywhere);

    const auto pose = pose_of(*body_);
    creature_.position = hero.feet;
    const auto portrait = hero_of({creature_, &renderer_.drawable(*body_), &pose, centre_, radius_,
                                   tables_.prop_lights.usual, true},
                                  tables_.bodies, hero, 1.0F);
    render::ModelRenderer::Instance body{.model = *body_,
                                         .transform = glm::make_mat4(portrait.turned.transform.data())};
    body.lighting = render::Lighting{{&portrait.light, 1}, portrait.ambient, portrait.specular};
    body.pose = &pose;
    std::vector instances{body};
    std::optional<model::Pose> pose_of_hair;
    if (hair_ && hair_->bone) {
        instances.push_back(renderer_.attached(body, hair_->model, *hair_->bone, hair_->scale_relative_to_body));
    } else if (hair_) {
        pose_of_hair = pose_of(hair_->model);
        body.model = hair_->model;
        body.pose = &*pose_of_hair;
        instances.push_back(body);
    }
    render::View view;
    view.world = render::ModelRenderer::axis_conversion();
    view.projection = portrait.camera.view_projection;
    view.camera_position = portrait.camera.position;
    renderer_.draw(commands, extent, view, instances);
}

} // namespace odl::scene
