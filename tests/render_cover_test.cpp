#include "drawing.h"
#include "render_scenes.h"

#include "engine/level/fog.h"
#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/render/scenery_renderer.h"
#include "engine/terrain/day.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <utility>
#include <vector>

using namespace odl;
using render::ModelRenderer;

namespace {

// Top left, top right, bottom left and bottom right of a sprite 1000 wide and high that is
// 1000 ahead, with its top edge that far to the right and that much deeper into the view.
std::array<glm::vec2, 4> swayed_corners(float aside, float deeper) {
    const float top = 1000.0F + deeper;
    return {{{(-500.0F + aside) / top, 500.0F / top},
             {(500.0F + aside) / top, 500.0F / top},
             {-0.5F, -0.5F},
             {0.5F, -0.5F}}};
}

} // namespace

TEST_CASE("a ground-cover sprite is a vertical billboard, perpendicular to the camera's horizontal view direction") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8));
    CHECK(scene.renderer.sprite_count() == 1);

    for (const float turned : {0.0F, 0.7F, glm::half_pi<float>(), 2.5F, -2.0F}) {
        CAPTURE(turned);
        scene.look_at_model(turned);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, upright_quarters);
        CHECK(scene.renderer.visible_sprites() == 1);
    }

    SUBCASE("it does not tilt back for a camera that pitches down at it") {
        const float down = glm::radians(30.0F);
        scene.look_at_model(0.4F, -down);
        const auto drawn = scene.draw();
        // Its top is nearer than its centre and its base farther.
        const float top = 500.0F * std::cos(down) / (1000.0F - 500.0F * std::sin(down));
        const float foot = -500.0F * std::cos(down) / (1000.0F + 500.0F * std::sin(down));
        check_colour(drawn, 0.2F, top - 0.12F, green);
        check_colour(drawn, 0.2F, top + 0.06F, background);
        check_colour(drawn, 0.2F, foot + 0.06F, black);
        check_colour(drawn, 0.2F, foot - 0.06F, background);
        check_colour(drawn, -0.2F, 0.2F, red);
    }
    SUBCASE("its texture wraps at its edges, where the top row is filtered with the bottom one") {
        scene.look_at_model();
        const auto drawn = scene.draw();
        // A frame pixel is 7/32 of a texel: the centre of the first is half of that past the edge.
        const float into_first = 0.5F * 7.0F / 32.0F;
        const auto at_top = [&](const Rgb& top, const Rgb& bottom) {
            level::Colour colour{};
            for (std::size_t part = 0; part < 3; ++part) {
                const float share = 0.5F + into_first;
                colour[part] = (static_cast<float>(top[part]) * share +
                                static_cast<float>(bottom[part]) * (1.0F - share)) / 255.0F;
            }
            return as_drawn(colour);
        };
        check_colour(drawn, -0.25F, 0.49F, at_top(red, white));
        check_colour(drawn, 0.25F, 0.49F, at_top(green, black));
    }
    SUBCASE("nor does it roll with a camera that rolls: its width stays horizontal") {
        const float rolled = glm::radians(30.0F);
        scene.camera_position = glm::dvec3{scene.centre.x, scene.centre.y, scene.centre.z} -
            glm::dvec3{0.0, 0.0, 1000.0};
        scene.view_projection = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                            glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, 0.0F, 1.0F),
                                          glm::vec3(std::sin(rolled), std::cos(rolled), 0.0F));
        const auto drawn = scene.draw();
        // The frame coordinates of a point that many units east of the sprite's centre and above it.
        const auto shown_at = [&](glm::vec2 place) {
            return glm::vec2{place.x * std::cos(rolled) - place.y * std::sin(rolled),
                             place.x * std::sin(rolled) + place.y * std::cos(rolled)} /
                   1000.0F;
        };
        const std::array<std::pair<glm::vec2, Rgb>, 4> corners{
            {{{-1.0F, 1.0F}, red}, {{1.0F, 1.0F}, green}, {{-1.0F, -1.0F}, white}, {{1.0F, -1.0F}, black}}};
        for (const auto& [corner, colour] : corners) {
            const auto inside = shown_at(corner * 400.0F);
            const auto outside = shown_at(corner * 575.0F);
            check_colour(drawn, inside.x, inside.y, colour);
            check_colour(drawn, outside.x, outside.y, background);
        }
        for (const glm::vec2 side : {glm::vec2{0.0F, 1.0F}, {1.0F, 0.0F}, {0.0F, -1.0F}, {-1.0F, 0.0F}}) {
            const auto outside = shown_at(side * 560.0F);
            check_colour(drawn, outside.x, outside.y, background);
        }
    }
    SUBCASE("seen from straight above it is edge-on, and covers no pixels") {
        scene.look_down_from(far_east, double{camera_height} + 1000.0, far_north);
        const auto drawn = scene.draw();
        for (const float at : {-0.4F, 0.0F, 0.4F}) {
            check_colour(drawn, at, 0.0F, background);
            check_colour(drawn, 0.0F, at, background);
        }
    }
    SUBCASE("the scenery can be drawn without it") {
        scene.look_at_model();
        scene.renderer.cover_shown = false;
        check_colour(scene.draw(), -0.25F, 0.25F, background);
        scene.renderer.cover_shown = true;
        check_colour(scene.draw(), -0.25F, 0.25F, red);
    }
    SUBCASE("it is dropped with its block") {
        scene.look_at_model();
        scene.renderer.drop_block(far_block);
        CHECK(scene.renderer.sprite_count() == 0);
        check_colour(scene.draw(), -0.25F, 0.25F, background);
        CHECK(scene.renderer.visible_sprites() == 0);
    }
}

TEST_CASE("a ground-cover sprite's texture coordinates run from the first texel to the last, not past it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    // One texel of each colour: the sprite's centre is the centre of the first, and its far
    // corner is where the four meet.
    scene.stand(quarters_of(2));
    scene.look_at_model();
    const auto drawn = scene.draw();
    const auto expected = [](glm::vec2 at) {
        // The distance from the centre of the first texel, in texels.
        const float across = std::abs(at.x);
        const float down = std::abs(at.y);
        level::Colour colour{};
        for (std::size_t part = 0; part < 3; ++part) {
            const auto of = [&](std::size_t quarter) { return static_cast<float>(upright_quarters[quarter][part]); };
            const float above = of(0) + (of(1) - of(0)) * across;
            const float below = of(2) + (of(3) - of(2)) * across;
            colour[part] = (above + (below - above) * down) / 255.0F;
        }
        return as_drawn(colour);
    };
    const float pixel = 1.0F / 32.0F;
    for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{8.0F, 0.0F}, std::pair{0.0F, -8.0F},
                               std::pair{13.0F, -13.0F}, std::pair{-10.0F, 10.0F}, std::pair{14.0F, 6.0F}}) {
        check_colour(drawn, x * pixel, y * pixel, expected(pixel_centre(x * pixel, y * pixel)));
    }
    // Red but for the half of a pixel of the frame.
    check_colour(drawn, 0.0F, 0.0F, {251, 8, 4});
}

TEST_CASE("every second sprite of a cell shows its texture mirrored") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8), 0.0F, true);
    for (const float turned : {0.0F, 2.0F}) {
        CAPTURE(turned);
        scene.look_at_model(turned);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, {green, red, black, white});
    }
}

TEST_CASE("a block's ground cover is drawn kind by kind, each sprite with its own size at its position") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 200, 100, 50), 0.0F);
    scene.renderer.set_sprite_kind(2, plain(4, 0, 255, 0), 0.0F);
    CHECK(scene.renderer.has_sprite_kind(2));
    CHECK(!scene.renderer.has_sprite_kind(3));
    // 1000 ahead of a camera that looks north: one to the left, two to the right, one above the other.
    scene.renderer.set_cover(far_block,
                             std::vector{
                                 sprite_at(from_far(400.0F, camera_height + 300.0F, 1000.0F), 400.0F, 200.0F, 2),
                                 sprite_at(from_far(-500.0F, camera_height, 1000.0F), 200.0F, 800.0F, 1),
                                 sprite_at(from_far(400.0F, camera_height - 300.0F, 1000.0F), 200.0F, 400.0F, 2),
                             });
    CHECK(scene.renderer.sprite_count() == 3);
    scene.look_from({far_east, double{camera_height}, far_north});
    const auto drawn = scene.draw();
    CHECK(scene.renderer.visible_sprites() == 3);
    check_corners(drawn, {{{-0.6F, 0.4F}, {-0.4F, 0.4F}, {-0.6F, -0.4F}, {-0.4F, -0.4F}}}, paint);
    check_corners(drawn, {{{0.2F, 0.4F}, {0.6F, 0.4F}, {0.2F, 0.2F}, {0.6F, 0.2F}}}, green);
    check_corners(drawn, {{{0.3F, -0.1F}, {0.5F, -0.1F}, {0.3F, -0.5F}, {0.5F, -0.5F}}}, green);

    SUBCASE("a block that is set again has what it was set to") {
        scene.renderer.set_cover(far_block,
                                 std::vector{sprite_at(from_far(0.0F, camera_height, 1000.0F), 400.0F, 400.0F, 1)});
        CHECK(scene.renderer.sprite_count() == 1);
        const auto again = scene.draw();
        check_corners(again, {{{-0.2F, 0.2F}, {0.2F, 0.2F}, {-0.2F, -0.2F}, {0.2F, -0.2F}}}, paint);
        check_colour(again, -0.5F, 0.0F, background);
        check_colour(again, 0.4F, 0.3F, background);
    }
    SUBCASE("a block without sprites has none") {
        scene.renderer.set_cover(far_block, {});
        CHECK(scene.renderer.sprite_count() == 0);
        check_colour(scene.draw(), -0.5F, 0.0F, background);
    }
    SUBCASE("a kind is set once, with a non-empty image, before the sprites of that kind") {
        CHECK_THROWS_AS(scene.renderer.set_sprite_kind(1, plain(4, 1, 2, 3), 0.0F), render::RenderError);
        CHECK_THROWS_AS(scene.renderer.set_sprite_kind(5, formats::Image{}, 0.0F), render::RenderError);
        CHECK(!scene.renderer.has_sprite_kind(5));
        CHECK_THROWS_AS(
            scene.renderer.set_cover(3, std::vector{sprite_at(from_far(0.0F, 0.0F, 0.0F), 1.0F, 1.0F, 7)}),
            render::RenderError);
        CHECK(scene.renderer.sprite_count() == 3);
        check_colour(scene.draw(), -0.5F, 0.0F, paint);
    }
}

TEST_CASE("a ground-cover sprite is alpha-tested: drawn opaque where the alpha of its texture is 40 of 255 or more") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    // The left half just under the alpha-test threshold, the right half just at it.
    formats::Image image{8, 8, true, {}};
    for (std::uint32_t at = 0; at < 64; ++at) {
        for (const int part : {200, 100, 50, at % 8 < 4 ? 39 : 40}) {
            image.rgba.push_back(static_cast<std::byte>(part));
        }
    }
    scene.stand(image);
    scene.look_at_model();
    const auto drawn = scene.draw();
    for (const float y : {-0.4F, 0.0F, 0.4F}) {
        check_colour(drawn, -0.25F, y, background);
        check_colour(drawn, 0.3F, y, paint);
        check_colour(drawn, 0.45F, y, paint);
    }
}

TEST_CASE("the ground cover is lit by the day's ground colour, scaled by the shade of each sprite") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 255, 255, 255), 0.0F);
    scene.renderer.set_sprite_kind(2, plain(4, 200, 100, 50), 0.0F);
    auto sunlit = sprite_at(from_far(-500.0F, camera_height, 1000.0F), 400.0F, 400.0F, 1);
    auto in_shade = sprite_at(from_far(0.0F, camera_height, 1000.0F), 400.0F, 400.0F, 1);
    in_shade.shade = 128;
    auto painted = sprite_at(from_far(500.0F, camera_height, 1000.0F), 400.0F, 400.0F, 2);
    painted.shade = 128;
    scene.renderer.set_cover(far_block, std::vector{sunlit, in_shade, painted});
    scene.look_from({far_east, double{camera_height}, far_north});
    scene.renderer.lit = true;
    scene.renderer.day.ground = {200.0F, 100.0F, 51.0F};
    scene.renderer.day.water = {7.0F, 7.0F, 7.0F};

    const auto drawn = scene.draw();
    check_colour(drawn, -0.5F, 0.0F, {200, 100, 51});
    // Each channel is the integer part of the day's times 128 of 255.
    check_colour(drawn, 0.0F, 0.0F, {100, 50, 25});
    check_colour(drawn, 0.5F, 0.0F, {78, 20, 5});

    SUBCASE("and none when the scenery is unlit") {
        scene.renderer.lit = false;
        const auto unlit = scene.draw();
        check_colour(unlit, -0.5F, 0.0F, white);
        check_colour(unlit, 0.0F, 0.0F, white);
        check_colour(unlit, 0.5F, 0.0F, paint);
    }
}

TEST_CASE("a light source on the ground lights the ground cover as it lights the ground at a sprite's foot") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 255, 255, 255), 0.0F);
    // Its foot is 200 under its centre.
    const auto centre = from_far(0.0F, camera_height, 1000.0F);
    auto sprite = sprite_at(centre, 400.0F, 400.0F);
    sprite.shade = 128;
    auto beyond = sprite_at(from_far(600.0F, camera_height, 1000.0F), 400.0F, 400.0F);
    beyond.shade = 128;
    scene.renderer.set_cover(far_block, std::vector{sprite, beyond});
    scene.look_from({far_east, double{camera_height}, far_north});
    scene.renderer.lit = true;
    scene.renderer.day.ground = {128.0F, 255.0F, 64.0F};
    scene.renderer.hour = 0.0F;
    // 300 over the corner of the sprite's cell, as high as its foot. The other sprite is in the
    // next cell along x.
    const formats::Vec3 corner{std::floor(centre.x / 1024.0F) * 1024.0F, centre.y - 200.0F,
                               std::floor(centre.z / 1024.0F) * 1024.0F};
    REQUIRE(std::floor(beyond.position.x / 1024.0F) * 1024.0F == corner.x + 1024.0F);
    scene.renderer.ground_lights = {{{corner.x, corner.y + 300.0F, corner.z}, 4096.0F, {255.0F, 255.0F, 255.0F}}};
    const auto expected = [&](const terrain::CoverSprite& of) {
        const auto lit = terrain::lit_under(scene.renderer.rules, scene.renderer.ground_lights, of.position.x,
                                            of.position.z, of.position.y - of.height / 2.0F, of.shade);
        const auto colour =
            terrain::cover_colour(scene.renderer.rules, lit.shade, scene.renderer.day.ground, lit.light,
                                  scene.renderer.hour);
        return Rgb{static_cast<int>(colour[0]), static_cast<int>(colour[1]), static_cast<int>(colour[2])};
    };

    // The shade under it is raised to 205, and 236 of 255 is that grey.
    CHECK(expected(sprite) == Rgb{197, 205, 193});
    CHECK(expected(beyond) != expected(sprite));
    auto drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, expected(sprite));
    check_colour(drawn, 0.6F, 0.0F, expected(beyond));

    SUBCASE("wherever in its cell the sprite is") {
        auto moved = sprite;
        moved.position.x = corner.x + 1000.0F;
        scene.renderer.set_cover(far_block, std::vector{moved});
        CHECK(expected(moved) == Rgb{197, 205, 193});
        check_colour(scene.draw(), (moved.position.x - centre.x) / 1000.0F, 0.0F, {197, 205, 193});
    }
    SUBCASE("the Steam release tints it a pale blue, by the hour") {
        scene.renderer.rules = terrain::steam_rules;
        CHECK(expected(sprite) == Rgb{79, 94, 179});
        drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, expected(sprite));
        check_colour(drawn, 0.6F, 0.0F, expected(beyond));
        scene.renderer.hour = 12.0F;
        CHECK(expected(sprite) != Rgb{79, 94, 179});
        check_colour(scene.draw(), 0.0F, 0.0F, expected(sprite));
    }
    SUBCASE("a light that does not reach the foot of a sprite leaves it in the light of the day") {
        scene.renderer.ground_lights[0].position.y = corner.y + 5000.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, {64, 128, 32});
    }
    SUBCASE("an unlit sprite takes none of it") {
        scene.renderer.lit = false;
        check_colour(scene.draw(), 0.0F, 0.0F, white);
    }
}

TEST_CASE("fog is applied to the ground cover as to the ground, by the view depth of a sprite") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(plain(4, 200, 100, 50));
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    const level::Colour own{200.0F / 255.0F, 100.0F / 255.0F, 50.0F / 255.0F};
    // The ranges for objects are not the ground's.
    scene.renderer.fog = level::Fog{haze, 500.0F, 1500.0F, 0.0F, 1.0F};

    for (const float turned : {0.0F, 1.1F}) {
        CAPTURE(turned);
        scene.look_at_model(turned);
        const auto drawn = scene.draw();
        // The same view depth at its edges as at its centre, though farther from the camera there.
        for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{0.45F, 0.45F}, std::pair{-0.45F, -0.3F}}) {
            check_colour(drawn, x, y, as_drawn(mixed(haze, own, 0.5F)));
        }
        check_colour(drawn, 0.0F, 0.0F, {100, 114, 25});
    }

    SUBCASE("and by the view depth of each of its corners, when they differ") {
        // From above, the top of the sprite is 250 nearer than its centre and its base 250 farther.
        const float down = glm::radians(30.0F);
        scene.look_at_model(0.0F, -down);
        const auto drawn = scene.draw();
        const auto left_at = [&](float y) {
            const float above_centre = 1000.0F * y / (std::cos(down) + y * std::sin(down));
            return level::Fog::factor(500.0F, 1500.0F, 1000.0F - above_centre * std::sin(down));
        };
        CHECK(left_at(500.0F * std::cos(down) / 750.0F) == doctest::Approx(0.75));
        CHECK(left_at(-500.0F * std::cos(down) / 1250.0F) == doctest::Approx(0.25));
        for (const float y : {0.5F, 0.3125F, 0.0F, -0.3125F}) {
            check_colour(drawn, 0.0F, y, as_drawn(mixed(haze, own, left_at(pixel_centre(0.0F, y).y))));
        }
    }
    SUBCASE("from the fog end on, a sprite is drawn in the fog colour alone") {
        scene.renderer.fog = level::Fog{haze, 500.0F, 900.0F, 0.0F, 1.0F};
        scene.look_at_model();
        check_colour(scene.draw(), 0.0F, 0.0F, as_drawn(haze));
    }
}

TEST_CASE("a ground-cover sprite fades out with its distance from the camera, and is gone before the view distance") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    const level::Colour own{200.0F / 255.0F, 100.0F / 255.0F, 50.0F / 255.0F};
    const level::Colour behind{0.0F, 0.0F, 1.0F};
    const auto faded = [&](float view_distance, float distance, float alpha = 1.0F) {
        const float kept = static_cast<float>(terrain::cover_opacity(terrain::cover_draw_distance(view_distance),
                                                                     distance));
        return as_drawn(mixed(behind, own, alpha * kept / 255.0F));
    };

    SUBCASE("from 0.66 of the view distance to 0.85 of it") {
        scene.stand(plain(4, 200, 100, 50));
        scene.look_at_model();
        for (const float view_distance : {1600.0F, 1500.0F, 1400.0F, 1300.0F, 1250.0F}) {
            CAPTURE(view_distance);
            scene.renderer.view_distance = view_distance;
            const auto drawn = scene.draw();
            check_colour(drawn, 0.0F, 0.0F, faded(view_distance, 1000.0F));
            // The whole sprite fades by the distance of its centre.
            check_colour(drawn, 0.45F, 0.45F, faded(view_distance, 1000.0F));
            CHECK(scene.renderer.visible_sprites() == 1);
        }
        scene.renderer.view_distance = 1600.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, paint);
        scene.renderer.view_distance = 1400.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, {144, 72, 108});

        // The distance is the same whatever direction the camera looks from: from above, its centre is 1000 away.
        scene.look_at_model(0.9F, -1.0F);
        check_colour(scene.draw(), 0.0F, 0.0F, faded(1400.0F, 1000.0F));
        // And off to the side of the view, at the same distance but a smaller view depth.
        const glm::dvec3 centre{scene.centre.x, scene.centre.y, scene.centre.z};
        scene.look_from(centre - glm::dvec3{0.0, 0.0, 1000.0}, 0.5F);
        check_colour(scene.draw(), -0.5F, 0.0F, faded(1400.0F, 1000.0F));

        // Its remaining opacity is an integer of 255: at 40 it is drawn, where 39.3 would not be.
        scene.look_at_model();
        scene.renderer.view_distance = 1218.4F;
        REQUIRE(terrain::cover_opacity(terrain::cover_draw_distance(1218.4F), 1000.0F) == 40);
        check_colour(scene.draw(), 0.0F, 0.0F, faded(1218.4F, 1000.0F));
        check_colour(scene.draw(), 0.0F, 0.0F, {31, 16, 223});

        // With less than 40 of 255 left of its alpha, nothing of it is drawn.
        scene.renderer.view_distance = 1210.0F;
        REQUIRE(terrain::cover_opacity(terrain::cover_draw_distance(1210.0F), 1000.0F) < 40);
        check_colour(scene.draw(), 0.0F, 0.0F, background);
        scene.renderer.view_distance = 1170.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, background);
    }
    SUBCASE("only then is it alpha-blended with what is behind it, by the alpha of its texture") {
        scene.stand(quarters_of(8, 128));
        scene.look_at_model();
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, upright_quarters);
        scene.renderer.view_distance = 1450.0F;
        const float kept = static_cast<float>(terrain::cover_opacity(terrain::cover_draw_distance(1450.0F), 1000.0F));
        REQUIRE(kept < 255.0F);
        REQUIRE(kept * 128.0F / 255.0F > 60.0F);
        const float left = kept / 255.0F * 128.0F / 255.0F;
        const auto drawn = scene.draw();
        check_colour(drawn, -0.25F, 0.25F, as_drawn(mixed(behind, {1.0F, 0.0F, 0.0F}, left)));
        check_colour(drawn, -0.25F, -0.25F, as_drawn(mixed(behind, {1.0F, 1.0F, 1.0F}, left)));
    }
    SUBCASE("a view distance that ends where the fade would start shows no ground cover") {
        scene.stand(plain(4, 200, 100, 50));
        scene.look_at_model();
        scene.renderer.view_distance = 0.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, background);
        CHECK(scene.renderer.visible_sprites() == 0);
    }
}

TEST_CASE("the wind displaces the top of a ground-cover sprite sideways and in view depth, its base stays fixed") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    const float turn = 2.0F * std::numbers::pi_v<float> / 1024.0F;
    // Where the sway is 32/1024 of a turn further on.
    scene.centre = from_far(390.0F, camera_height, 0.0F);
    REQUIRE(terrain::cover_phase_lead(scene.centre) == 0.0F);
    // For a kind that takes half of the wind's sway: the sideways and the view-depth displacement.
    const auto half = [&](float seconds) {
        const auto sway = terrain::cover_sway_at(scene.renderer.rules, double{seconds});
        return std::pair{0.5F * sway.amplitude * std::sin(sway.phase * turn),
                         0.5F * sway.amplitude * 1.5F * std::sin((sway.phase + 768.0F) * turn)};
    };

    SUBCASE("a kind that does not sway stands still") {
        scene.stand(plain(4, 200, 100, 50), 0.0F);
        scene.look_at_model();
        scene.renderer.advance(3.3F);
        check_corners(scene.draw(), swayed_corners(0.0F, 0.0F), paint);
    }
    SUBCASE("a kind sways by its share of the wind's amplitude, which depends on the release") {
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        scene.look_at_model();
        // As the wind starts the top is at its nearest: by half of one and a half times 256.
        CHECK(half(0.0F).first == 0.0F);
        CHECK(half(0.0F).second == doctest::Approx(-192.0));
        check_corners(scene.draw(), swayed_corners(0.0F, -192.0F), paint);

        scene.renderer.rules = terrain::steam_rules;
        check_corners(scene.draw(), swayed_corners(0.0F, -96.0F), paint);
    }
    SUBCASE("a sprite's phase lead on the wind depends on its position") {
        // A quarter of a turn further on: 256 steps of 12 units.
        scene.centre = from_far(390.0F + 3072.0F, camera_height, 0.0F);
        REQUIRE(terrain::cover_phase_lead(scene.centre) == 256.0F);
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        scene.look_at_model();
        check_corners(scene.draw(), swayed_corners(128.0F, 0.0F), paint);
    }
    SUBCASE("sideways is to the camera's right, and deeper is along its view direction, wherever that points") {
        scene.centre = from_far(390.0F + 3072.0F, camera_height, 0.0F);
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        for (const float turned : {1.3F, -2.6F}) {
            CAPTURE(turned);
            scene.look_at_model(turned);
            check_corners(scene.draw(), swayed_corners(128.0F, 0.0F), paint);
        }
        scene.centre = from_far(390.0F, camera_height, 0.0F);
        scene.renderer.set_cover(far_block, std::vector{sprite_at(scene.centre, 1000.0F, 1000.0F)});
        scene.look_at_model(2.2F);
        check_corners(scene.draw(), swayed_corners(0.0F, -192.0F), paint);
    }
    SUBCASE("the time advanced drives the wind") {
        scene.stand(plain(4, 200, 100, 50), 0.5F);
        scene.look_at_model();
        // A time at which the wind displaces the top well to one side.
        float seconds = 0.5F;
        while (std::abs(half(seconds).first) < 100.0F && seconds < 60.0F) {
            seconds += 0.0625F;
        }
        REQUIRE(std::abs(half(seconds).first) >= 100.0F);
        scene.renderer.advance(seconds);
        check_corners(scene.draw(), swayed_corners(half(seconds).first, half(seconds).second), paint);
    }
}

TEST_CASE("the ground cover of a block outside the view frustum, or wholly beyond the fade end, is not drawn") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SceneryScene scene(*graphics);
    scene.renderer.set_sprite_kind(1, plain(4, 200, 100, 50), 0.0F);
    scene.renderer.set_sprite_kind(2, plain(4, 200, 100, 50), 1.0F);
    const auto make_pair = [](std::uint16_t kind) {
        return std::vector{sprite_at(from_far(0.0F, camera_height, 1000.0F), 400.0F, 400.0F, kind),
                           sprite_at(from_far(300.0F, camera_height, 1300.0F), 400.0F, 400.0F, kind)};
    };
    scene.renderer.set_cover(far_block, make_pair(1));
    const glm::dvec3 camera_position{far_east, double{camera_height}, far_north};
    scene.look_from(camera_position);
    scene.draw();
    CHECK(scene.renderer.visible_sprites() == 2);
    // Behind the camera.
    scene.look_from(camera_position, std::numbers::pi_v<float>);
    scene.draw();
    CHECK(scene.renderer.visible_sprites() == 0);

    // The nearest of the block is 800 from the camera, and a sprite's fade ends at 0.85 of the view distance.
    scene.look_from(camera_position);
    scene.renderer.view_distance = 1000.0F;
    scene.draw();
    CHECK(scene.renderer.visible_sprites() == 2);
    scene.renderer.view_distance = 900.0F;
    scene.draw();
    CHECK(scene.renderer.visible_sprites() == 0);

    SUBCASE("it is drawn while the wind may bring the top of one of its sprites near enough") {
        // The wind can bring the top nearer by up to one and a half times 256 for a kind that sways fully.
        scene.renderer.set_cover(far_block, make_pair(2));
        scene.renderer.view_distance = 500.0F;
        scene.draw();
        CHECK(scene.renderer.visible_sprites() == 2);
        scene.renderer.view_distance = 480.0F;
        scene.draw();
        CHECK(scene.renderer.visible_sprites() == 0);
    }
}
