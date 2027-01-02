#include "drawing.h"
#include "render_scenes.h"

#include "engine/render/billboard_renderer.h"
#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/render/scenery_renderer.h"
#include "engine/render/targets.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>
#include <vector>

using namespace odl;
using render::ModelRenderer;

namespace {

// A camera at the origin with a 90-degree field of view: what is `deep` ahead of it shows `deep`
// to each side of the centre.
struct BillboardScene {
    explicit BillboardScene(const render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {
        look();
    }
    ~BillboardScene() { CHECK(device_.validation_messages() == 0); }

    // Yawed from world +z towards +x.
    void look(float turned = 0.0F) {
        const glm::vec3 ahead{std::sin(turned), 0.0F, std::cos(turned)};
        view.view_projection = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                               glm::lookAtLH(glm::vec3(0.0F), ahead, glm::vec3(0.0F, 1.0F, 0.0F));
    }

    formats::Image draw(const std::vector<effects::Billboard>& billboards, const render::Colour& over = blue,
                        const std::vector<effects::Lightning>& lightning = {}) {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, view, billboards, lightning);
            },
            over);
    }

    render::OffscreenTarget target;
    render::BillboardRenderer renderer;
    render::BillboardRenderer::View view;

private:
    const render::Device& device_;
};

formats::Image tinted(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t alpha) {
    formats::Image made{4, 4, true, {}};
    for (int i = 0; i < 16; ++i) {
        made.rgba.insert(made.rgba.end(), {std::byte{r}, std::byte{g}, std::byte{b}, std::byte{alpha}});
    }
    return made;
}

effects::Billboard billboard(const formats::Vec3& centre, float half_width, float half_height, std::uint16_t texture,
                             effects::Blend blend = effects::Blend::Alpha, float opacity = 1.0F) {
    return {centre, half_width, half_height, texture, 0, opacity, blend, false};
}

} // namespace

TEST_CASE("a billboard is a quad on the view plane, of its half extents at its depth, with a frame of its texture") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    BillboardScene scene(*graphics);
    scene.renderer.set_texture(7, std::vector{quarters_of(32), plain(32, 200, 100, 50)});
    CHECK(scene.renderer.has_texture(7));
    CHECK(!scene.renderer.has_texture(8));

    auto upright = billboard({-400.0F, 300.0F, 1000.0F}, 200.0F, 400.0F, 7);
    auto second_frame = upright;
    second_frame.frame = 1;
    check_corners(scene.draw({second_frame}), {{{-0.6F, 0.7F}, {-0.2F, 0.7F}, {-0.6F, -0.1F}, {-0.2F, -0.1F}}}, paint);
    const auto drawn = scene.draw({upright});
    CHECK(scene.renderer.drawn() == 1);
    check_colour(drawn, -0.5F, 0.5F, red);
    check_colour(drawn, -0.3F, 0.5F, green);
    check_colour(drawn, -0.5F, 0.1F, white);
    check_colour(drawn, -0.3F, 0.1F, black);

    SUBCASE("it faces the view plane wherever the camera looks, not the camera") {
        // 30 degrees: the billboard is as far ahead of the camera and 300 to the right of its axis.
        scene.look(glm::pi<float>() / 6.0F);
        const float cosine = std::cos(glm::pi<float>() / 6.0F);
        const float sine = 0.5F;
        const formats::Vec3 centre{300.0F * cosine + 1000.0F * sine, 0.0F, -300.0F * sine + 1000.0F * cosine};
        second_frame.centre = centre;
        second_frame.half_height = 200.0F;
        const auto turned = scene.draw({second_frame});
        check_corners(turned, {{{0.1F, 0.2F}, {0.5F, 0.2F}, {0.1F, -0.2F}, {0.5F, -0.2F}}}, paint);
    }
    SUBCASE("in the units of the view, by the length it is given for a world unit") {
        scene.view.world_unit = 1.0F / 16.0F;
        scene.view.camera_position = {100.0, 0.0, 0.0};
        // In level units: 1000 ahead and 200 to the right of a camera that is 100 to the right.
        const auto scaled = scene.draw({billboard({4800.0F, 0.0F, 16000.0F}, 3200.0F, 3200.0F, 7)});
        check_colour(scaled, 0.1F, 0.1F, red);
        check_colour(scaled, 0.3F, -0.1F, black);
        check_colour(scaled, -0.05F, 0.0F, background);
        check_colour(scaled, 0.45F, 0.0F, background);
    }
    SUBCASE("one of a texture not set or of a frame its texture lacks is left out") {
        auto third_frame = billboard({0.0F, 0.0F, 1000.0F}, 500.0F, 500.0F, 7);
        third_frame.frame = 2;
        const auto without =
            scene.draw({third_frame, billboard({0.0F, 0.0F, 1000.0F}, 500.0F, 500.0F, 8)});
        CHECK(scene.renderer.drawn() == 0);
        check_colour(without, 0.0F, 0.0F, background);
        check_colour(scene.draw({}), 0.0F, 0.0F, background);
    }
    SUBCASE("a texture is set once, with frames of one size") {
        CHECK_THROWS_AS(scene.renderer.set_texture(7, std::vector{plain(4, 1, 2, 3)}), render::RenderError);
        CHECK_THROWS_AS(scene.renderer.set_texture(9, std::vector{plain(4, 1, 2, 3), plain(8, 1, 2, 3)}),
                        render::RenderError);
        CHECK_THROWS_AS(scene.renderer.set_texture(9, std::vector<formats::Image>{}), render::RenderError);
        CHECK(!scene.renderer.has_texture(9));
    }
}

TEST_CASE("a billboard given two axes lies along them, each corner at its own depth, and texture 0 is its colour") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    BillboardScene scene(*graphics);
    scene.renderer.set_texture(7, std::vector{quarters_of(32)});
    // On the ground 500 under the camera, from 500 to 1,500 ahead: its far edge is a third as wide in the view.
    auto flat = billboard({0.0F, -500.0F, 1000.0F}, 500.0F, 500.0F, 0);
    flat.colour = {1.0F, 0.0F, 0.0F};
    flat.across = {1.0F, 0.0F, 0.0F};
    flat.up = {0.0F, 0.0F, 1.0F};
    auto drawn = scene.draw({flat});
    CHECK(scene.renderer.drawn() == 1);
    check_colour(drawn, 0.0F, -0.5F, red);
    check_colour(drawn, 0.4F, -0.5F, red);
    check_colour(drawn, -0.4F, -0.5F, red);
    check_colour(drawn, 0.6F, -0.5F, background);
    check_colour(drawn, 0.25F, -0.4F, red);
    check_colour(drawn, 0.45F, -0.4F, background);
    check_colour(drawn, 0.0F, -0.3F, background);
    check_colour(drawn, 0.0F, 0.0F, background);

    SUBCASE("the top of its texture is where its second axis points, the left where its first comes from") {
        flat.texture = 7;
        flat.colour = {1.0F, 1.0F, 1.0F};
        drawn = scene.draw({flat});
        check_colour(drawn, -0.2F, -0.4F, red);
        check_colour(drawn, 0.2F, -0.4F, green);
        check_colour(drawn, -0.2F, -0.7F, white);
        check_colour(drawn, 0.2F, -0.7F, black);
    }
    SUBCASE("one whose centre is beside or behind the camera is drawn where it is in view") {
        flat.centre = {0.0F, -500.0F, 0.0F};
        flat.half_width = 2000.0F;
        flat.half_height = 2000.0F;
        drawn = scene.draw({flat});
        CHECK(scene.renderer.drawn() == 1);
        check_colour(drawn, 0.0F, -0.5F, red);
        check_colour(drawn, 0.9F, -0.5F, red);
        check_colour(drawn, 0.0F, -0.2F, background);
    }
}

TEST_CASE("a billboard is blended over what is drawn already: by its alpha, added to it, or multiplied with it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    BillboardScene scene(*graphics);
    scene.renderer.set_texture(1, std::vector{tinted(200, 100, 50, 128)});
    scene.renderer.set_texture(2, std::vector{tinted(255, 255, 255, 0)});
    const render::Colour grey{0.4F, 0.4F, 0.4F, 1.0F};
    const formats::Vec3 left{-500.0F, 0.0F, 1000.0F};
    const formats::Vec3 middle{0.0F, 0.0F, 1000.0F};
    const formats::Vec3 right{500.0F, 0.0F, 1000.0F};
    using effects::Blend;

    const auto drawn = scene.draw({billboard(left, 200.0F, 200.0F, 1, Blend::Alpha),
                                   billboard(middle, 200.0F, 200.0F, 1, Blend::Additive),
                                   billboard(right, 200.0F, 200.0F, 1, Blend::Multiply)},
                                  grey);
    CHECK(scene.renderer.drawn() == 3);
    // 102 of 255 behind, and an alpha of 128 of 255.
    check_colour(drawn, -0.5F, 0.0F, {151, 101, 76});
    check_colour(drawn, 0.0F, 0.0F, {202, 152, 127});
    // The colour times what is behind it, and what is behind it times what the alpha leaves.
    check_colour(drawn, 0.5F, 0.0F, {131, 91, 71});
    check_colour(drawn, 0.25F, 0.0F, {102, 102, 102});

    SUBCASE("its opacity scales the alpha of its texture") {
        const auto fainter = scene.draw({billboard(left, 200.0F, 200.0F, 1, Blend::Alpha, 0.5F),
                                         billboard(middle, 200.0F, 200.0F, 1, Blend::Additive, 0.5F)},
                                        grey);
        check_colour(fainter, -0.5F, 0.0F, {127, 102, 89});
        check_colour(fainter, 0.0F, 0.0F, {152, 127, 115});
    }
    SUBCASE("its colour multiplies the colour of its texture") {
        auto lit = billboard(left, 200.0F, 200.0F, 1, Blend::Alpha);
        lit.colour = {0.5F, 1.0F, 0.0F};
        check_colour(scene.draw({lit}, grey), -0.5F, 0.0F, {101, 101, 51});
    }
    SUBCASE("a pixel whose alpha rounds to nothing is not drawn at all") {
        // Multiplied in, it would double what is behind it.
        const auto unseen = scene.draw({billboard(middle, 200.0F, 200.0F, 2, Blend::Multiply),
                                        billboard(left, 200.0F, 200.0F, 1, Blend::Multiply, 0.003F)},
                                       grey);
        check_colour(unseen, 0.0F, 0.0F, {102, 102, 102});
        check_colour(unseen, -0.5F, 0.0F, {102, 102, 102});
    }
    SUBCASE("billboards are drawn in the order given, whichever is nearer, since none writes its depth") {
        scene.renderer.set_texture(3, std::vector{plain(4, 0, 255, 0)});
        scene.renderer.set_texture(4, std::vector{plain(4, 255, 0, 0)});
        const auto near_billboard = billboard({0.0F, 0.0F, 500.0F}, 100.0F, 100.0F, 3);
        const auto far_one = billboard(middle, 200.0F, 200.0F, 4);
        check_colour(scene.draw({near_billboard, far_one}), 0.0F, 0.0F, red);
        check_colour(scene.draw({far_one, near_billboard}), 0.0F, 0.0F, green);
    }
}

TEST_CASE("a billboard is drawn between 256 and 49,152 world units ahead, and a particle fades out over the last "
          "fifth") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    BillboardScene scene(*graphics);
    scene.renderer.set_texture(1, std::vector{plain(4, 255, 255, 255)});
    const auto ahead = [](float depth, bool particle = false) {
        auto made = billboard({0.0F, 0.0F, depth}, depth * 0.5F, depth * 0.5F, 1);
        made.has_distance_fade = particle;
        return made;
    };
    check_colour(scene.draw({ahead(255.0F)}), 0.0F, 0.0F, background);
    CHECK(scene.renderer.drawn() == 0);
    check_colour(scene.draw({ahead(257.0F)}), 0.0F, 0.0F, white);
    check_colour(scene.draw({ahead(49000.0F)}), 0.0F, 0.0F, white);
    check_colour(scene.draw({ahead(49300.0F)}), 0.0F, 0.0F, background);
    // Behind the camera.
    check_colour(scene.draw({ahead(-1000.0F)}), 0.0F, 0.0F, background);

    check_colour(scene.draw({ahead(39000.0F, true)}), 0.0F, 0.0F, white);
    // Half way through the last fifth.
    check_colour(scene.draw({ahead(0.9F * 49152.0F, true)}), 0.0F, 0.0F, {127, 127, 255});
    check_colour(scene.draw({ahead(49100.0F, true)}), 0.0F, 0.0F, background);

    SUBCASE("the depths are in world units whatever the units of the view") {
        scene.view.world_unit = 1.0F / 16.0F;
        check_colour(scene.draw({ahead(255.0F)}), 0.0F, 0.0F, background);
        check_colour(scene.draw({ahead(300.0F)}), 0.0F, 0.0F, white);
        check_colour(scene.draw({ahead(49300.0F)}), 0.0F, 0.0F, background);
    }
}

namespace {

// The texture of lightning, each half of one alpha, and nothing over the right half when it has a gap.
formats::Image lightning_halves(std::uint8_t core, std::uint8_t glow, bool gap = false) {
    constexpr int side = 64;
    formats::Image made{side, side, true, {}};
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const auto alpha = gap && x >= side / 2 ? std::uint8_t{0} : y < side / 2 ? core : glow;
            made.rgba.insert(made.rgba.end(), {std::byte{255}, std::byte{255}, std::byte{255}, std::byte{alpha}});
        }
    }
    return made;
}

// Straight across the view from 0.8 to the left of its centre to 0.8 to the right, red at its
// start and with a glow that is blue at its end. The texture covers it once.
effects::Lightning straight_bolt() {
    const formats::Vec3 tangent{1600.0F, 0.0F, 0.0F};
    return {{-800.0F, 0.0F, 1000.0F}, {800.0F, 0.0F, 1000.0F}, tangent, tangent, 1600.0F, 0.0F, 1.0F,
            {1.0F, 0.0F, 0.0F},       {0.0F, 0.0F, 1.0F}};
}

constexpr render::Colour unlit{0.0F, 0.0F, 0.0F, 1.0F};

} // namespace

TEST_CASE("lightning is a strip along its curve that adds the core and the glow of its texture to what is there") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    BillboardScene scene(*graphics);
    auto bolt = straight_bolt();

    SUBCASE("its glow goes from one colour to the other and to half its opacity, and its width varies") {
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(0, 255)});
        // The same in level units.
        for (const float unit : {1.0F, 1.0F / 16.0F}) {
            CAPTURE(unit);
            scene.view.world_unit = unit;
            const auto drawn = scene.draw({}, unlit, {bolt});
            // At a fifth of its length, half a pixel past its middle and at four fifths.
            check_colour(drawn, -0.48F, 0.0F, {184, 0, 46});
            check_colour(drawn, 0.0F, 0.0F, {93, 0, 97});
            check_colour(drawn, 0.48F, 0.0F, {31, 0, 123});
            for (const float side : {-1.0F, 1.0F}) {
                check_colour(drawn, -0.48F, side * 0.2F, {184, 0, 46});
                check_colour(drawn, -0.48F, side * 0.32F, black);
                check_colour(drawn, 0.0F, side * 0.14F, {93, 0, 97});
                check_colour(drawn, 0.0F, side * 0.25F, black);
                check_colour(drawn, 0.48F, side * 0.45F, {31, 0, 123});
                check_colour(drawn, 0.48F, side * 0.65F, black);
            }
            check_colour(drawn, -0.85F, 0.0F, black);
            check_colour(drawn, 0.85F, 0.0F, black);
        }
        CHECK(scene.renderer.drawn() == 0);
        // Added to what is there, by its opacity.
        bolt.opacity = 0.5F;
        check_colour(scene.draw({}, {0.0F, 1.0F, 0.0F, 1.0F}, {bolt}), 0.0F, 0.0F, {48, 255, 48});
        // The billboards are drawn over it.
        scene.renderer.set_texture(7, std::vector{plain(4, 200, 100, 50)});
        check_colour(scene.draw({billboard({0.0F, 0.0F, 2000.0F}, 100.0F, 100.0F, 7)}, unlit, {bolt}), 0.0F, 0.0F,
                     paint);
    }
    SUBCASE("its core is as white as its texture is opaque, and one colour from end to end") {
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(128, 0)});
        const auto drawn = scene.draw({}, unlit, {bolt});
        check_colour(drawn, -0.48F, 0.0F, {128, 64, 64});
        check_colour(drawn, 0.48F, 0.0F, {128, 64, 64});
    }
    SUBCASE("a pixel of an alpha below 25 of 255 is left out") {
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(40, 0)});
        check_colour(scene.draw({}, unlit, {bolt}), 0.0F, 0.0F, {40, 6, 6});
        bolt.opacity = 0.5F;
        check_colour(scene.draw({}, unlit, {bolt}), 0.0F, 0.0F, black);
    }
    SUBCASE("its texture repeats along it, from where it is said to start") {
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(255, 0, true)});
        bolt.texture_length = 800.0F;
        auto drawn = scene.draw({}, unlit, {bolt});
        const auto check_quarters = [&](const std::array<Rgb, 4>& expected) {
            for (std::size_t i = 0; i < expected.size(); ++i) {
                check_colour(drawn, -0.6F + 0.4F * static_cast<float>(i), 0.0F, expected[i]);
            }
        };
        check_quarters({white, black, white, black});
        // The same in level units.
        scene.view.world_unit = 1.0F / 16.0F;
        bolt.texture_start = -2.5F;
        drawn = scene.draw({}, unlit, {bolt});
        check_quarters({black, white, black, white});
    }
    SUBCASE("the top of its texture is up when it runs from left to right, and down when it runs back") {
        auto texture = lightning_halves(255, 0);
        // The lower half of the core is transparent.
        for (std::size_t texel = 64 * 16; texel < 64 * 32; ++texel) {
            texture.rgba[texel * 4 + 3] = std::byte{0};
        }
        scene.renderer.set_texture(effects::lightning_texture, std::vector{texture});
        auto drawn = scene.draw({}, unlit, {bolt});
        check_colour(drawn, 0.0F, 0.1F, white);
        check_colour(drawn, 0.0F, -0.1F, black);
        std::swap(bolt.start, bolt.end);
        bolt.start_tangent.x = bolt.end_tangent.x = -1600.0F;
        drawn = scene.draw({}, unlit, {bolt});
        check_colour(drawn, 0.0F, 0.1F, black);
        check_colour(drawn, 0.0F, -0.1F, white);
    }
    SUBCASE("it bends along its tangents") {
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(255, 0)});
        bolt.start_tangent.y = 4000.0F;
        auto drawn = scene.draw({}, unlit, {bolt});
        check_colour(drawn, -0.48F, 0.5F, white);
        check_colour(drawn, -0.48F, 0.0F, black);
        bolt.start_tangent.y = 0.0F;
        bolt.end_tangent.y = 4000.0F;
        drawn = scene.draw({}, unlit, {bolt});
        check_colour(drawn, 0.48F, -0.5F, white);
        check_colour(drawn, 0.48F, 0.3F, black);
    }
    SUBCASE("without its texture nothing is drawn, nor of one that is a point or runs straight at the camera") {
        check_colour(scene.draw({}, unlit, {bolt}), 0.0F, 0.0F, black);
        scene.renderer.set_texture(effects::lightning_texture, std::vector{lightning_halves(255, 255)});
        auto point = bolt;
        point.end = point.start;
        point.start_tangent = {};
        point.end_tangent = {};
        auto ahead = bolt;
        ahead.start = {0.0F, 0.0F, 1000.0F};
        ahead.end = {0.0F, 0.0F, 3000.0F};
        ahead.start_tangent = {0.0F, 0.0F, 2000.0F};
        ahead.end_tangent = ahead.start_tangent;
        const auto drawn = scene.draw({}, unlit, {point, ahead});
        check_colour(drawn, 0.0F, 0.0F, black);
        check_colour(drawn, -0.8F, 0.0F, black);
    }
}

TEST_CASE("a billboard is hidden by what is nearer in the depth buffer") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8));
    scene.look_at_model();
    render::BillboardRenderer billboards(*graphics, scene.target.render_pass());
    billboards.set_texture(1, std::vector{plain(4, 200, 100, 50)});
    // One billboard behind the sprite and wider than it, and one in front of its top right quarter.
    const formats::Vec3 behind{scene.centre.x, scene.centre.y, scene.centre.z + 500.0F};
    const formats::Vec3 before{scene.centre.x + 125.0F, scene.centre.y + 125.0F, scene.centre.z - 500.0F};
    const std::vector<effects::Billboard> both{billboard(behind, 1200.0F, 600.0F, 1),
                                               billboard(before, 50.0F, 50.0F, 1)};
    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            scene.renderer.draw(commands, extent, scene.view_projection, scene.camera_position);
            billboards.draw(commands, extent, {scene.view_projection, scene.camera_position, 1.0F}, both);
        },
        blue);
    check_colour(drawn, -0.25F, 0.25F, red);
    check_colour(drawn, -0.25F, -0.25F, white);
    check_colour(drawn, 0.25F, -0.25F, black);
    check_colour(drawn, 0.25F, 0.25F, paint);
    check_colour(drawn, 0.65F, 0.0F, paint);
    check_colour(drawn, -0.65F, 0.0F, paint);
    CHECK(graphics->validation_messages() == 0);
}
