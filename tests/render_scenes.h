#pragma once

#include "drawing.h"

#include "engine/data/texture_rules.h"
#include "engine/formats/gr2.h"
#include "engine/formats/image.h"
#include "engine/formats/vec3.h"
#include "engine/level/lighting.h"
#include "engine/level/water.h"
#include "engine/model/drawable.h"
#include "engine/model/pose.h"
#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/render/scenery_renderer.h"
#include "engine/render/targets.h"
#include "engine/terrain/cover.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

inline odl::formats::Image image(std::uint32_t width, std::uint32_t height, std::initializer_list<std::uint8_t> rgba) {
    odl::formats::Image made{width, height, true, {}};
    for (const auto value : rgba) {
        made.rgba.push_back(std::byte{value});
    }
    return made;
}

inline odl::model::Texture texture(std::string name, std::uint8_t flags, odl::formats::Image pixels,
                                  odl::model::Texture::Source source = odl::model::Texture::Source::File) {
    return {std::move(name), source, odl::data::TextureTraits{flags, 0, 0}, std::move(pixels)};
}

// A camera-facing quad at depth z, as one batch. Its texture coordinates run from `from` at the
// top left to `to` at the bottom right.
inline void add_quad(odl::model::Mesh& mesh, float left, float bottom, float right, float top, float z,
                     std::optional<std::size_t> texture_index, bool clockwise = true, std::array<float, 2> from = {0, 0},
                     std::array<float, 2> to = {1, 1}) {
    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
    const odl::formats::Vec3 towards_camera{0, 0, -1};
    mesh.vertices.push_back({{left, bottom, z}, towards_camera, {from[0], to[1]}});
    mesh.vertices.push_back({{left, top, z}, towards_camera, {from[0], from[1]}});
    mesh.vertices.push_back({{right, top, z}, towards_camera, {to[0], from[1]}});
    mesh.vertices.push_back({{right, bottom, z}, towards_camera, {to[0], to[1]}});
    const auto first_index = static_cast<std::uint32_t>(mesh.indices.size());
    for (const std::uint32_t corner : {0u, 1u, 2u, 0u, 2u, 3u}) {
        mesh.indices.push_back(first + corner);
    }
    if (!clockwise) {
        std::swap(mesh.indices[first_index + 1], mesh.indices[first_index + 2]);
        std::swap(mesh.indices[first_index + 4], mesh.indices[first_index + 5]);
    }
    mesh.batches.push_back({first_index, 6, texture_index});
}

// Looks along +z from in front of the origin, x to the right and y up: an orthographic
// projection with one unit from the centre of the frame to each edge.
inline odl::render::View flat_view() {
    odl::render::View view;
    view.camera_position = {0.0F, 0.0F, -5.0F};
    view.camera = glm::lookAtLH(view.camera_position, glm::vec3(0.0F), glm::vec3(0.0F, 1.0F, 0.0F));
    view.projection = orthographic(1.0F, 0.1F, 20.0F);
    view.light_colour = glm::vec3(0.0F);
    view.ambient = glm::vec3(1.0F);
    return view;
}

struct Scene {
    explicit Scene(const odl::render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {}
    ~Scene() { CHECK(device_.validation_messages() == 0); }

    odl::formats::Image draw(const odl::render::View& view) {
        return target.render([&](VkCommandBuffer commands, VkExtent2D extent) { renderer.draw(commands, extent, view); },
                             blue);
    }
    odl::formats::Image draw(odl::model::Drawable drawable, const odl::render::View& view = flat_view()) {
        renderer.load(std::move(drawable));
        return draw(view);
    }

    odl::render::OffscreenTarget target;
    odl::render::ModelRenderer renderer;

private:
    const odl::render::Device& device_;
};

inline odl::model::Drawable one_mesh(std::vector<odl::model::Texture> textures, odl::model::Mesh mesh) {
    odl::model::Drawable drawable;
    drawable.textures = std::move(textures);
    drawable.meshes.push_back(std::move(mesh));
    return drawable;
}

inline const odl::level::WaveBumpMap flat_bump_map{1, 1, {0, 0}};

// Two texels of each, so that a sample well inside a half has one colour whatever the filtering.
inline const odl::formats::Image red_and_green =
    image(4, 1, {255, 0, 0, 255, 255, 0, 0, 255, 0, 255, 0, 255, 0, 255, 0, 255});

// `check_colour` reads the pixel whose centre is this far right of and below the point asked for.
inline constexpr float to_pixel_centre = 1.0F / 64.0F;
inline constexpr glm::vec3 straight_at_the_wall{0.0F, 0.0F, -1.0F};

// The colours at the top left of a quad, its top right, its bottom left and its bottom right.
using Quarters = std::array<Rgb, 4>;
inline constexpr Quarters upright_quarters{red, green, white, black};

// Red and green above white and black, each two texels wide and high.
inline odl::formats::Image four_quarters() {
    odl::formats::Image quarters{4, 4, true, {}};
    for (std::size_t y = 0; y < 4; ++y) {
        for (std::size_t x = 0; x < 4; ++x) {
            const Rgb colour = upright_quarters[y / 2 * 2 + x / 2];
            for (const int part : {colour[0], colour[1], colour[2], 255}) {
                quarters.rgba.push_back(static_cast<std::byte>(part));
            }
        }
    }
    return quarters;
}

// A quad of that size centred on `centre` shows the colours at the centres of its quarters, and
// nothing past its edges.
inline void check_quarters(const odl::formats::Image& drawn, glm::vec2 centre, float side, const Quarters& colours) {
    const float quarter = side / 4.0F;
    check_colour(drawn, centre.x - quarter, centre.y + quarter, colours[0]);
    check_colour(drawn, centre.x + quarter, centre.y + quarter, colours[1]);
    check_colour(drawn, centre.x - quarter, centre.y - quarter, colours[2]);
    check_colour(drawn, centre.x + quarter, centre.y - quarter, colours[3]);
    const float past = side / 2.0F + 0.05F;
    check_colour(drawn, centre.x - past, centre.y, background);
    check_colour(drawn, centre.x + past, centre.y, background);
    check_colour(drawn, centre.x, centre.y + past, background);
    check_colour(drawn, centre.x, centre.y - past, background);
}

inline constexpr odl::model::Matrix moved_to(float x, float y, float z) {
    return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
}

// A model with a bone at each of `bind_positions` and a leaf of that size and texture at each, all of
// them in phase with the wind.
inline odl::model::Drawable leafy(std::initializer_list<glm::vec3> bind_positions, float size, odl::formats::Image leaf) {
    odl::model::Drawable drawable;
    drawable.models = {{"tree", {}}};
    for (const auto& bind_position : bind_positions) {
        odl::formats::Gr2Transform there;
        there.position = {bind_position.x, bind_position.y, bind_position.z};
        drawable.models[0].bones.push_back({"LeafBase" + std::to_string(drawable.models[0].bones.size()), std::nullopt,
                                            there, moved_to(-bind_position.x, -bind_position.y, -bind_position.z)});
    }
    drawable.add_leaves({"leaf", std::move(leaf), size});
    for (auto& made : drawable.leaves) {
        made.phase_lead = 0.0F;
    }
    return drawable;
}

inline Rgb as_drawn(const odl::level::Colour& colour) {
    const auto part = [](float share) { return static_cast<int>(std::lround(std::clamp(share, 0.0F, 1.0F) * 255.0F)); };
    return {part(colour[0]), part(colour[1]), part(colour[2])};
}

inline odl::level::Colour mixed(const odl::level::Colour& fog, const odl::level::Colour& own, float left) {
    return {fog[0] + (own[0] - fog[0]) * left, fog[1] + (own[1] - fog[1]) * left, fog[2] + (own[2] - fog[2]) * left};
}

// The centre of the pixel that `check_colour` reads at x and y.
inline glm::vec2 pixel_centre(float x, float y) {
    return {x + to_pixel_centre, y - to_pixel_centre};
}

// The colours at the centres of the four quarters of the frame: top left, top right, bottom
// left, bottom right.
inline void check_quarters(const odl::formats::Image& drawn, const std::array<Rgb, 4>& expected) {
    check_colour(drawn, -0.5F, 0.5F, expected[0]);
    check_colour(drawn, 0.5F, 0.5F, expected[1]);
    check_colour(drawn, -0.5F, -0.5F, expected[2]);
    check_colour(drawn, 0.5F, -0.5F, expected[3]);
}

inline constexpr Rgb paint{200, 100, 50};
// Far enough from the world origin that a float resolves only eighths of a world unit there.
inline constexpr double far_east = 1.9e6;
inline constexpr double far_north = 1.7e6;

struct SceneryScene {
    explicit SceneryScene(const odl::render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {
        renderer.lit = false;
        renderer.view_distance = 1.0e7F;
    }
    ~SceneryScene() { CHECK(device_.validation_messages() == 0); }

    // As the terrain's scene looks: x to the right and z up the frame.
    void look_straight_at(double x, double z, float half) {
        constexpr double away = 1.0e6;
        camera_position = {x, away, z};
        const auto projection = orthographic(half, 1.0F, static_cast<float>(2.0 * away));
        view_projection =
            projection * glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, -1.0F, 0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    }

    void look_down_from(double x, double height, double z) {
        camera_position = {x, height, z};
        view_projection = odl::render::ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                      glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, -1.0F, 0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    }

    // A 90-degree field of view: what is `deep` ahead of the camera shows `deep` to each side of
    // the centre. Yawed from world +z towards +x, and pitched up from the horizontal.
    void look_from(const glm::dvec3& from, float turned = 0.0F, float up = 0.0F) {
        camera_position = from;
        const glm::vec3 ahead{std::sin(turned) * std::cos(up), std::sin(up), std::cos(turned) * std::cos(up)};
        view_projection = odl::render::ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                      glm::lookAtLH(glm::vec3(0.0F), ahead, glm::vec3(0.0F, 1.0F, 0.0F));
    }

    odl::formats::Image draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, view_projection, camera_position);
            },
            blue);
    }

    odl::render::OffscreenTarget target;
    odl::render::SceneryRenderer renderer;
    glm::mat4 view_projection{1.0F};
    glm::dvec3 camera_position{0.0};

private:
    const odl::render::Device& device_;
};

inline odl::formats::Vec3 from_far(float x, float y, float z) {
    return {static_cast<float>(far_east) + x, y, static_cast<float>(far_north) + z};
}

// The block that `far_east`, `far_north` lies in.
inline constexpr std::uint32_t far_block = 12 * 16 + 14;
inline constexpr float camera_height = 5000.0F;

// Red and green above white and black, each `side / 2` texels wide and high and of that alpha.
inline odl::formats::Image quarters_of(std::uint32_t side, std::uint8_t alpha = 255) {
    odl::formats::Image quarters{side, side, true, {}};
    for (std::uint32_t y = 0; y < side; ++y) {
        for (std::uint32_t x = 0; x < side; ++x) {
            const Rgb colour = upright_quarters[y / (side / 2) * 2 + x / (side / 2)];
            for (const int part : {colour[0], colour[1], colour[2], int{alpha}}) {
                quarters.rgba.push_back(static_cast<std::byte>(part));
            }
        }
    }
    return quarters;
}

inline odl::terrain::CoverSprite sprite_at(const odl::formats::Vec3& position, float width, float height,
                                           std::uint16_t kind = 1) {
    odl::terrain::CoverSprite sprite;
    sprite.kind = kind;
    sprite.position = position;
    sprite.width = width;
    sprite.height = height;
    sprite.shade = 255;
    return sprite;
}

// A scene with one sprite 1000 wide and high, and the camera 1000 from its centre whatever
// direction it looks at it from: the sprite reaches halfway to each edge of the frame.
struct CoverScene : SceneryScene {
    explicit CoverScene(const odl::render::Device& graphics) : SceneryScene(graphics) {}

    void stand(const odl::formats::Image& image, float sway = 0.0F, bool mirrored = false) {
        renderer.set_sprite_kind(1, image, sway);
        auto sprite = sprite_at(centre, 1000.0F, 1000.0F);
        sprite.mirrored = mirrored;
        renderer.set_cover(far_block, std::vector{sprite});
    }

    void look_at_it(float turned = 0.0F, float up = 0.0F, double from = 1000.0) {
        const glm::dvec3 ahead{std::sin(turned) * std::cos(up), std::sin(up), std::cos(turned) * std::cos(up)};
        look_from(glm::dvec3{centre.x, centre.y, centre.z} - from * ahead, turned, up);
    }

    odl::formats::Vec3 centre = from_far(0.0F, camera_height, 0.0F);
};

// The projected corners of a convex quad: the paint is just inside each and the background just outside it.
inline void check_corners(const odl::formats::Image& drawn, const std::array<glm::vec2, 4>& corners, const Rgb& colour) {
    const glm::vec2 centre = (corners[0] + corners[1] + corners[2] + corners[3]) / 4.0F;
    for (const auto& corner : corners) {
        const glm::vec2 inwards = glm::sign(centre - corner) * 0.05F;
        check_colour(drawn, corner.x + inwards.x, corner.y + inwards.y, colour);
        check_colour(drawn, corner.x - inwards.x, corner.y + inwards.y, background);
        check_colour(drawn, corner.x + inwards.x, corner.y - inwards.y, background);
    }
}
