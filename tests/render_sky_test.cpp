#include "drawing.h"
#include "render_scenes.h"

#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/render/scenery_renderer.h"
#include "engine/render/sky_renderer.h"
#include "engine/render/targets.h"
#include "engine/sky/sky.h"
#include "engine/sky/sky_models.h"
#include "engine/terrain/day.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace odl;
using render::ModelRenderer;

namespace {

using render::SkyRenderer;

// The sky as a frame draws it, with a 90-degree vertical field of view.
struct SkyScene {
    explicit SkyScene(const render::Device& graphics, VkExtent2D size = frame_size)
        : target(graphics, size), renderer(graphics, target.render_pass()), device_(graphics) {
        look({0.0F, 0.0F, 1.0F});
    }
    ~SkyScene() { CHECK(device_.validation_messages() == 0); }

    void look(const glm::vec3& ahead, const glm::vec3& up = {0.0F, 1.0F, 0.0F}, float far_plane = 1.0e5F) {
        const auto size = target.extent();
        const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
        view.view_projection = ModelRenderer::perspective(glm::half_pi<float>(), aspect, 1.0F, far_plane) *
                           glm::lookAtLH(glm::vec3(0.0F), ahead, up);
    }
    // Straight up, with north at the top of the frame: east is on its left.
    void look_up() { look({0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}); }

    formats::Image draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { renderer.draw(commands, extent, view); }, blue);
    }

    render::OffscreenTarget target;
    SkyRenderer renderer;
    SkyRenderer::View view;

private:
    const render::Device& device_;
};

// The view direction through a point of the frame, in pixels from its top left, for a scene that looks north.
formats::Vec3 towards(float column, float row, VkExtent2D size = frame_size) {
    const auto width = static_cast<float>(size.width);
    const auto height = static_cast<float>(size.height);
    const auto direction =
        glm::normalize(glm::vec3{(column / width * 2.0F - 1.0F) * width / height, 1.0F - row / height * 2.0F, 1.0F});
    return {direction.x, direction.y, direction.z};
}

using Pixel = std::array<std::uint32_t, 2>;

Rgb pixel_at(const formats::Image& drawn, const Pixel& pixel) {
    const std::size_t at = (std::size_t{pixel[1]} * drawn.width + pixel[0]) * 4;
    return {std::to_integer<int>(drawn.rgba[at]), std::to_integer<int>(drawn.rgba[at + 1]),
            std::to_integer<int>(drawn.rgba[at + 2])};
}

// The pixels that are not the clear colour, row by row, each as its column and its row.
std::vector<Pixel> painted(const formats::Image& drawn) {
    std::vector<Pixel> pixels;
    for (std::uint32_t row = 0; row < drawn.height; ++row) {
        for (std::uint32_t column = 0; column < drawn.width; ++column) {
            if (pixel_at(drawn, {column, row}) != background) {
                pixels.push_back({column, row});
            }
        }
    }
    return pixels;
}

constexpr std::array<std::uint8_t, 3> night_fog{11, 15, 24};

SkyRenderer::Stars stars_at(double seconds, float strength = 0.8F) {
    return {strength, night_fog, seconds};
}

Rgb star_colour(std::uint8_t brightness, std::uint32_t star, std::uint32_t clock, float strength = 0.8F,
                const std::array<std::uint8_t, 3>& fog = night_fog) {
    const auto colour = sky::star_colour(brightness, sky::star_twinkle(sky::star_chance(star, clock)), fog, strength);
    return {colour[0], colour[1], colour[2]};
}

formats::Image square_of(std::uint32_t side, const Rgb& colour, std::uint8_t alpha = 255) {
    formats::Image made{side, side, true, {}};
    made.rgba.reserve(std::size_t{side} * side * 4);
    for (std::uint32_t i = 0; i < side * side; ++i) {
        for (const int part : {colour[0], colour[1], colour[2], int{alpha}}) {
            made.rgba.push_back(static_cast<std::byte>(part));
        }
    }
    return made;
}

// At 12 units to a texel and 16,384 units away, a moon texture of this size reaches three eighths
// of the way from the centre of the frame to its edges when it is looked at.
constexpr std::uint32_t moon_size = 1024;
constexpr float moon_half_extent = 0.375F;
// Its texture is seen mirrored left to right.
constexpr Quarters moon_quarters{green, red, black, white};

// A horizontal cloud quad, `size` wide and deep, with its centre that high above the camera.
sky::CloudQuad cloud_over(float size, float height, std::size_t image = 0, std::uint8_t opacity = 255) {
    const float half = size / 2.0F;
    return {{{{-half, height, -half}, {half, height, -half}, {half, height, half}, {-half, height, half}}},
            image,
            opacity};
}

// A cloud's texture seen from below, north at the top: its first row is in the south, and its
// first column in the east, which is on the left.
constexpr Quarters cloud_quarters{white, black, red, green};

Rgb mixed(const Rgb& over, float share, const Rgb& under = background) {
    Rgb colour{};
    for (std::size_t part = 0; part < 3; ++part) {
        colour[part] = static_cast<int>(
            std::lround(static_cast<float>(over[part]) * share + static_cast<float>(under[part]) * (1.0F - share)));
    }
    return colour;
}

} // namespace

TEST_CASE("a star is one pixel of the frame, in the colour its brightness and the fog give it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    scene.renderer.set_stars(std::vector<sky::Star>{{towards(40.5F, 20.5F), 200}});
    scene.view.stars = stars_at(0.0);

    const auto drawn = scene.draw();
    REQUIRE(painted(drawn) == std::vector<Pixel>{{40, 20}});
    CHECK(pixel_at(drawn, {40, 20}) == star_colour(200, 0, 0));

    SUBCASE("by the stars' intensity, and against the fog of the frame") {
        scene.view.stars = SkyRenderer::Stars{0.5F, {48, 108, 120}, 0.0};
        CHECK(pixel_at(scene.draw(), {40, 20}) == star_colour(200, 0, 0, 0.5F, {48, 108, 120}));
        CHECK(star_colour(200, 0, 0, 0.5F, {48, 108, 120}) != star_colour(200, 0, 0));
    }
    SUBCASE("not when the stars' intensity is zero, nor when the frame has none") {
        scene.view.stars = stars_at(0.0, 0.0F);
        CHECK(painted(scene.draw()).empty());
        scene.view.stars.reset();
        CHECK(painted(scene.draw()).empty());
    }
    SUBCASE("the stars it is given replace those it had") {
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(10.5F, 50.5F), 90}});
        CHECK(painted(scene.draw()) == std::vector<Pixel>{{10, 50}});
        scene.renderer.set_stars({});
        CHECK(painted(scene.draw()).empty());
    }
    SUBCASE("wherever the camera looks, a star keeps its direction in the sky") {
        const formats::Vec3 east{1.0F, 0.0F, 0.0F};
        scene.renderer.set_stars(std::vector<sky::Star>{{east, 200}});
        CHECK(painted(scene.draw()).empty());
        // A little to the left of the star and under it, so that it is right of the centre and above it.
        scene.look({1.0F, -0.1F, 0.1F});
        const auto pixels = painted(scene.draw());
        REQUIRE(pixels.size() == 1);
        CHECK(pixels[0][0] > 32);
        CHECK(pixels[0][0] < 40);
        CHECK(pixels[0][1] < 32);
        CHECK(pixels[0][1] > 24);
    }
}

TEST_CASE("the stars behind the camera and those outside the frame's edges are not drawn") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto behind = [](const formats::Vec3& direction) {
        return formats::Vec3{-direction.x, -direction.y, -direction.z};
    };
    scene.renderer.set_stars(std::vector<sky::Star>{
        {towards(3.5F, 60.5F), 255},
        {behind(towards(12.5F, 12.5F)), 255},
        {towards(70.5F, 30.5F), 255},
        {towards(30.5F, -5.5F), 255},
        {{1.0F, 0.0F, 0.0F}, 255},
        {towards(63.5F, 0.5F), 255},
    });
    scene.view.stars = stars_at(0.0);
    CHECK(painted(scene.draw()) == std::vector<Pixel>{{63, 0}, {3, 60}});
}

TEST_CASE("a star twinkles with the clock, each one at moments of its own") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    std::vector<sky::Star> stars;
    for (std::uint32_t star = 0; star < 8; ++star) {
        stars.push_back({towards(8.0F * static_cast<float>(star) + 2.5F, 30.5F), 120});
    }
    scene.renderer.set_stars(stars);

    // 20 twinkles a second, and 256 parts of the clock to each.
    const auto check_at = [&](double seconds, std::uint32_t clock) {
        CAPTURE(seconds);
        scene.view.stars = stars_at(seconds);
        const auto drawn = scene.draw();
        REQUIRE(painted(drawn).size() == stars.size());
        for (std::uint32_t star = 0; star < stars.size(); ++star) {
            CAPTURE(star);
            CHECK(pixel_at(drawn, {8 * star + 2, 30}) == star_colour(120, star, clock));
        }
    };
    check_at(0.0, 0);
    check_at(0.03, 153);
    check_at(0.11, 563);
    check_at(7.3, 37376);
    check_at(100000.25, 512001280);
    // Stars of one brightness are not of one colour, and a star is not of one colour for long.
    CHECK(star_colour(120, 4, 0) != star_colour(120, 5, 0));
    CHECK(star_colour(120, 5, 0) != star_colour(120, 5, 563));

    SUBCASE("for as long as the clock runs, which wraps after its last part") {
        // 2 to the power of 32 parts are 838,860.8 seconds.
        check_at(838860.8 + 0.11, 563);
    }
    SUBCASE("and is clamped between zero and full brightness") {
        const std::vector<sky::Star> ends{{towards(2.5F, 30.5F), 250}, {towards(10.5F, 30.5F), 3}};
        scene.renderer.set_stars(ends);
        // A quarter of a second, 1,280 parts, at which the first would go past and the second below.
        std::uint32_t quarter = 0;
        const auto twinkle_of = [&](std::uint32_t star) {
            return sky::star_twinkle(sky::star_chance(star, quarter * 1280));
        };
        while (twinkle_of(0) < 8 || twinkle_of(1) > -10) {
            ++quarter;
        }
        scene.view.stars = stars_at(quarter * 0.25, 0.5F);
        const auto drawn = scene.draw();
        CHECK(pixel_at(drawn, {2, 30}) == star_colour(250, 0, quarter * 1280, 0.5F));
        CHECK(pixel_at(drawn, {10, 30}) == star_colour(3, 1, quarter * 1280, 0.5F));
    }
}

TEST_CASE("a star is one pixel at the frame heights the game was played at, and larger in a taller frame") {
    CHECK(SkyRenderer::star_size(0) == 1);
    CHECK(SkyRenderer::star_size(600) == 1);
    CHECK(SkyRenderer::star_size(1080) == 1);
    CHECK(SkyRenderer::star_size(1200) == 1);
    CHECK(SkyRenderer::star_size(1439) == 1);
    CHECK(SkyRenderer::star_size(1440) == 2);
    CHECK(SkyRenderer::star_size(2160) == 3);
    CHECK(SkyRenderer::star_size(4320) == 6);

    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SUBCASE("two pixels wide and high from 1,440 lines, around its position") {
        const VkExtent2D tall_extent{64, 1440};
        SkyScene scene(*graphics, tall_extent);
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(40.7F, 700.7F, tall_extent), 200}});
        scene.view.stars = stars_at(0.0);
        const auto drawn = scene.draw();
        CHECK(painted(drawn) == std::vector<Pixel>{{40, 700}, {41, 700}, {40, 701}, {41, 701}});
        CHECK(pixel_at(drawn, {41, 701}) == star_colour(200, 0, 0));
    }
    SUBCASE("three from 2,160 lines, centred on the pixel it falls in") {
        const VkExtent2D taller{64, 2160};
        SkyScene scene(*graphics, taller);
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(40.7F, 700.7F, taller), 200}});
        scene.view.stars = stars_at(0.0);
        const auto pixels = painted(scene.draw());
        REQUIRE(pixels.size() == 9);
        CHECK(pixels.front() == Pixel{39, 699});
        CHECK(pixels.back() == Pixel{41, 701});
    }
}

TEST_CASE("the moon is a view-plane-aligned quad that shows its texture mirrored left to right") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    sky::Textures images;
    images.moon = quarters_of(moon_size);
    scene.renderer.set_textures(images);
    scene.view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
    check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_half_extent, moon_quarters);

    SUBCASE("with the red sky's clouds as with the usual ones") {
        scene.view.red_sky_clouds = true;
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_half_extent, moon_quarters);
    }
    SUBCASE("upright for the camera wherever in the sky it is") {
        const glm::vec3 rising = glm::normalize(glm::vec3{1.0F, 0.6F, 0.0F});
        scene.view.moon = rising;
        scene.look(rising);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_half_extent, moon_quarters);
        scene.view.moon = glm::vec3{0.0F, 1.0F, 0.0F};
        scene.look_up();
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_half_extent, moon_quarters);
    }
    SUBCASE("off-centre it does not turn to face the camera: it keeps its width and height on the view plane") {
        // Half as far to the right as ahead.
        const glm::vec3 aside = glm::normalize(glm::vec3{0.5F, 0.0F, 1.0F});
        scene.view.moon = aside;
        const auto drawn = scene.draw();
        const float ahead = sky::moon_distance * aside.z;
        const float half = static_cast<float>(moon_size) * sky::moon_units_a_pixel / 2.0F / ahead;
        check_colour(drawn, 0.5F + half - 0.04F, 0.1F, red);
        check_colour(drawn, 0.5F + half + 0.04F, 0.1F, background);
        check_colour(drawn, 0.5F - half + 0.04F, 0.1F, green);
        check_colour(drawn, 0.5F - half - 0.04F, 0.1F, background);
        check_colour(drawn, 0.6F, half - 0.04F, red);
        check_colour(drawn, 0.6F, half + 0.04F, background);
        check_colour(drawn, 0.6F, -half + 0.04F, white);
        check_colour(drawn, 0.6F, -half - 0.04F, background);
    }
    SUBCASE("as large as its texture is, at twelve units to a texel") {
        images.moon = quarters_of(moon_size / 2);
        scene.renderer.set_textures(images);
        check_quarters(scene.draw(), {0.0F, 0.0F}, moon_half_extent, moon_quarters);
    }
    SUBCASE("alpha-blended with the sky behind it by the alpha of its texture") {
        images.moon = quarters_of(moon_size, 128);
        scene.renderer.set_textures(images);
        const auto drawn = scene.draw();
        const float share = 128.0F / 255.0F;
        check_colour(drawn, -0.2F, 0.2F, mixed(green, share));
        check_colour(drawn, 0.2F, 0.2F, mixed(red, share));
        check_colour(drawn, 0.2F, -0.2F, mixed(white, share));
        images.moon = quarters_of(moon_size, 0);
        scene.renderer.set_textures(images);
        CHECK(painted(scene.draw()).empty());
    }
    SUBCASE("it is never clipped by the far plane") {
        scene.look({0.0F, 0.0F, 1.0F}, {0.0F, 1.0F, 0.0F}, 100.0F);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 2.0F * moon_half_extent, moon_quarters);
    }
    SUBCASE("not when the frame has none, nor without a texture for it") {
        scene.view.moon.reset();
        CHECK(painted(scene.draw()).empty());
        scene.view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
        scene.renderer.set_textures({});
        CHECK(painted(scene.draw()).empty());
    }
}

TEST_CASE("a cloud is a quad with its texture mapped to its four corners, seen from below") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    sky::Textures images;
    images.clouds = {quarters_of(4), square_of(1, {200, 100, 50})};
    images.red_sky_clouds = {square_of(1, {90, 20, 10}), quarters_of(4)};
    scene.renderer.set_textures(images);
    scene.look_up();
    // 1,000 wide and 1,000 above the camera: it reaches halfway to each edge of the frame.
    std::vector<sky::CloudQuad> clouds{cloud_over(1000.0F, 1000.0F)};
    scene.view.clouds = clouds;
    check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);

    SUBCASE("each corner at its own position: an edge that is twice as high projects half as far from the centre") {
        clouds[0].corners[2].y = 2000.0F;
        clouds[0].corners[3].y = 2000.0F;
        const auto drawn = scene.draw();
        // The centres of the texture's quarters are 1,750 and 1,250 above the camera.
        check_colour(drawn, 250.0F / 1750.0F, 250.0F / 1750.0F, black);
        check_colour(drawn, -250.0F / 1750.0F, 250.0F / 1750.0F, white);
        check_colour(drawn, 0.2F, -0.2F, green);
        check_colour(drawn, -0.2F, -0.2F, red);
        // Where the cloud is 1,800 above the camera, its edge is 500 of 1,800 from the centre.
        check_colour(drawn, 300.0F / 1800.0F, 300.0F / 1800.0F, black);
        check_colour(drawn, 0.3F, 300.0F / 1800.0F, background);
        check_colour(drawn, 0.0F, 0.3F, background);
        check_colour(drawn, 350.0F / 1150.0F, -350.0F / 1150.0F, green);
        check_colour(drawn, 0.4F, 0.1F, background);
    }
    SUBCASE("with the small texture when it is of the small kind") {
        clouds[0].texture = 1;
        const auto drawn = scene.draw();
        check_colour(drawn, 0.25F, 0.25F, {200, 100, 50});
        check_colour(drawn, -0.25F, -0.25F, {200, 100, 50});
        check_colour(drawn, 0.6F, 0.0F, background);
    }
    SUBCASE("with the red sky's textures under the red sky") {
        scene.view.red_sky_clouds = true;
        check_colour(scene.draw(), 0.25F, 0.25F, {90, 20, 10});
        clouds[0].texture = 1;
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);
    }
    SUBCASE("its texture wraps at its edges, where the last row is filtered with the first") {
        // A frame pixel is an eighth of a texel: the centre of the first is half of that past the edge.
        const float of_the_edge = 0.5F + 0.5F / 8.0F;
        const auto drawn = scene.draw();
        check_colour(drawn, -0.25F, 0.49F, mixed(white, of_the_edge, red));
        check_colour(drawn, 0.25F, 0.49F, mixed(black, of_the_edge, green));
    }
    SUBCASE("never clipped by the far plane, nor by the near plane") {
        scene.look({0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}, 100.0F);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);
        clouds[0] = cloud_over(0.5F, 0.5F);
        check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, cloud_quarters);
    }
    SUBCASE("the textures it is given replace those it had") {
        images.clouds[0] = square_of(2, {10, 200, 30});
        scene.renderer.set_textures(images);
        check_colour(scene.draw(), 0.25F, 0.25F, {10, 200, 30});
        scene.renderer.set_textures({});
        CHECK(painted(scene.draw()).empty());
    }
}

TEST_CASE("a cloud is modulated by the day's light, and blended by its opacity") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    sky::Textures images;
    images.clouds = {square_of(1, white), square_of(1, {255, 128, 0}, 128)};
    scene.renderer.set_textures(images);
    scene.look_up();
    std::vector<sky::CloudQuad> clouds{cloud_over(1000.0F, 1000.0F)};
    scene.view.clouds = clouds;

    SUBCASE("its texture times the light, which is truncated to integers of 255") {
        scene.view.cloud_light = {200.9F, 100.2F, 50.7F};
        check_colour(scene.draw(), 0.0F, 0.0F, {200, 100, 50});
        CHECK(pixel_at(scene.draw(), {32, 32}) == Rgb{200, 100, 50});
    }
    SUBCASE("alpha-blended with the sky behind it by its opacity of 255") {
        scene.view.cloud_light = {200.0F, 100.0F, 50.0F};
        clouds[0].opacity = sky::Clouds::full_opacity;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({200, 100, 50}, 48.0F / 255.0F));
        clouds[0].opacity = 7;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({200, 100, 50}, 7.0F / 255.0F));
    }
    SUBCASE("and by the alpha of its texture with it") {
        clouds[0].texture = 1;
        clouds[0].opacity = 128;
        const float share = 128.0F / 255.0F * 128.0F / 255.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({255, 128, 0}, share));
    }
    SUBCASE("the moon is not modulated by that light") {
        images.moon = square_of(moon_size, {250, 240, 230});
        scene.renderer.set_textures(images);
        scene.view.cloud_light = {10.0F, 10.0F, 10.0F};
        scene.view.clouds = {};
        scene.view.moon = glm::vec3{0.0F, 1.0F, 0.0F};
        check_colour(scene.draw(), 0.0F, 0.0F, {250, 240, 230});
    }
}

TEST_CASE("the sky is drawn in its order: the stars, the moon over them, and the clouds as they are given") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    sky::Textures images;
    images.moon = square_of(moon_size, {250, 240, 230});
    images.clouds = {square_of(1, red), square_of(1, green)};
    scene.renderer.set_textures(images);

    SUBCASE("a star behind the moon is hidden by it") {
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(30.5F, 30.5F), 255}, {towards(4.5F, 4.5F), 255}});
        scene.view.stars = stars_at(0.0);
        scene.view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
        const auto drawn = scene.draw();
        CHECK(pixel_at(drawn, {30, 30}) == Rgb{250, 240, 230});
        CHECK(pixel_at(drawn, {4, 4}) == star_colour(255, 1, 0));
    }
    SUBCASE("a cloud is over the moon") {
        scene.look_up();
        scene.view.moon = glm::vec3{0.0F, 1.0F, 0.0F};
        const std::vector<sky::CloudQuad> clouds{cloud_over(400.0F, 1000.0F)};
        scene.view.clouds = clouds;
        const auto drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, red);
        check_colour(drawn, 0.3F, 0.0F, {250, 240, 230});
    }
    SUBCASE("a later cloud is over an earlier one, whichever is the higher") {
        scene.look_up();
        std::vector<sky::CloudQuad> clouds{cloud_over(1000.0F, 1000.0F, 0), cloud_over(1000.0F, 2000.0F, 1)};
        scene.view.clouds = clouds;
        check_colour(scene.draw(), 0.0F, 0.0F, green);
        check_colour(scene.draw(), 0.4F, 0.4F, red);
        std::swap(clouds[0], clouds[1]);
        check_colour(scene.draw(), 0.0F, 0.0F, red);
    }
    SUBCASE("as many clouds as a frame has") {
        scene.look_up();
        std::vector<sky::CloudQuad> clouds;
        for (int i = 0; i < 100; ++i) {
            clouds.push_back(cloud_over(100.0F, 1000.0F, i == 99 ? 1 : 0));
        }
        scene.view.clouds = clouds;
        check_colour(scene.draw(), 0.0F, 0.0F, green);
    }
}

TEST_CASE("the sky writes no depth: what is drawn after it is in front of it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8));
    scene.look_at_it();
    SkyRenderer sky_renderer(*graphics, scene.target.render_pass());
    sky::Textures images;
    images.moon = square_of(moon_size, {250, 240, 230});
    images.clouds = {square_of(1, {90, 90, 90}), square_of(1, {90, 90, 90})};
    sky_renderer.set_textures(images);

    SkyRenderer::View view;
    view.view_projection = scene.view_projection;
    view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
    // A cloud quad perpendicular to the view axis, nearer than the sprite.
    const std::vector<sky::CloudQuad> clouds{
        {{{{-300.0F, 300.0F, 500.0F}, {300.0F, 300.0F, 500.0F}, {300.0F, -300.0F, 500.0F}, {-300.0F, -300.0F, 500.0F}}},
         0,
         255}};
    view.clouds = clouds;

    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            sky_renderer.draw(commands, extent, view);
            scene.renderer.draw(commands, extent, scene.view_projection, scene.camera_position);
        },
        blue);
    check_colour(drawn, -0.25F, 0.25F, red);
    check_colour(drawn, 0.25F, 0.25F, green);
    check_colour(drawn, -0.25F, -0.25F, white);
    check_colour(drawn, 0.25F, -0.25F, black);
    check_colour(drawn, 0.55F, 0.55F, {90, 90, 90});
    check_colour(drawn, 0.7F, 0.0F, background);

    SUBCASE("nor does it test depth: drawn last, it is over what is right in front of the camera") {
        scene.look_at_it(0.0F, 0.0F, 1.5);
        view.view_projection = scene.view_projection;
        const auto alone = scene.draw();
        const auto over = scene.target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.renderer.draw(commands, extent, scene.view_projection, scene.camera_position);
                sky_renderer.draw(commands, extent, view);
            },
            blue);
        // The sprite fills the view, and the cloud lies over the centre of it.
        for (const float side : {-0.8F, 0.8F}) {
            CHECK(colour_at(alone, side, side) != background);
            CHECK(colour_at(over, side, side) == colour_at(alone, side, side));
        }
        check_colour(over, 0.25F, 0.25F, {90, 90, 90});
        check_colour(over, -0.25F, -0.25F, {90, 90, 90});
    }
}

namespace {

// A wall that faces the viewer from the north, `distance` away: a quad of that half size with
// its texture upright, wound clockwise for the viewer.
sky::Dome wall_in_the_north(float half, float distance, const formats::Vec3& normal = {0.0F, 0.0F, -1.0F}) {
    sky::Dome dome;
    dome.vertices = {
        {{-half, -half, distance}, normal, {0.0F, 1.0F}},
        {{-half, half, distance}, normal, {0.0F, 0.0F}},
        {{half, half, distance}, normal, {1.0F, 0.0F}},
        {{half, -half, distance}, normal, {1.0F, 1.0F}},
    };
    dome.indices = {0, 1, 2, 0, 2, 3};
    dome.parts = {{0, 6, 0}};
    return dome;
}

// A wall large enough to cover the frame of a `SkyScene`.
sky::Dome wall_over_the_frame(const formats::Vec3& normal = {0.0F, 0.0F, -1.0F}) {
    return wall_in_the_north(2000.0F, 1000.0F, normal);
}

terrain::Sunlight light_at_the_viewer(const level::Colour& colour, float range = 1.0e9F) {
    terrain::Sunlight light;
    light.range = range;
    light.colour = colour;
    return light;
}

// A light so far behind the viewer that every point of a wall in the north gets all of it.
terrain::Sunlight even_light(const level::Colour& colour = {1.0F, 1.0F, 1.0F}) {
    terrain::Sunlight light;
    light.position = {0.0F, 0.0F, -1.0e7F};
    light.range = 1.0e10F;
    light.colour = colour;
    return light;
}

std::vector<model::Texture> textures_of(std::initializer_list<formats::Image> images) {
    std::vector<model::Texture> textures;
    for (const auto& image : images) {
        textures.push_back(texture("sky", 0, image));
    }
    return textures;
}

} // namespace

TEST_CASE("a model of the sky is drawn around the viewer with its texture, behind the rest of the sky") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto wall = wall_in_the_north(500.0F, 1000.0F);
    const auto textures = textures_of({quarters_of(4)});
    scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, textures}});
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light()}};
    scene.view.domes = domes;

    check_quarters(scene.draw(), {0.0F, 0.0F}, 1.0F, upright_quarters);

    SUBCASE("a star, the moon and a cloud are over it") {
        const auto sky_textures = textures_of({square_of(1, {60, 70, 80})});
        const auto wall_dome = wall_over_the_frame();
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall_dome, sky_textures}});
        sky::Textures images;
        images.moon = square_of(moon_size, {250, 240, 230});
        images.clouds = {square_of(1, red), square_of(1, green)};
        scene.renderer.set_textures(images);
        scene.renderer.set_stars(std::vector<sky::Star>{{towards(4.5F, 4.5F), 255}});
        scene.view.stars = stars_at(0.0);
        scene.view.moon = glm::vec3{0.0F, 0.0F, 1.0F};
        const std::vector<sky::CloudQuad> clouds{
            {{{{500.0F, 900.0F, 1000.0F}, {900.0F, 900.0F, 1000.0F}, {900.0F, 500.0F, 1000.0F}, {500.0F, 500.0F, 1000.0F}}},
             0,
             255}};
        scene.view.clouds = clouds;
        const auto drawn = scene.draw();
        CHECK(pixel_at(drawn, {4, 4}) == star_colour(255, 0, 0));
        check_colour(drawn, 0.0F, 0.0F, {250, 240, 230});
        check_colour(drawn, 0.7F, 0.7F, red);
        check_colour(drawn, -0.7F, -0.7F, {60, 70, 80});
        CHECK(painted(drawn).size() == std::size_t{frame_size.width} * frame_size.height);
    }

    SUBCASE("without a model for the view, or without the model that the view names, the rest is drawn alone") {
        scene.view.domes = {};
        CHECK(painted(scene.draw()).empty());
        const std::vector<SkyRenderer::Dome> missing{{1, 1.0F, even_light()}};
        scene.view.domes = missing;
        CHECK(painted(scene.draw()).empty());
        scene.view.domes = domes;
        scene.renderer.set_domes({});
        CHECK(painted(scene.draw()).empty());
    }
}

TEST_CASE("a model of the sky is lit by one light at the viewer: by the distance to it and the angle to the normal") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto textures = textures_of({square_of(1, white)});
    constexpr level::Colour colour{0.8F, 0.4F, 0.2F};
    const auto draw = [&](const sky::Dome& dome, const terrain::Sunlight& light) {
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&dome, textures}});
        const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, light}};
        scene.view.domes = domes;
        return scene.draw();
    };

    SUBCASE("a face that looks at the light, well within its range, takes all of it") {
        check_colour(draw(wall_over_the_frame(), light_at_the_viewer(colour)), 0.0F, 0.0F, {204, 102, 51});
    }
    SUBCASE("the light fades linearly to nothing at its range") {
        check_colour(draw(wall_over_the_frame(), light_at_the_viewer(colour, 4000.0F)), 0.0F, 0.0F, {153, 77, 38});
        check_colour(draw(wall_over_the_frame(), light_at_the_viewer(colour, 1250.0F)), 0.0F, 0.0F, {41, 20, 10});
        check_colour(draw(wall_over_the_frame(), light_at_the_viewer(colour, 900.0F)), 0.0F, 0.0F, black);
    }
    SUBCASE("it is scaled by the cosine of the angle between the normal and the direction to the light") {
        check_colour(draw(wall_over_the_frame({0.0F, 0.6F, -0.8F}), light_at_the_viewer(colour)), 0.0F, 0.0F,
                     {163, 82, 41});
        // The normal of a model's vertex need not be of unit length.
        check_colour(draw(wall_over_the_frame({0.0F, 6.0F, -8.0F}), light_at_the_viewer(colour)), 0.0F, 0.0F,
                     {163, 82, 41});
    }
    SUBCASE("a face that looks away from the light is black") {
        check_colour(draw(wall_over_the_frame({0.0F, 0.0F, 1.0F}), light_at_the_viewer(colour)), 0.0F, 0.0F, black);
    }
    SUBCASE("away from the centre the wall is farther and at an angle") {
        // Through the centre of that pixel the wall is 1125 units away, at 27 degrees.
        check_colour(draw(wall_over_the_frame(), light_at_the_viewer(colour, 4000.0F)), 0.5F, 0.0F, {130, 65, 33});
    }
    SUBCASE("what the light brings is capped at full before the angle is counted") {
        // Half of it, and a little more where the centre of that pixel is, just below the view axis.
        const auto drawn = draw(wall_over_the_frame({0.0F, 0.866025F, -0.5F}), light_at_the_viewer({2.0F, 4.0F, 1.0F}));
        check_colour(drawn, 0.0F, 0.0F, {131, 131, 131});
    }
    SUBCASE("it is modulated by the texture") {
        const auto tinted = textures_of({square_of(1, {100, 200, 50})});
        const auto wall_dome = wall_over_the_frame();
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall_dome, tinted}});
        const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, light_at_the_viewer(colour)}};
        scene.view.domes = domes;
        check_colour(scene.draw(), 0.0F, 0.0F, {80, 80, 10});
    }
}

TEST_CASE("a model of the sky shows the faces that are wound clockwise for the viewer, and not their backs") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto textures = textures_of({square_of(1, white)});
    auto wall = wall_over_the_frame();
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light()}};
    scene.view.domes = domes;

    scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, textures}});
    CHECK(painted(scene.draw()).size() == std::size_t{frame_size.width} * frame_size.height);

    wall.indices = {2, 1, 0, 3, 2, 0};
    scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, textures}});
    CHECK(painted(scene.draw()).empty());
}

TEST_CASE("the models of the sky are drawn in their order, each blended by its opacity over what is behind it") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto wall = wall_over_the_frame();
    const auto in_place = textures_of({square_of(1, {200, 100, 50})});
    const auto incoming = textures_of({square_of(1, {0, 200, 100})});
    scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, in_place}, {&wall, incoming}});
    std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light()}, {1, 0.25F, even_light()}};
    scene.view.domes = domes;

    check_colour(scene.draw(), 0.0F, 0.0F, mixed({0, 200, 100}, 0.25F, {200, 100, 50}));

    SUBCASE("more of it the further its fade has gone") {
        domes[1].opacity = 0.75F;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({0, 200, 100}, 0.75F, {200, 100, 50}));
    }
    SUBCASE("one without opacity is not drawn, and one of more than all of it is opaque") {
        domes[1].opacity = 0.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, {200, 100, 50});
        domes[1].opacity = 3.0F;
        check_colour(scene.draw(), 0.0F, 0.0F, {0, 200, 100});
    }
    SUBCASE("each by its own light") {
        domes[0].light = even_light({0.5F, 0.5F, 0.5F});
        domes[1].opacity = 0.5F;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({0, 200, 100}, 0.5F, {100, 50, 25}));
    }
    SUBCASE("the first over the clear colour") {
        domes[0].opacity = 0.5F;
        domes.pop_back();
        scene.view.domes = domes;
        check_colour(scene.draw(), 0.0F, 0.0F, mixed({200, 100, 50}, 0.5F));
    }
}

TEST_CASE("a model of the sky is clipped neither by the far plane nor by the near one") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto textures = textures_of({square_of(1, {60, 70, 80})});
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light()}};
    scene.view.domes = domes;
    const auto fills_the_frame = [&](const sky::Dome& dome) {
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&dome, textures}});
        const auto drawn = scene.draw();
        check_colour(drawn, 0.0F, 0.0F, {60, 70, 80});
        return painted(drawn).size() == std::size_t{frame_size.width} * frame_size.height;
    };

    // The scene's planes are 1 and 100,000 units away.
    CHECK(fills_the_frame(wall_in_the_north(1.0e7F, 5.0e6F)));
    CHECK(fills_the_frame(wall_in_the_north(1.0F, 0.5F)));
}

TEST_CASE("a model of the sky is around the viewer, which lights it, wherever the camera is") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    const auto wall = wall_in_the_north(250.0F, 1000.0F);
    const auto textures = textures_of({square_of(1, white)});
    scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, textures}});
    // Half of it reaches the middle of the wall.
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, light_at_the_viewer({0.8F, 0.4F, 0.2F}, 2000.0F)}};
    scene.view.domes = domes;

    check_colour(scene.draw(), 0.0F, 0.0F, {102, 51, 26});

    // The viewer is 500 units to the right of the camera and 250 above it.
    scene.view.viewer = {500.0F, 250.0F, 0.0F};
    const auto drawn = scene.draw();
    check_colour(drawn, 0.5F, 0.25F, {102, 51, 26});
    check_colour(drawn, 0.0F, 0.0F, background);
    check_colour(drawn, 0.2F, 0.25F, background);
    check_colour(drawn, 0.8F, 0.25F, background);
}

TEST_CASE("each part of a model of the sky has its texture, and a part without one is drawn white") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    SkyScene scene(*graphics);
    // Two walls side by side, each half of the frame.
    sky::Dome walls;
    const formats::Vec3 normal{0.0F, 0.0F, -1.0F};
    for (const float left : {-2000.0F, 0.0F}) {
        const auto first = static_cast<std::uint32_t>(walls.vertices.size());
        walls.vertices.push_back({{left, -2000.0F, 1000.0F}, normal, {0.0F, 1.0F}});
        walls.vertices.push_back({{left, 2000.0F, 1000.0F}, normal, {0.0F, 0.0F}});
        walls.vertices.push_back({{left + 2000.0F, 2000.0F, 1000.0F}, normal, {1.0F, 0.0F}});
        walls.vertices.push_back({{left + 2000.0F, -2000.0F, 1000.0F}, normal, {1.0F, 1.0F}});
        for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
            walls.indices.push_back(first + corner);
        }
    }
    auto textures = textures_of({square_of(1, red), square_of(1, green)});
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light({0.5F, 0.5F, 0.5F})}};
    scene.view.domes = domes;
    const auto draw = [&] {
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&walls, textures}});
        return scene.draw();
    };

    walls.parts = {{0, 6, 1}, {6, 6, 0}};
    auto drawn = draw();
    check_colour(drawn, -0.5F, 0.0F, {0, 128, 0});
    check_colour(drawn, 0.5F, 0.0F, {128, 0, 0});

    SUBCASE("white, in the light, without a texture") {
        walls.parts = {{0, 6, std::nullopt}, {6, 6, 0}};
        drawn = draw();
        check_colour(drawn, -0.5F, 0.0F, {128, 128, 128});
        check_colour(drawn, 0.5F, 0.0F, {128, 0, 0});
    }
    SUBCASE("and with a texture that the file does not have, or that has no pixels") {
        walls.parts = {{0, 6, 7}, {6, 6, 1}};
        textures[1].image = {};
        drawn = draw();
        check_colour(drawn, -0.5F, 0.0F, {128, 128, 128});
        check_colour(drawn, 0.5F, 0.0F, {128, 128, 128});
    }
    SUBCASE("a model without triangles draws nothing") {
        const sky::Dome empty;
        scene.renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&empty, textures}});
        CHECK(painted(scene.draw()).empty());
    }
}

TEST_CASE("a model of the sky writes no depth either") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    CoverScene scene(*graphics);
    scene.stand(quarters_of(8));
    scene.look_at_it();
    SkyRenderer sky_renderer(*graphics, scene.target.render_pass());
    // Nearer than the sprite.
    const auto wall = wall_in_the_north(1.0e4F, 100.0F);
    const auto textures = textures_of({square_of(1, {60, 70, 80})});
    sky_renderer.set_domes(std::vector<SkyRenderer::DomeModel>{{&wall, textures}});
    SkyRenderer::View view;
    view.view_projection = scene.view_projection;
    const std::vector<SkyRenderer::Dome> domes{{0, 1.0F, even_light()}};
    view.domes = domes;

    const auto drawn = scene.target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            sky_renderer.draw(commands, extent, view);
            scene.renderer.draw(commands, extent, scene.view_projection, scene.camera_position);
        },
        blue);
    check_colour(drawn, -0.25F, 0.25F, red);
    check_colour(drawn, 0.25F, -0.25F, black);
    check_colour(drawn, 0.7F, 0.0F, {60, 70, 80});
}
