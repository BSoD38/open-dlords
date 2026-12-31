#include "drawing.h"

#include "engine/render/device.h"
#include "engine/render/sprite_renderer.h"
#include "engine/render/targets.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

using namespace odl;
using ui::Filter;
using ui::Sprite;

namespace {

struct SpriteScene {
    explicit SpriteScene(const render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {}
    ~SpriteScene() { CHECK(device_.validation_messages() == 0); }

    formats::Image draw(const std::vector<Sprite>& sprites) {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { renderer.draw(commands, extent, sprites); }, blue);
    }

    render::OffscreenTarget target;
    render::SpriteRenderer renderer;

private:
    const render::Device& device_;
};

// Red, green, blue and alpha of each texel, in rows from the top.
formats::Image texture(std::uint32_t width, std::uint32_t height, std::initializer_list<std::uint8_t> rgba) {
    formats::Image made{width, height, true, {}};
    for (const auto value : rgba) {
        made.rgba.push_back(std::byte{value});
    }
    REQUIRE(made.rgba.size() == std::size_t{width} * height * 4);
    return made;
}

// Red and green over white and black.
formats::Image quarters() {
    return texture(2, 2, {255, 0, 0, 255, 0, 255, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255});
}

// The colour of the pixel that is `x` from the left and `y` from the top.
void check_pixel(const formats::Image& drawn, std::uint32_t x, std::uint32_t y, const Rgb& expected) {
    REQUIRE(x < drawn.width);
    REQUIRE(y < drawn.height);
    CAPTURE(x);
    CAPTURE(y);
    const std::size_t at = (std::size_t{y} * drawn.width + x) * 4;
    for (std::size_t i = 0; i < 3; ++i) {
        CAPTURE(i);
        CHECK(std::abs(std::to_integer<int>(drawn.rgba[at + i]) - expected[i]) <= slack);
    }
}

} // namespace

TEST_CASE("a sprite covers its rectangle of the screen with its rectangle of a texture") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SpriteScene scene(*graphics);
    scene.renderer.set_texture(3, quarters());
    CHECK(scene.renderer.has_texture(3));
    CHECK(!scene.renderer.has_texture(4));

    SUBCASE("a texel for a pixel, where both are of one size") {
        const auto drawn = scene.draw({{3, {0, 0, 2, 2}, {8, 16, 2, 2}}});
        check_pixel(drawn, 8, 16, red);
        check_pixel(drawn, 9, 16, green);
        check_pixel(drawn, 8, 17, white);
        check_pixel(drawn, 9, 17, black);
        for (const auto& [x, y] : {std::pair{7U, 16U}, {10U, 16U}, {8U, 15U}, {8U, 18U}}) {
            check_pixel(drawn, x, y, background);
        }
    }
    SUBCASE("each texel over several pixels, where the screen's is larger") {
        const auto drawn = scene.draw({{3, {0, 0, 2, 2}, {8, 16, 8, 6}}});
        check_pixel(drawn, 8, 16, red);
        check_pixel(drawn, 11, 18, red);
        check_pixel(drawn, 12, 16, green);
        check_pixel(drawn, 8, 19, white);
        check_pixel(drawn, 15, 21, black);
        check_pixel(drawn, 16, 21, background);
        check_pixel(drawn, 15, 22, background);
    }
    SUBCASE("with the part of the texture that it names, and nothing of what lies beside it") {
        // The right column, green over black, four times as wide.
        for (const auto filter : {Filter::Nearest, Filter::Linear}) {
            CAPTURE(static_cast<int>(filter));
            const auto drawn = scene.draw({{3, {1, 0, 1, 2}, {0, 0, 4, 2}, filter}});
            check_pixel(drawn, 0, 0, green);
            check_pixel(drawn, 3, 0, green);
            check_pixel(drawn, 0, 1, black);
            check_pixel(drawn, 3, 1, black);
        }
    }
    SUBCASE("with a blend of the texels between two of them, when it is filtered") {
        const auto drawn = scene.draw({{3, {0, 0, 2, 1}, {0, 0, 8, 1}, Filter::Linear}});
        check_pixel(drawn, 0, 0, red);
        check_pixel(drawn, 7, 0, green);
        // Half a pixel short of the border of the two texels.
        check_pixel(drawn, 3, 0, {159, 96, 0});
    }
}

TEST_CASE("a sprite that is drawn smaller than its texture shows the mean of its texels, when it blends the mip "
          "levels") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SpriteScene scene(*graphics);
    // 8 by 8 texels: the first row of each half is white and the others are black.
    formats::Image stripes{8, 8, true, {}};
    for (std::uint32_t texel = 0; texel < 64; ++texel) {
        stripes.rgba.insert(stripes.rgba.end(), 3, texel / 8 % 4 == 0 ? std::byte{255} : std::byte{0});
        stripes.rgba.push_back(std::byte{255});
    }
    scene.renderer.set_texture(0, stripes);
    // Each pixel of the sprite is 4 by 4 texels, of which 4 are white.
    auto drawn = scene.draw({{0, {0, 0, 8, 8}, {8, 16, 2, 2}, Filter::Trilinear}});
    for (const auto& [x, y] : {std::pair{8U, 16U}, {9U, 16U}, {8U, 17U}, {9U, 17U}}) {
        check_pixel(drawn, x, y, {64, 64, 64});
    }
    // Without the mip levels a pixel has what is at its middle alone, between the second and third rows of the four.
    for (const auto filter : {Filter::Nearest, Filter::Linear}) {
        drawn = scene.draw({{0, {0, 0, 8, 8}, {8, 16, 2, 2}, filter}});
        check_pixel(drawn, 8, 16, {0, 0, 0});
        check_pixel(drawn, 9, 17, {0, 0, 0});
    }
    // As large as its texture, it shows each texel as it is.
    drawn = scene.draw({{0, {0, 0, 8, 8}, {8, 16, 8, 8}, Filter::Trilinear}});
    check_pixel(drawn, 8, 16, white);
    check_pixel(drawn, 8, 17, black);
}

TEST_CASE("sprites are blended over what is drawn, in their order") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SpriteScene scene(*graphics);
    scene.renderer.set_texture(0, quarters());
    // A texel that shows nothing and a white one that is half transparent, their colours multiplied by their alpha.
    scene.renderer.set_texture(1, texture(2, 1, {0, 0, 0, 0, 128, 128, 128, 128}));

    SUBCASE("a transparent texel leaves the pixel, and a half transparent one mixes with it") {
        const auto drawn = scene.draw({{1, {0, 0, 2, 1}, {4, 4, 2, 1}}});
        check_pixel(drawn, 4, 4, background);
        check_pixel(drawn, 5, 4, {128, 128, 255});
    }
    SUBCASE("the colour of a sprite multiplies its texels, and its alpha lets the pixel through") {
        const ui::Rect white_texel{0, 1, 1, 1};
        const ui::Rect red_texel{0, 0, 1, 1};
        const auto drawn = scene.draw({{0, white_texel, {0, 0, 1, 1}, Filter::Nearest, {1.0F, 0.5F, 0.0F, 1.0F}},
                                       {0, white_texel, {1, 0, 1, 1}, Filter::Nearest, {1.0F, 1.0F, 1.0F, 0.5F}},
                                       {0, red_texel, {2, 0, 1, 1}, Filter::Nearest, {0.0F, 1.0F, 0.0F, 1.0F}}});
        check_pixel(drawn, 0, 0, {255, 128, 0});
        check_pixel(drawn, 1, 0, {128, 128, 255});
        check_pixel(drawn, 2, 0, black);
    }
    SUBCASE("a later sprite covers an earlier one, whatever their textures") {
        const Sprite reds{0, {0, 0, 1, 1}, {0, 0, 4, 4}};
        const Sprite greens{0, {1, 0, 1, 1}, {2, 2, 4, 4}};
        const Sprite veil{1, {1, 0, 1, 1}, {3, 3, 1, 1}};
        const auto drawn = scene.draw({reds, veil, greens, reds, veil});
        check_pixel(drawn, 0, 0, red);
        check_pixel(drawn, 2, 2, red);
        check_pixel(drawn, 3, 3, {255, 128, 128});
        check_pixel(drawn, 5, 5, green);
        check_pixel(drawn, 6, 6, background);
    }
    SUBCASE("a sprite of a texture that is not set is left out") {
        const auto drawn = scene.draw({{9, {0, 0, 1, 1}, {0, 0, 4, 4}}, {0, {1, 0, 1, 1}, {4, 0, 4, 4}}});
        check_pixel(drawn, 0, 0, background);
        check_pixel(drawn, 4, 0, green);
        check_pixel(scene.draw({}), 0, 0, background);
    }
    SUBCASE("a texture that is set again takes the place of the one before") {
        const Sprite second_texel{1, {1, 0, 1, 1}, {0, 0, 4, 4}};
        check_pixel(scene.draw({second_texel}), 1, 1, {128, 128, 255});
        scene.renderer.set_texture(1, quarters());
        check_pixel(scene.draw({second_texel}), 1, 1, green);
        check_pixel(scene.draw({{1, {0, 1, 1, 1}, {0, 0, 4, 4}}}), 1, 1, white);
    }
}

TEST_CASE("more sprites than the renderer has room for at first are all drawn") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SpriteScene scene(*graphics);
    scene.renderer.set_texture(0, quarters());
    std::vector<Sprite> sprites;
    for (std::uint32_t i = 0; i < 1000; ++i) {
        sprites.push_back({0, {0, 0, 1, 1}, {static_cast<float>(i % 32), static_cast<float>(i / 32), 1, 1}});
    }
    const auto drawn = scene.draw(sprites);
    check_pixel(drawn, 0, 0, red);
    check_pixel(drawn, 31, 30, red);
    check_pixel(drawn, 7, 31, red);
    check_pixel(drawn, 8, 31, background);
}
