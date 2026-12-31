#include "engine/render/scenery_renderer.h"

#include "engine/formats/terrain.h"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <limits>
#include <string>
#include <utility>

namespace odl::render {

namespace {

glm::dvec3 in_doubles(const formats::Vec3& position) {
    return {position.x, position.y, position.z};
}

glm::vec3 as_glm(const formats::Vec3& v) {
    return {v.x, v.y, v.z};
}

Sun to_render_sun(const terrain::Sun& sun) {
    return {as_glm(sun.offset_per_radius), as_glm(sun.offset), sun.range_per_radius, glm::make_vec3(sun.colour.data()),
            glm::make_vec3(sun.ambient.data()), sun.ambient_boost_in_shade, sun.ambient_boost_by_light};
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

void SceneryRenderer::add_animated(ModelNumbers& numbers, std::size_t number, model::Drawable drawable,
                                   const char* what) {
    const bool moves = drawable.animation && !drawable.animation->still();
    add(numbers, number, std::move(drawable), what);
    if (moves) {
        moving_models_.insert(static_cast<std::uint32_t>(numbers.at(number)));
    }
}

void SceneryRenderer::set_model(std::size_t number, model::Drawable drawable) {
    add_animated(models_by_number_, number, std::move(drawable), "model");
}

void SceneryRenderer::set_body(std::size_t number, model::Drawable drawable) {
    add_animated(bodies_by_number_, number, std::move(drawable), "body type");
}

void SceneryRenderer::set_item_model(std::size_t number, model::Drawable drawable) {
    add(item_models_by_number_, number, std::move(drawable), "item model");
}

void SceneryRenderer::set_worn_model(std::size_t item_model, std::size_t body_type, model::Drawable drawable) {
    if (has_worn_model(item_model, body_type)) {
        throw RenderError("the scenery has item model " + std::to_string(item_model) + " as body type " +
                          std::to_string(body_type) + " wears it already");
    }
    worn_by_number_.emplace(std::pair(item_model, body_type), models_.add(std::move(drawable)));
}

void SceneryRenderer::set_dressed_body(std::size_t body_type, std::vector<data::TextureSwap> swaps,
                                       model::Drawable drawable) {
    if (has_dressed_body(body_type, swaps)) {
        throw RenderError("the scenery has body type " + std::to_string(body_type) + " with those textures already");
    }
    dressed_by_number_.emplace(std::pair(body_type, std::move(swaps)), models_.add(std::move(drawable)));
}

SceneryRenderer::Props SceneryRenderer::make_props(std::uint32_t block, const std::vector<terrain::SceneryProp>& props,
                                                   const ModelNumbers& numbers, const char* what,
                                                   std::span<const terrain::ObjectLight> lights) const {
    Props made;
    made.lights.assign(lights.begin(), lights.end());
    made.low = glm::dvec3(std::numeric_limits<double>::max());
    made.high = glm::dvec3(std::numeric_limits<double>::lowest());
    made.props.reserve(props.size());
    for (const auto& prop : props) {
        const auto model = numbers.find(prop.model);
        if (model == numbers.end()) {
            throw RenderError("block " + std::to_string(block) + " has something of " + what + " " +
                              std::to_string(prop.model) + ", which the scenery was not given");
        }
        auto rotation_scale = glm::make_mat4(prop.transform.data());
        rotation_scale[3] = glm::vec4(0.0F, 0.0F, 0.0F, 1.0F);
        const auto centre = in_doubles(prop.centre);
        const auto position = in_doubles(prop.position);
        auto own_light = in_the_shared_sun;
        if (prop.factors) {
            own_light = static_cast<std::uint32_t>(made.own_light.size());
            made.own_light.push_back({*prop.factors});
        }
        made.props.push_back({static_cast<std::uint32_t>(model->second), own_light, rotation_scale, position, centre,
                              prop.radius, prop.shade, prop.ground, prop.without_highlight, prop.is_player});
        made.low = glm::min(made.low, glm::min(centre - double{prop.radius}, position));
        made.high = glm::max(made.high, glm::max(centre + double{prop.radius}, position));
        // Uses the renderer's bounding sphere too, as a tree's leaves extend beyond the game's. It
        // is for the model's current pose: an animation is assumed to move a vertex by no more than
        // the diameter of the prop's bounding sphere.
        const bool moves = moving_models_.contains(static_cast<std::uint32_t>(model->second));
        extend_bounds(made, position, rotation_scale, models_.bounding_sphere(model->second),
                      moves ? 2.0 * double{prop.radius} : 0.0);
        if (moves && std::ranges::find(made.moving, model->second) == made.moving.end()) {
            made.moving.push_back(static_cast<std::uint32_t>(model->second));
        }
    }
    return made;
}

void SceneryRenderer::extend_bounds(Props& props, const glm::dvec3& position, const glm::mat4& rotation_scale,
                                    const ModelRenderer::BoundingSphere& drawn, double margin) {
    const auto from_its_place = ModelRenderer::axis_conversion() * rotation_scale * glm::vec4(drawn.centre, 1.0F);
    const auto centre = position + glm::dvec3(glm::vec3(from_its_place));
    const double extent = double{drawn.radius} * glm::length(glm::vec3(rotation_scale[0])) + margin;
    props.low = glm::min(props.low, centre - extent);
    props.high = glm::max(props.high, centre + extent);
}

void SceneryRenderer::set_block(std::uint32_t number, const std::vector<terrain::SceneryProp>& props,
                                std::span<const terrain::ObjectLight> lights) {
    auto made = make_props(number, props, models_by_number_, "model", lights);
    blocks_[number].scenery = std::move(made);
}

void SceneryRenderer::set_placed(std::uint32_t number, const std::vector<terrain::SceneryProp>& props,
                                 std::span<const terrain::ObjectLight> lights,
                                 std::span<const model::Pose* const> poses) {
    auto made = make_props(number, props, models_by_number_, "model", lights);
    for (std::size_t i = 0; i < std::min(made.props.size(), poses.size()); ++i) {
        auto& prop = made.props[i];
        prop.pose = poses[i];
        if (prop.pose != nullptr) {
            // As for a model that moves: see `make_props`.
            extend_bounds(made, prop.position, prop.rotation_scale, models_.bounding_sphere(prop.model),
                          2.0 * double{prop.radius});
        }
    }
    blocks_[number].placed = std::move(made);
}

void SceneryRenderer::set_monsters(std::uint32_t number, const std::vector<terrain::SceneryProp>& monsters,
                                   std::span<const terrain::WornPiece> pieces,
                                   std::span<const terrain::DressedMonster> dressed, const Poses& poses) {
    auto made = make_props(number, monsters, bodies_by_number_, "body type");
    for (std::size_t i = 0; i < std::min(made.props.size(), poses.monsters.size()); ++i) {
        made.props[i].pose = poses.monsters[i];
    }
    const auto refuse = [&](const std::string& why) {
        throw RenderError("block " + std::to_string(number) + " has a monster that wears " + why);
    };
    std::vector<BareBody> bare_bodies;
    for (const auto& look : dressed) {
        if (look.monster >= monsters.size()) {
            refuse("other textures and is not of the block");
        }
        const auto body_type = monsters[look.monster].model;
        const auto found = dressed_by_number_.find({body_type, look.swaps});
        if (found == dressed_by_number_.end()) {
            refuse("textures on body type " + std::to_string(body_type) + " that the scenery was not given");
        }
        auto& model = made.props[look.monster].model;
        bare_bodies.push_back({static_cast<std::uint32_t>(look.monster), model});
        const bool moves = moving_models_.contains(model);
        model = static_cast<std::uint32_t>(found->second);
        if (moves) {
            made.moving.push_back(model);
        }
    }
    std::vector<Piece> worn;
    worn.reserve(pieces.size());
    for (const auto& piece : pieces) {
        if (piece.monster >= monsters.size()) {
            refuse("something and is not of the block");
        }
        const auto body_type = monsters[piece.monster].model;
        std::size_t model = 0;
        if (piece.bone) {
            const auto found = item_models_by_number_.find(piece.model);
            if (found == item_models_by_number_.end()) {
                refuse("item model " + std::to_string(piece.model) + ", which the scenery was not given");
            }
            if (*piece.bone >= models_.pose(bodies_by_number_.at(body_type)).bones.size()) {
                refuse("something at a bone that body type " + std::to_string(body_type) + " does not have");
            }
            model = found->second;
        } else {
            const auto found = worn_by_number_.find({piece.model, body_type});
            if (found == worn_by_number_.end()) {
                refuse("item model " + std::to_string(piece.model) + " as body type " + std::to_string(body_type) +
                       " wears it, which the scenery was not given");
            }
            model = found->second;
        }
        worn.push_back({static_cast<std::uint32_t>(piece.monster), static_cast<std::uint32_t>(model), piece.bone,
                        piece.scale_relative_to_body,
                        worn.size() < poses.pieces.size() ? poses.pieces[worn.size()] : nullptr});
    }
    for (const auto& piece : worn) {
        // The bounds are for the body's current pose. An animation is assumed to move a bone by no
        // more than the diameter of the body's bounding sphere.
        const auto& monster = made.props[piece.monster];
        auto rotation_scale = monster.rotation_scale;
        if (piece.bone) {
            rotation_scale = glm::scale(rotation_scale *
                                        glm::make_mat4(models_.pose(monster.model).bones[*piece.bone].data()),
                                        glm::vec3(piece.scale_relative_to_body));
        }
        extend_bounds(made, monster.position, rotation_scale, models_.bounding_sphere(piece.model),
                      2.0 * double{monster.radius});
    }
    auto& block = blocks_[number];
    block.monsters = std::move(made);
    block.pieces = std::move(worn);
    block.bare_bodies = std::move(bare_bodies);
}

void SceneryRenderer::set_items(std::uint32_t number, const std::vector<terrain::SceneryProp>& items) {
    auto made = make_props(number, items, item_models_by_number_, "item model");
    blocks_[number].items = std::move(made);
}

void SceneryRenderer::set_sprite_kind(std::size_t number, const formats::Image& image, float sway) {
    cover_.set_kind(number, image, sway);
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

void SceneryRenderer::pose(std::vector<std::uint32_t>& models) {
    std::sort(models.begin(), models.end());
    models.erase(std::unique(models.begin(), models.end()), models.end());
    for (const auto model : models) {
        const auto& drawable = models_.drawable(model);
        if (drawable.animation) {
            models_.set_pose(drawable.pose(&*drawable.animation, static_cast<float>(seconds_)), model);
        }
    }
}

std::size_t SceneryRenderer::count_visible(const View& view, std::size_t first, std::size_t last) const {
    const auto seen =
        models_.visible(view, std::span<const ModelRenderer::Instance>(instances_).subspan(first, last - first));
    return static_cast<std::size_t>(std::count(seen.begin(), seen.end(), true));
}

ModelRenderer::Instance SceneryRenderer::instance_of(const Prop& prop, const glm::dvec3& camera_position) {
    const glm::dvec3 from_camera = prop.position - camera_position;
    ModelRenderer::Instance instance;
    instance.model = prop.model;
    instance.pose = prop.pose;
    instance.transform = prop.rotation_scale;
    // The translation is in model-space axes, as `model::world_transform` produces it.
    instance.transform[3] = glm::vec4(static_cast<float>(from_camera.x), static_cast<float>(-from_camera.z),
                                      static_cast<float>(from_camera.y), 1.0F);
    return instance;
}

ModelRenderer::Instance SceneryRenderer::worn_by(const ModelRenderer::Instance& body, const Piece& piece) const {
    if (piece.bone) {
        return models_.attached(body, piece.model, *piece.bone, piece.scale_relative_to_body);
    }
    auto instance = body;
    instance.model = piece.model;
    instance.pose = piece.pose;
    return instance;
}

std::size_t SceneryRenderer::add_worn_instances(const View& view) {
    const auto first_piece = instances_.size();
    // The models of the pieces with their own skeleton, which are animated like the bodies.
    std::vector<std::uint32_t> animated;
    for (const auto& worn : worn_) {
        const auto& piece = *worn.piece;
        auto instance = worn_by(instances_[worn.instance], piece);
        instances_.push_back(instance);
        if (!piece.bone) {
            animated.push_back(piece.model);
        }
    }
    pose(animated);
    return count_visible(view, first_piece, instances_.size());
}

void SceneryRenderer::draw_monsters_alone(VkCommandBuffer commands, VkExtent2D extent, std::uint32_t block,
                                          const glm::mat4& view_projection, const glm::dvec3& camera_position,
                                          const Lighting& lighting) {
    const auto held = blocks_.find(block);
    if (held == blocks_.end()) {
        return;
    }
    std::vector<ModelRenderer::Instance> instances;
    for (const auto& monster : held->second.monsters.props) {
        instances.push_back(instance_of(monster, camera_position));
        instances.back().lighting = lighting;
    }
    for (const auto& piece : held->second.pieces) {
        auto instance = worn_by(instances[piece.monster], piece);
        instances.push_back(instance);
    }
    View view;
    view.world = ModelRenderer::axis_conversion();
    view.projection = view_projection;
    models_.draw(commands, extent, view, instances);
}

void SceneryRenderer::advance(float seconds) {
    models_.advance(seconds);
    seconds_ += std::max(seconds, 0.0F);
}

void SceneryRenderer::find_lights_in_reach(const Props& props) {
    // A ground light lights an object through the grid points around the object's centre, hence the extra reach.
    constexpr double round_a_centre = 3.0 * double{formats::Terrain::cell_size};
    lights_in_reach_.clear();
    ground_lights_in_reach_.clear();
    const auto away = [&](const formats::Vec3& position, bool level) {
        glm::dvec3 from{position.x, position.y, position.z};
        glm::dvec3 nearest = glm::clamp(from, props.low, props.high);
        if (level) {
            from.y = nearest.y = 0.0;
        }
        return glm::distance(from, nearest);
    };
    for (const auto& light : lights_) {
        if (away(light.position, false) < double{light.range}) {
            lights_in_reach_.push_back(light);
        }
    }
    for (const auto& light : ground_lights) {
        if (!rules.light_sources_tint && away(light.position, true) < double{light.radius} + round_a_centre) {
            ground_lights_in_reach_.push_back(light);
        }
    }
}

std::optional<SceneryRenderer::Beside> SceneryRenderer::lights_beside_the_sun(const Prop& prop,
                                                                              const data::LightFactors& of_the_prop,
                                                                              const glm::dvec3& camera_position) const {
    if (lights_in_reach_.empty()) {
        return std::nullopt;
    }
    const auto found = terrain::lights_beside_the_sun(
        lights_in_reach_,
        {static_cast<float>(prop.centre.x), static_cast<float>(prop.centre.y), static_cast<float>(prop.centre.z)},
        prop.radius, of_the_prop, prop.is_player);
    if (found.lights.empty()) {
        return std::nullopt;
    }
    Beside beside;
    for (const auto& light : found.lights) {
        const auto& at = lights_in_reach_[light.source].position;
        beside.lights.push_back({glm::vec3(glm::dvec3(at.x, at.y, at.z) - camera_position), light.range,
                                 glm::make_vec3(light.colour.data())});
    }
    beside.first_is_main = found.special_main;
    beside.ambient = glm::make_vec3(found.ambient.data());
    beside.specular = glm::make_vec3(found.specular.data());
    return beside;
}

void SceneryRenderer::add_instances(const Props& props, const glm::mat4& view_projection,
                                    const glm::dvec3& camera_position, double fade_end,
                                    std::vector<std::size_t>* instance_of_prop) {
    constexpr float full_light = 255.0F;
    if (instance_of_prop != nullptr) {
        instance_of_prop->assign(props.props.size(), no_instance);
    }
    if (props.props.empty() || outside_frustum(view_projection, {glm::vec3(props.low - camera_position),
                                                                 glm::vec3(props.high - camera_position)})) {
        return;
    }
    visible_moving_.insert(visible_moving_.end(), props.moving.begin(), props.moving.end());
    if (lit) {
        find_lights_in_reach(props);
    }
    for (const auto& prop : props.props) {
        const glm::dvec3 from_camera = prop.position - camera_position;
        if (glm::dot(from_camera, from_camera) > fade_end * fade_end) {
            continue;
        }
        if (instance_of_prop != nullptr) {
            (*instance_of_prop)[static_cast<std::size_t>(&prop - props.props.data())] = instances_.size();
        }
        auto& instance = instances_.emplace_back(instance_of(prop, camera_position));
        if (!lit) {
            continue;
        }
        const auto shade = ground_lights_in_reach_.empty()
                               ? prop.shade
                               : terrain::lit_under(rules, ground_lights_in_reach_, static_cast<float>(prop.centre.x),
                                                    static_cast<float>(prop.centre.z), prop.ground, prop.shade)
                                     .shade;
        if (prop.own_light != in_the_shared_sun) {
            const auto& own = props.own_light[prop.own_light];
            own_lit_.push_back({instances_.size() - 1, &prop, &own, shade,
                                lights_beside_the_sun(prop, own.factors, camera_position)});
            continue;
        }
        instance.sunlit = {glm::vec3(prop.centre - camera_position), prop.radius,
                           static_cast<float>(shade) / full_light};
        auto of_the_prop = factors;
        if (prop.without_highlight) {
            of_the_prop.specular = 0.0F;
        }
        if (const auto beside = lights_beside_the_sun(prop, of_the_prop, camera_position)) {
            const auto& kept = beside_.emplace_back(*beside);
            instance.sunlit->beside =
                &lighting_beside_.emplace_back(Lighting{kept.lights, kept.ambient, kept.specular});
            instance.sunlit->beside_is_main = kept.first_is_main;
        }
    }
}

void SceneryRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection,
                           const glm::dvec3& camera_position) {
    instances_.clear();
    own_lit_.clear();
    beside_.clear();
    lighting_beside_.clear();
    visible_moving_.clear();
    lights_ = object_lights;
    for (const auto& held : blocks_) {
        if (props_shown) {
            lights_.insert(lights_.end(), held.second.scenery.lights.begin(), held.second.scenery.lights.end());
        }
        if (placed_shown) {
            lights_.insert(lights_.end(), held.second.placed.lights.begin(), held.second.placed.lights.end());
        }
    }
    const double fade_end = terrain::prop_draw_distance(view_distance).fade_end;
    if (fade_end >= 0.0) {
        for (const auto& held : blocks_) {
            if (props_shown) {
                add_instances(held.second.scenery, view_projection, camera_position, fade_end);
            }
            if (placed_shown) {
                add_instances(held.second.placed, view_projection, camera_position, fade_end);
            }
        }
    }
    const auto first_monster = instances_.size();
    worn_.clear();
    if (fade_end >= 0.0 && monsters_shown) {
        for (const auto& held : blocks_) {
            add_instances(held.second.monsters, view_projection, camera_position, fade_end, &instance_of_prop_);
            for (const auto& bare : held.second.bare_bodies) {
                if (!gear_shown && instance_of_prop_[bare.monster] != no_instance) {
                    instances_[instance_of_prop_[bare.monster]].model = bare.model;
                }
            }
            for (const auto& piece : held.second.pieces) {
                if (gear_shown && instance_of_prop_[piece.monster] != no_instance) {
                    worn_.push_back({instance_of_prop_[piece.monster], &piece});
                }
            }
        }
    }
    pose(visible_moving_);
    const auto first_item = instances_.size();
    if (fade_end >= 0.0 && items_shown) {
        for (const auto& held : blocks_) {
            add_instances(held.second.items, view_projection, camera_position, fade_end);
        }
    }
    own_suns_.clear();
    std::size_t light_count = own_lit_.size();
    for (const auto& own : own_lit_) {
        light_count += own.beside ? own.beside->lights.size() : 0;
    }
    // The instances keep spans into `own_suns_`, so it must not reallocate.
    own_suns_.reserve(light_count);
    for (const auto& own : own_lit_) {
        const glm::vec3 centre(own.prop->centre - camera_position);
        const auto sun = terrain::sunlight(rules, day.ground, hour, {centre.x, centre.y, centre.z}, own.prop->radius,
                                           own.shade, own.light->factors);
        const Light of_the_sun{as_glm(sun.position), sun.range, glm::make_vec3(sun.colour.data())};
        Lighting lighting{{}, glm::make_vec3(sun.ambient.data()), glm::vec3(0.0F)};
        const auto first = own_suns_.size();
        if (!own.beside) {
            own_suns_.push_back(of_the_sun);
        } else {
            const auto& beside = own.beside->lights;
            const std::ptrdiff_t before_the_sun = own.beside->first_is_main ? 1 : 0;
            own_suns_.insert(own_suns_.end(), beside.begin(), beside.begin() + before_the_sun);
            own_suns_.push_back(of_the_sun);
            own_suns_.insert(own_suns_.end(), beside.begin() + before_the_sun, beside.end());
            lighting.ambient += own.beside->ambient;
            lighting.specular = own.beside->specular;
        }
        lighting.lights = std::span(own_suns_).subspan(first);
        instances_[own.instance].lighting = lighting;
    }

    View view;
    view.world = ModelRenderer::axis_conversion();
    view.projection = view_projection;
    view.leaves = model::leaf_sway_at(seconds_);
    if (lit) {
        view.sun = to_render_sun(terrain::sun_of(rules, day.ground, hour, factors));
    }
    if (fog) {
        view.fog = Fog{glm::make_vec3(fog->colour.data()), fog->start, fog->end};
    }
    visible_monsters_ = count_visible(view, first_monster, first_item);
    visible_items_ = count_visible(view, first_item, instances_.size());
    visible_pieces_ = add_worn_instances(view);
    models_.draw(commands, extent, view, instances_);

    if (cover_shown) {
        CoverRenderer::View cover_view;
        cover_view.view_projection = view_projection;
        cover_view.camera_position = camera_position;
        if (lit) {
            cover_view.day = day.ground;
        }
        if (fog) {
            cover_view.fog = Fog{glm::make_vec3(fog->colour.data()), fog->wall_start, fog->wall_end};
        }
        cover_view.draw_distance = terrain::cover_draw_distance(view_distance);
        cover_view.sway = terrain::cover_sway_at(rules, seconds_);
        const GroundLights on_the_ground{rules, ground_lights, hour};
        cover_view.lights = &on_the_ground;
        cover_.draw(commands, extent, cover_view);
    }
}

} // namespace odl::render
