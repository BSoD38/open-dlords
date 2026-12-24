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

void SceneryRenderer::add(ModelNumbers& numbers, std::size_t number, model::Drawable drawable, const char* what) {
    if (numbers.contains(number)) {
        throw RenderError("the scenery has " + std::string(what) + " " + std::to_string(number) + " already");
    }
    numbers.emplace(number, models_.add(std::move(drawable)));
}

void SceneryRenderer::set_model(std::size_t number, model::Drawable drawable) {
    add(models_by_number_, number, std::move(drawable), "model");
}

void SceneryRenderer::set_body(std::size_t number, model::Drawable drawable) {
    add(bodies_by_number_, number, std::move(drawable), "body");
}

void SceneryRenderer::set_item_model(std::size_t number, model::Drawable drawable) {
    add(item_models_by_number_, number, std::move(drawable), "item model");
}

SceneryRenderer::Props SceneryRenderer::made_of(std::uint32_t block, const std::vector<terrain::SceneryProp>& props,
                                                const ModelNumbers& numbers, const char* what) const {
    constexpr float full_light = 255.0F;
    Props made;
    made.low = glm::dvec3(std::numeric_limits<double>::max());
    made.high = glm::dvec3(std::numeric_limits<double>::lowest());
    made.props.reserve(props.size());
    for (const auto& prop : props) {
        const auto model = numbers.find(prop.model);
        if (model == numbers.end()) {
            throw RenderError("block " + std::to_string(block) + " has something of " + what + " " +
                              std::to_string(prop.model) + ", which the scenery was not given");
        }
        auto turned = glm::make_mat4(prop.placement.data());
        turned[3] = glm::vec4(0.0F, 0.0F, 0.0F, 1.0F);
        const auto centre = in_doubles(prop.centre);
        const auto place = in_doubles(prop.position);
        auto own_light = in_the_shared_sun;
        if (prop.factors) {
            own_light = static_cast<std::uint32_t>(made.own_light.size());
            made.own_light.push_back({*prop.factors, prop.shade});
        }
        made.props.push_back({static_cast<std::uint32_t>(model->second), own_light, turned, place, centre,
                              prop.radius, static_cast<float>(prop.shade) / full_light});
        made.low = glm::min(made.low, glm::min(centre - double{prop.radius}, place));
        made.high = glm::max(made.high, glm::max(centre + double{prop.radius}, place));
        // The leaves of a tree reach out of the ball the game takes it for.
        const auto drawn = models_.bound(model->second);
        const auto from_its_place = ModelRenderer::upright() * turned * glm::vec4(drawn.centre, 1.0F);
        const auto middle = place + glm::dvec3(glm::vec3(from_its_place));
        const double reach = double{drawn.radius} * glm::length(glm::vec3(turned[0]));
        made.low = glm::min(made.low, middle - reach);
        made.high = glm::max(made.high, middle + reach);
    }
    return made;
}

void SceneryRenderer::set_block(std::uint32_t number, const std::vector<terrain::SceneryProp>& props) {
    auto made = made_of(number, props, models_by_number_, "model");
    blocks_[number].scenery = std::move(made);
}

void SceneryRenderer::set_placed(std::uint32_t number, const std::vector<terrain::SceneryProp>& props) {
    auto made = made_of(number, props, models_by_number_, "model");
    blocks_[number].placed = std::move(made);
}

void SceneryRenderer::set_monsters(std::uint32_t number, const std::vector<terrain::SceneryProp>& monsters) {
    auto made = made_of(number, monsters, bodies_by_number_, "body");
    blocks_[number].monsters = std::move(made);
}

void SceneryRenderer::set_items(std::uint32_t number, const std::vector<terrain::SceneryProp>& items) {
    auto made = made_of(number, items, item_models_by_number_, "item model");
    blocks_[number].items = std::move(made);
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
        count += props_shown ? block.second.scenery.props.size() : 0;
        count += placed_shown ? block.second.placed.props.size() : 0;
    }
    return count;
}

std::size_t SceneryRenderer::monster_count() const {
    std::size_t count = 0;
    for (const auto& block : blocks_) {
        count += monsters_shown ? block.second.monsters.props.size() : 0;
    }
    return count;
}

std::size_t SceneryRenderer::item_count() const {
    std::size_t count = 0;
    for (const auto& block : blocks_) {
        count += items_shown ? block.second.items.props.size() : 0;
    }
    return count;
}

std::size_t SceneryRenderer::pose_in_sight(const View& view, std::size_t first, std::size_t last) {
    const auto monsters = std::span<const ModelRenderer::Placed>(placed_).subspan(first, last - first);
    const auto seen = models_.in_sight(view, monsters);
    bodies_in_sight_.clear();
    for (std::size_t monster = 0; monster < monsters.size(); ++monster) {
        if (seen[monster]) {
            bodies_in_sight_.push_back(monsters[monster].model);
        }
    }
    const auto in_sight = bodies_in_sight_.size();
    std::sort(bodies_in_sight_.begin(), bodies_in_sight_.end());
    bodies_in_sight_.erase(std::unique(bodies_in_sight_.begin(), bodies_in_sight_.end()), bodies_in_sight_.end());
    for (const auto body : bodies_in_sight_) {
        const auto& drawable = models_.drawable(body);
        if (drawable.animation) {
            models_.pose(drawable.posture(&*drawable.animation, static_cast<float>(seconds_)), body);
        }
    }
    return in_sight;
}

void SceneryRenderer::advance(float seconds) {
    models_.advance(seconds);
    seconds_ += std::max(seconds, 0.0F);
}

void SceneryRenderer::place(const Props& props, const glm::mat4& eye_to_clip, const glm::dvec3& eye,
                            double gone_at) {
    if (props.props.empty() || out_of_sight(eye_to_clip, {glm::vec3(props.low - eye), glm::vec3(props.high - eye)})) {
        return;
    }
    for (const auto& prop : props.props) {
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
        if (lit && prop.own_light == in_the_shared_sun) {
            copy.in_the_sun = {glm::vec3(prop.centre - eye), prop.radius, prop.shade};
        } else if (lit) {
            lit_on_their_own_.push_back({placed_.size() - 1, &prop, &props.own_light[prop.own_light]});
        }
    }
}

void SceneryRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& eye_to_clip,
                           const glm::dvec3& eye) {
    placed_.clear();
    lit_on_their_own_.clear();
    const double gone_at = terrain::prop_reach(view_distance).gone_at;
    if (gone_at >= 0.0) {
        for (const auto& held : blocks_) {
            if (props_shown) {
                place(held.second.scenery, eye_to_clip, eye, gone_at);
            }
            if (placed_shown) {
                place(held.second.placed, eye_to_clip, eye, gone_at);
            }
        }
    }
    const auto first_monster = placed_.size();
    if (gone_at >= 0.0 && monsters_shown) {
        for (const auto& held : blocks_) {
            place(held.second.monsters, eye_to_clip, eye, gone_at);
        }
    }
    const auto first_item = placed_.size();
    if (gone_at >= 0.0 && items_shown) {
        for (const auto& held : blocks_) {
            place(held.second.items, eye_to_clip, eye, gone_at);
        }
    }
    own_suns_.clear();
    own_suns_.reserve(lit_on_their_own_.size());
    for (const auto& own : lit_on_their_own_) {
        const glm::vec3 centre(own.prop->centre - eye);
        const auto sun = terrain::sunlight(rules, day.ground, hour, {centre.x, centre.y, centre.z}, own.prop->radius,
                                           own.light->shade, own.light->factors);
        own_suns_.push_back({as_glm(sun.place), sun.range, glm::make_vec3(sun.colour.data())});
        placed_[own.copy].lighting =
            Lighting{{&own_suns_.back(), 1}, glm::make_vec3(sun.ambient.data()), glm::vec3(0.0F)};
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
    monsters_in_sight_ = pose_in_sight(view, first_monster, first_item);
    const auto items_seen = models_.in_sight(view, std::span<const ModelRenderer::Placed>(placed_).subspan(first_item));
    items_in_sight_ = static_cast<std::size_t>(std::count(items_seen.begin(), items_seen.end(), true));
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
