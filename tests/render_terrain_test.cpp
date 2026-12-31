#include "drawing.h"
#include "render_scenes.h"

#include "engine/level/fog.h"
#include "engine/level/water.h"
#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/render/targets.h"
#include "engine/render/terrain_renderer.h"
#include "engine/terrain/day.h"
#include "engine/terrain/ground.h"

#include <doctest/doctest.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <span>
#include <utility>
#include <vector>

using namespace odl;
using render::ModelRenderer;

namespace {

using formats::Terrain;
using formats::TerrainGrid;
using formats::TerrainQuadtree;

constexpr std::size_t tiles_per_side = TerrainQuadtree::tiles_per_side;
constexpr double tile_size = 2048.0;
constexpr double cell_size = 1024.0;
constexpr std::uint16_t red565 = 0xF800;
constexpr std::uint16_t green565 = 0x07E0;
constexpr std::uint16_t blue565 = 0x001F;
constexpr std::uint16_t white565 = 0xFFFF;
constexpr std::uint16_t black565 = 0;

// Noise that does not change the shade of any point of the ground.
const formats::IndexedImage no_noise{1, 1, {128}};

TerrainGrid level_ground(std::uint8_t shade = 255, float height = 0.0F, float water_height = 0.0F) {
    TerrainGrid grid;
    grid.points.assign(Terrain::points_per_side * Terrain::points_per_side, {height, water_height, shade});
    return grid;
}

TerrainQuadtree tiles_of_one_texture() {
    TerrainQuadtree tree;
    tree.tiles.resize(tiles_per_side * tiles_per_side);
    return tree;
}

TerrainQuadtree::Tile& tile_at(TerrainQuadtree& tree, std::size_t x, std::size_t z) {
    return tree.tiles[z * tiles_per_side + x];
}

struct TerrainScene {
    explicit TerrainScene(const render::Device& graphics)
        : target(graphics, frame_size), renderer(graphics, target.render_pass()), device_(graphics) {
        renderer.texture_inset = terrain::collectors_rules.texture_inset;
    }
    ~TerrainScene() { CHECK(device_.validation_messages() == 0); }

    // Textures of four texels, each of one colour.
    void load(std::initializer_list<std::uint16_t> colours, std::span<const formats::Image> roads = {},
              const level::WaterTextures* water = nullptr) {
        renderer.load({static_cast<std::uint32_t>(colours.size()), 2, roads, water});
        std::uint32_t number = 0;
        for (const auto colour : colours) {
            renderer.set_texture(number++, std::vector<std::uint16_t>(4, colour));
        }
    }

    void set_block(const TerrainGrid& grid, const TerrainQuadtree& tree, const glm::dvec3& origin = glm::dvec3(0.0),
                   const formats::IndexedImage& noise = no_noise) {
        renderer.set_block(0, origin, terrain::build_ground(grid, tree, noise));
    }

    // An orthographic projection from far away, x to the right and z up the frame, which shows
    // `half` world units from its centre to each edge. From below, x is to the left.
    void look_straight_at(double x, double z, float half, bool from_below = false) {
        constexpr double away = 1.0e6;
        camera_position = {x, from_below ? -away : away, z};
        const auto projection = orthographic(half, 1.0F, static_cast<float>(2.0 * away));
        view_projection = projection * glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, from_below ? 1.0F : -1.0F, 0.0F),
                                                     glm::vec3(0.0F, 0.0F, 1.0F));
    }

    // A 90-degree field of view: the frame's half-extent is the camera's height above what it looks down on.
    void look_down_from(double x, double height, double z) {
        camera_position = {x, height, z};
        view_projection = ModelRenderer::perspective(glm::half_pi<float>(), 1.0F, 1.0F, 1.0e5F) *
                      glm::lookAtLH(glm::vec3(0.0F), glm::vec3(0.0F, -1.0F, 0.0F), glm::vec3(0.0F, 0.0F, 1.0F));
    }

    formats::Image draw() {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, view_projection, camera_position);
            },
            blue);
    }

    formats::Image draw_with_water(const level::WaterMotion& motion = {}) {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                renderer.draw(commands, extent, view_projection, camera_position);
                renderer.draw_water(commands, extent, view_projection, camera_position, motion);
            },
            blue);
    }

    render::OffscreenTarget target;
    render::TerrainRenderer renderer;
    glm::mat4 view_projection{1.0F};
    glm::dvec3 camera_position{0.0};

private:
    const render::Device& device_;
};

// 4x4 texels, each quarter of one colour: `colours` are those of the top left, the top right,
// the bottom left and the bottom right.
template <typename Pixel>
std::vector<Pixel> in_quarters(const std::array<Pixel, 4>& colours) {
    std::vector<Pixel> pixels;
    for (std::size_t row = 0; row < 4; ++row) {
        for (std::size_t column = 0; column < 4; ++column) {
            pixels.push_back(colours[row / 2 * 2 + column / 2]);
        }
    }
    return pixels;
}

// Red and green over blue and white.
const std::vector<std::uint16_t> four_colours565 = in_quarters<std::uint16_t>({red565, green565, blue565, white565});

formats::Image four_colours() {
    formats::Image made{4, 4, true, {}};
    for (const auto pixel : in_quarters<std::uint32_t>({0xFF0000FF, 0x00FF00FF, 0x0000FFFF, 0xFFFFFFFF})) {
        for (const int shift : {24, 16, 8, 0}) {
            made.rgba.push_back(static_cast<std::byte>(pixel >> shift & 0xFF));
        }
    }
    return made;
}
constexpr Rgb blue_of_texture{0, 0, 255};

} // namespace

TEST_CASE("each tile of the overworld's ground shows the texture of its texture index") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    CHECK(scene.draw() == scene.target.render([](VkCommandBuffer, VkExtent2D) {}, blue));

    scene.renderer.load({3, 2, {}, nullptr});
    CHECK_FALSE(scene.renderer.has_texture(0));
    scene.renderer.set_texture(0, std::vector<std::uint16_t>(4, red565));
    CHECK(scene.renderer.has_texture(0));
    CHECK_FALSE(scene.renderer.has_texture(1));
    CHECK_FALSE(scene.renderer.has_texture(3));
    scene.renderer.set_texture(2, std::vector<std::uint16_t>(4, white565));
    scene.renderer.set_texture(1, std::vector<std::uint16_t>(4, green565));

    auto tree = tiles_of_one_texture();
    tile_at(tree, 1, 0).texture = 1;
    tile_at(tree, 0, 1).texture = 2;
    scene.set_block(level_ground(), tree);
    CHECK(scene.renderer.has_block(0));
    CHECK(scene.renderer.block_count() == 1);
    const std::array<Rgb, 4> by_tile{white, red, red, green};
    check_quarters(scene.draw(), by_tile);

    SUBCASE("a texture set again replaces the previous one") {
        scene.renderer.set_texture(0, std::vector<std::uint16_t>(4, black565));
        check_quarters(scene.draw(), {white, black, black, green});
    }
    SUBCASE("a block that is dropped is no longer drawn") {
        scene.renderer.drop_block(7);
        check_quarters(scene.draw(), by_tile);
        scene.renderer.drop_block(0);
        CHECK_FALSE(scene.renderer.has_block(0));
        check_quarters(scene.draw(), {background, background, background, background});
    }
    SUBCASE("loading again discards both the blocks and the textures") {
        scene.renderer.load({1, 2, {}, nullptr});
        CHECK(scene.renderer.block_count() == 0);
        CHECK_FALSE(scene.renderer.has_texture(0));
        check_quarters(scene.draw(), {background, background, background, background});
    }
    SUBCASE("a block is drawn camera-relative, however far from the world origin both are") {
        const glm::dvec3 far_off{3.0e9 + 100.0, 0.0, 5.0e9 + 100.0};
        scene.set_block(level_ground(), tree, far_off);
        // Two world units to a pixel, over the corner where the four tiles meet.
        scene.look_straight_at(far_off.x + tile_size, far_off.z + tile_size, 64.0F);
        check_quarters(scene.draw(), by_tile);
        scene.set_block(level_ground(), tree);
        scene.look_straight_at(tile_size, tile_size, 64.0F);
        check_quarters(scene.draw(), by_tile);
    }
    SUBCASE("blocks are drawn each at its own origin") {
        auto other = tiles_of_one_texture();
        for (auto& tile : other.tiles) {
            tile.texture = 1;
        }
        scene.renderer.set_block(1, {Terrain::block_size, 0.0, 0.0},
                                 terrain::build_ground(level_ground(), other, no_noise));
        CHECK(scene.renderer.block_count() == 2);
        scene.look_straight_at(Terrain::block_size, tile_size, static_cast<float>(tile_size));
        check_quarters(scene.draw(), {red, green, red, green});
    }
}

TEST_CASE("terrain blocks outside the view frustum are culled, by their heights too") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.load({red565, green565});
    CHECK(scene.renderer.visible_blocks() == 0);
    scene.set_block(level_ground(), tiles_of_one_texture());
    auto green_tiles = tiles_of_one_texture();
    for (auto& tile : green_tiles.tiles) {
        tile.texture = 1;
    }
    const auto beside = [&](float height) {
        scene.renderer.set_block(1, {Terrain::block_size, 0.0, 0.0},
                                 terrain::build_ground(level_ground(255, height), green_tiles, no_noise));
    };
    beside(0.0F);

    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    check_quarters(scene.draw(), {red, red, red, red});
    CHECK(scene.renderer.visible_blocks() == 1);

    scene.look_straight_at(Terrain::block_size, tile_size, static_cast<float>(tile_size));
    check_quarters(scene.draw(), {red, green, red, green});
    CHECK(scene.renderer.visible_blocks() == 2);

    scene.look_straight_at(-1.0e6, tile_size, static_cast<float>(tile_size));
    check_quarters(scene.draw(), {background, background, background, background});
    CHECK(scene.renderer.visible_blocks() == 0);

    // Above the centre of the second block, the only one inside the view frustum.
    const double centre_x = Terrain::block_size * 1.5;
    const double centre_z = Terrain::block_size * 0.5;
    scene.look_down_from(centre_x, 1000.0, centre_z);
    check_quarters(scene.draw(), {green, green, green, green});
    CHECK(scene.renderer.visible_blocks() == 1);

    SUBCASE("ground above the camera is behind it") {
        beside(5000.0F);
        scene.look_down_from(centre_x, 1000.0, centre_z);
        check_quarters(scene.draw(), {background, background, background, background});
        CHECK(scene.renderer.visible_blocks() == 0);
        scene.look_down_from(centre_x, 6000.0, centre_z);
        check_quarters(scene.draw(), {green, green, green, green});
        CHECK(scene.renderer.visible_blocks() == 1);
    }
    SUBCASE("ground beyond the far plane") {
        beside(-2.0e5F);
        scene.look_down_from(centre_x, 1000.0, centre_z);
        check_quarters(scene.draw(), {background, background, background, background});
        CHECK(scene.renderer.visible_blocks() == 0);
    }
    SUBCASE("nothing is visible once nothing is loaded") {
        scene.renderer.load({1, 2, {}, nullptr});
        scene.draw();
        CHECK(scene.renderer.visible_blocks() == 0);
    }
}

TEST_CASE("the ground is back-face culled: drawn from above and not from below") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.load({red565});
    scene.set_block(level_ground(), tiles_of_one_texture());
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    check_quarters(scene.draw(), {red, red, red, red});
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size), true);
    check_quarters(scene.draw(), {background, background, background, background});
}

TEST_CASE("a tile's texture is mapped by the tile's 90-degree rotation steps, mirrored or not") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    struct Laid {
        std::uint8_t turns;
        bool flipped;
        std::array<Rgb, 4> quarters;
    };
    // Unrotated, the texture's left is the tile's lower x and its top the higher z.
    const std::array<Laid, 6> cases{{{0, false, {red, green, blue_of_texture, white}},
                                     {1, false, {blue_of_texture, red, white, green}},
                                     {2, false, {white, blue_of_texture, green, red}},
                                     {3, false, {green, white, red, blue_of_texture}},
                                     {0, true, {green, red, white, blue_of_texture}},
                                     {1, true, {white, green, blue_of_texture, red}}}};
    TerrainScene scene(*graphics);
    scene.renderer.load({1, 4, {}, nullptr});
    scene.renderer.set_texture(0, four_colours565);
    // One tile fills the frame.
    scene.look_straight_at(3.5 * tile_size, 6.5 * tile_size, static_cast<float>(cell_size));
    for (const auto& laid : cases) {
        CAPTURE(laid.turns);
        CAPTURE(laid.flipped);
        auto tree = tiles_of_one_texture();
        tile_at(tree, 3, 6).quarter_turns = laid.turns;
        tile_at(tree, 3, 6).flipped = laid.flipped;
        scene.set_block(level_ground(), tree);
        check_quarters(scene.draw(), laid.quarters);
    }
}

TEST_CASE("the ground's vertex colour is its shade with the noise applied, modulated by the day's light") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // Red and blue take one noise value at even x and the other at odd x, green by z.
    const formats::IndexedImage noise{2, 1, {0, 255}};
    TerrainScene scene(*graphics);
    scene.load({white565});
    scene.set_block(level_ground(100), tiles_of_one_texture(), glm::dvec3(0.0), noise);
    // The tile at the block's corner: its centre point at the centre of the frame, its corner of
    // lowest x and z at the bottom left.
    scene.look_straight_at(cell_size, cell_size, static_cast<float>(cell_size));
    const float edge = 0.98F;

    auto drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, {117, 117, 117});
    check_colour(drawn, 0.0F, -edge, {117, 82, 117});
    check_colour(drawn, -edge, 0.0F, {82, 117, 82});
    check_colour(drawn, -edge, -edge, {82, 82, 82});

    scene.renderer.day.ground = {160.0F, 160.0F, 176.0F};
    drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, {73, 73, 81});
    check_colour(drawn, 0.0F, -edge, {73, 51, 81});

    SUBCASE("unlit, the ground shows its texture alone; untextured, its lighting alone") {
        scene.renderer.day = {};
        scene.renderer.set_texture(0, std::vector<std::uint16_t>(4, red565));
        check_colour(scene.draw(), 0.0F, 0.0F, {117, 0, 0});
        scene.renderer.lit = false;
        check_colour(scene.draw(), 0.0F, 0.0F, red);
        scene.renderer.textured = false;
        check_colour(scene.draw(), 0.0F, 0.0F, white);
        scene.renderer.lit = true;
        check_colour(scene.draw(), 0.0F, 0.0F, {117, 117, 117});
    }
    SUBCASE("the colour is clamped to a byte") {
        scene.set_block(level_ground(250), tiles_of_one_texture(), glm::dvec3(0.0), noise);
        scene.renderer.day = {};
        check_colour(scene.draw(), 0.0F, 0.0F, white);
        scene.set_block(level_ground(10), tiles_of_one_texture(), glm::dvec3(0.0), noise);
        check_colour(scene.draw(), -edge, -edge, black);
    }
}

TEST_CASE("a tile's road piece is drawn over its ground, mapped by the piece's own rotation steps") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    formats::Image half_blue{4, 4, true, {}};
    formats::Image nothing{4, 4, true, {}};
    for (std::size_t pixel = 0; pixel < 16; ++pixel) {
        half_blue.rgba.insert(half_blue.rgba.end(), {std::byte{0}, std::byte{0}, std::byte{255}, std::byte{128}});
        nothing.rgba.insert(nothing.rgba.end(), {std::byte{255}, std::byte{0}, std::byte{0}, std::byte{0}});
    }
    const std::vector<formats::Image> pieces{four_colours(), half_blue, nothing};
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).road = TerrainQuadtree::Road{0, 2, false};
    tile_at(tree, 0, 0).quarter_turns = 1;
    tile_at(tree, 1, 0).road = TerrainQuadtree::Road{1, 0, false};
    tile_at(tree, 0, 1).road = TerrainQuadtree::Road{2, 0, false};
    TerrainScene scene(*graphics);
    scene.load({white565}, pieces);
    scene.set_block(level_ground(), tree);

    constexpr Rgb through_half{127, 127, 255};
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    auto drawn = scene.draw();
    check_colour(drawn, 0.5F, -0.5F, through_half);
    check_colour(drawn, -0.5F, 0.5F, white);
    check_colour(drawn, 0.5F, 0.5F, white);

    // The tile with the piece of four colours, rotated 180 degrees by its two turns.
    scene.look_straight_at(cell_size, cell_size, static_cast<float>(cell_size));
    check_quarters(scene.draw(), {white, blue_of_texture, green, red});

    SUBCASE("the road is lit as the ground is") {
        scene.set_block(level_ground(128), tree);
        check_quarters(scene.draw(), {Rgb{128, 128, 128}, Rgb{0, 0, 128}, Rgb{0, 128, 0}, Rgb{128, 0, 0}});
    }
    SUBCASE("the roads can be switched off") {
        scene.renderer.roads = false;
        check_quarters(scene.draw(), {white, white, white, white});
    }
    SUBCASE("without textures for its pieces no road is drawn") {
        scene.load({white565});
        scene.set_block(level_ground(), tree);
        check_quarters(scene.draw(), {white, white, white, white});
        scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
        check_quarters(scene.draw(), {white, white, white, white});
    }
}

TEST_CASE("ground far from the camera is sampled from the mipmaps of its texture") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    // White in the centre, black all around: a quarter of it is white.
    std::vector<std::uint16_t> framed(16, black565);
    for (const std::size_t pixel : {5U, 6U, 9U, 10U}) {
        framed[pixel] = white565;
    }
    TerrainScene scene(*graphics);
    scene.renderer.load({1, 4, {}, nullptr});
    scene.renderer.set_texture(0, framed);
    scene.set_block(level_ground(), tiles_of_one_texture());

    scene.look_straight_at(0.5 * tile_size, 0.5 * tile_size, static_cast<float>(cell_size));
    check_colour(scene.draw(), 0.0F, 0.0F, white);
    // One tile per pixel, with the centre of the tile at the centre of the pixel.
    scene.look_straight_at(Terrain::block_size / 2.0, Terrain::block_size / 2.0, Terrain::block_size / 2.0F);
    const auto drawn = scene.draw();
    for (const auto& [x, y] : {std::pair{0.0F, 0.0F}, std::pair{0.5F, -0.3F}, std::pair{-0.9F, 0.9F}}) {
        const auto colour = colour_at(drawn, x, y);
        CAPTURE(colour[0]);
        CAPTURE(colour[1]);
        CAPTURE(colour[2]);
        for (const int part : colour) {
            CHECK(std::abs(part - 65) <= 4);
        }
    }
}

TEST_CASE("fog is applied to the overworld's ground by view depth") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    TerrainScene scene(*graphics);
    scene.load({white565, red565});
    scene.set_block(level_ground(), tiles_of_one_texture());
    scene.look_down_from(2.0 * tile_size, 3000.0, 2.0 * tile_size);
    check_colour(scene.draw(), 0.0F, 0.0F, white);

    scene.renderer.fog = level::Fog{haze, 2000.0F, 4000.0F, 0.0F, 0.0F};
    auto drawn = scene.draw();
    check_colour(drawn, 0.0F, 0.0F, {128, 191, 128});
    check_colour(drawn, 0.9F, -0.9F, {128, 191, 128});

    scene.renderer.fog = level::Fog{haze, 3500.0F, 6000.0F, 0.0F, 0.0F};
    check_colour(scene.draw(), 0.5F, 0.5F, white);
    scene.renderer.fog = level::Fog{haze, 1000.0F, 2500.0F, 0.0F, 0.0F};
    check_colour(scene.draw(), 0.5F, 0.5F, {0, 128, 0});
    scene.renderer.fog = level::Fog{haze, 2000.0F, 1000.0F, 0.0F, 0.0F};
    check_colour(scene.draw(), 0.5F, 0.5F, white);

    SUBCASE("the fog is applied over the texture and the lighting of the ground") {
        auto tree = tiles_of_one_texture();
        for (auto& tile : tree.tiles) {
            tile.texture = 1;
        }
        scene.set_block(level_ground(128), tree);
        scene.renderer.fog = level::Fog{haze, 2000.0F, 4000.0F, 0.0F, 0.0F};
        check_colour(scene.draw(), 0.0F, 0.0F, {64, 64, 0});
    }
}

TEST_CASE("a tile with water has a quad of the game's water over it, in its own colour") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).water = true;
    level::WaterTextures water{image(1, 1, {40, 80, 120, 255}), flat_bump_map};
    TerrainScene scene(*graphics);
    scene.load({white565}, {}, &water);
    scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
    scene.look_straight_at(cell_size, cell_size, static_cast<float>(cell_size));

    check_colour(scene.draw(), 0.0F, 0.0F, white);
    // Seen from above it adds specular by its environment map's alpha and transmits a quarter.
    constexpr Rgb with_specular{104, 118, 99};
    check_quarters(scene.draw_with_water(), {with_specular, with_specular, with_specular, with_specular});

    SUBCASE("only the tiles with water have a water quad") {
        scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
        check_quarters(scene.draw_with_water(), {white, white, with_specular, white});
    }
    SUBCASE("the water is lit by the day's water colour") {
        scene.renderer.day.water = {128.0F, 255.0F, 255.0F};
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, {84, 118, 99});
        scene.renderer.lit = false;
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, {159, 150, 131});
    }
    SUBCASE("it is darker where the ground under it has a darker shade") {
        scene.set_block(level_ground(128, 0.0F, 100.0F), tree);
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, {52, 59, 50});
    }
    SUBCASE("it lies at the water's height, under ground that is higher") {
        scene.set_block(level_ground(255, 200.0F, 100.0F), tree);
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, white);
    }
    SUBCASE("it is double-sided: drawn from below too, where the ground is culled") {
        water.reflection = image(1, 1, {40, 80, 120, 0});
        scene.load({white565}, {}, &water);
        scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
        scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size), true);
        // From below, lower x is to the right.
        check_quarters(scene.draw_with_water(), {background, background, background, Rgb{17, 51, 64}});
    }
    SUBCASE("without textures for it no water is drawn") {
        scene.load({white565});
        scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
        check_colour(scene.draw_with_water(), 0.0F, 0.0F, white);
    }
}

TEST_CASE("the overworld's wave bump map tiles every 16384 world units, and scrolls with the water's motion") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    for (auto& tile : tree.tiles) {
        tile.water = true;
    }
    // An environment map red on the left and green on the right, and a bump map that slopes one way
    // in its left half and the other way in its right half.
    const level::WaterTextures water{image(2, 1, {255, 0, 0, 0, 0, 255, 0, 0}), {2, 1, {127, 0, -127, 0}}};
    TerrainScene scene(*graphics);
    scene.load({white565}, {}, &water);
    scene.set_block(level_ground(255, 0.0F, 100.0F), tree);

    constexpr Rgb perturbed_to_green{45, 94, 0};
    constexpr Rgb perturbed_to_red{63, 68, 0};
    scene.look_straight_at(4096.0, 1024.0, 64.0F, true);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, perturbed_to_green);
    check_colour(scene.draw_with_water({{0.5F, 0.0F}, {1.0F, 0.0F}}), 0.0F, 0.0F, perturbed_to_red);
    scene.look_straight_at(12288.0, 1024.0, 64.0F, true);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, perturbed_to_red);
    scene.look_straight_at(4096.0 + 16384.0, 1024.0, 64.0F, true);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, perturbed_to_green);
}

TEST_CASE("fog is applied to the overworld's water by its distance from the camera") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).water = true;
    const level::WaterTextures water{image(1, 1, {40, 80, 120, 255}), flat_bump_map};
    TerrainScene scene(*graphics);
    scene.load({white565}, {}, &water);
    scene.set_block(level_ground(255, 0.0F, 100.0F), tree);
    scene.look_down_from(cell_size, 3000.0, cell_size);
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, {104, 118, 99});

    // The ground's fog is the first pair of distances, the water's the second.
    const level::Colour haze{0.0F, 0.5F, 0.0F};
    scene.renderer.fog = level::Fog{haze, 1.0e6F, 2.0e6F, 2000.0F, 3800.0F};
    const auto drawn = scene.draw_with_water();
    check_colour(drawn, 0.0F, 0.0F, {84, 139, 81});
    check_colour(drawn, 0.9F, 0.9F, white);
    scene.renderer.fog = level::Fog{haze, 1.0e6F, 2.0e6F, 3000.0F, 4000.0F};
    check_colour(scene.draw_with_water(), 0.0F, 0.0F, {104, 118, 99});
}

TEST_CASE("a terrain renderer rejects inconsistent data and keeps what it has loaded") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    CHECK_THROWS_AS(scene.renderer.load({0, 2, {}, nullptr}), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.load({0xFFFFFFFFU, 2, {}, nullptr}), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(0, std::vector<std::uint16_t>(4, red565)), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(0, std::vector<std::uint16_t>{}), render::RenderError);

    const std::vector<formats::Image> uneven{plain(2, 255, 0, 0), plain(1, 255, 0, 0)};
    CHECK_THROWS_AS(scene.renderer.load({1, 2, uneven, nullptr}), render::RenderError);
    CHECK_FALSE(scene.renderer.has_texture(0));
    CHECK_THROWS_AS(scene.renderer.set_texture(0, std::vector<std::uint16_t>(4, red565)), render::RenderError);

    scene.load({red565, green565});
    CHECK_THROWS_AS(scene.renderer.set_texture(2, std::vector<std::uint16_t>(4, red565)), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(1, std::vector<std::uint16_t>(3, red565)), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(1, std::vector<std::uint16_t>(16, red565)), render::RenderError);
    using Levels = std::vector<std::vector<std::uint16_t>>;
    CHECK_THROWS_AS(scene.renderer.set_texture(1, Levels{std::vector<std::uint16_t>(4, red565)}), render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(1, Levels{std::vector<std::uint16_t>(4, red565), {red565, red565}}),
                    render::RenderError);
    CHECK_THROWS_AS(scene.renderer.set_texture(2, Levels{std::vector<std::uint16_t>(4, red565), {red565}}),
                    render::RenderError);

    const auto tree = tiles_of_one_texture();
    scene.set_block(level_ground(), tree);
    const std::array<Rgb, 4> as_set{red, red, red, red};
    check_quarters(scene.draw(), as_set);

    auto mesh = terrain::build_ground(level_ground(), tree, no_noise);
    auto& tile_centre = mesh.points[terrain::GroundMesh::centre_of(4, 0)];
    SUBCASE("a tile with a texture that was not set") {
        tile_centre.texture = 2;
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
        scene.renderer.load({2, 2, {}, nullptr});
        scene.renderer.set_texture(1, std::vector<std::uint16_t>(4, green565));
        tile_centre.texture = 0;
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
        CHECK_FALSE(scene.renderer.has_block(0));
        return;
    }
    SUBCASE("only the centre point of a tile says what covers it") {
        mesh.points[terrain::GroundMesh::centre_of(4, 0) - 1].texture = 2;
        mesh.points.front().texture = 2;
        CHECK_NOTHROW(scene.renderer.set_block(0, glm::dvec3(0.0), mesh));
    }
    SUBCASE("ground that is less than a block's grid") {
        mesh.points.pop_back();
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
    }
    SUBCASE("ground that is more than a block's grid") {
        mesh.points.push_back(mesh.points.front());
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
    }
    SUBCASE("water that is not whole quads") {
        mesh.water.resize(3);
        CHECK_THROWS_AS(scene.renderer.set_block(0, glm::dvec3(0.0), mesh), render::RenderError);
    }
    CHECK(scene.renderer.block_count() == 1);
    check_quarters(scene.draw(), as_set);
}

namespace {

// The expected colour of a ground point under a white texture without noise, computed by the rules.
Rgb lit_ground(const render::GroundLights& lights, const std::array<float, 3>& day, const formats::Vec3& point,
               std::uint8_t shade) {
    const auto lit = terrain::lit(lights.rules, lights.sources, point, shade);
    const auto colour = terrain::ground_colour(lights.rules, terrain::colour_of(lit.shade, {128, 128, 128}), day,
                                               lit.light, lights.hour);
    return {static_cast<int>(colour[0]), static_cast<int>(colour[1]), static_cast<int>(colour[2])};
}

} // namespace

TEST_CASE("a light source raises the shade of the ground that it reaches and shows the ground's own colour there") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    constexpr float ground_height = 50.0F;
    TerrainScene scene(*graphics);
    scene.load({white565});
    scene.set_block(level_ground(100, ground_height), tiles_of_one_texture());
    scene.renderer.day.ground = {128.0F, 255.0F, 64.0F};
    // 300 world units over the grid's point (4, 4).
    scene.renderer.lights = {terrain::collectors_rules,
                             {{{4096.0F, 350.0F, 4096.0F}, 4000.0F, {200.0F, 100.0F, 50.0F}}},
                             0.0F};
    glm::dvec3 origin{0.0};
    const auto shown_at = [&](std::size_t x, std::size_t z) {
        scene.look_straight_at(origin.x + static_cast<double>(x) * cell_size,
                               origin.z + static_cast<double>(z) * cell_size, 256.0F);
        return colour_at(scene.draw(), 0.0F, 0.0F);
    };
    const auto expected_at = [&](std::size_t x, std::size_t z) {
        return lit_ground(scene.renderer.lights, scene.renderer.day.ground,
                          {static_cast<float>(origin.x) + static_cast<float>(x) * 1024.0F, ground_height,
                           static_cast<float>(origin.z) + static_cast<float>(z) * 1024.0F},
                          100);
    };
    const auto check_points = [&] {
        for (const auto& [x, z] : {std::pair{4, 4}, std::pair{5, 4}, std::pair{4, 6}, std::pair{6, 6}, std::pair{1, 4},
                                   std::pair{3, 2}, std::pair{8, 4}}) {
            CAPTURE(x);
            CAPTURE(z);
            const auto shown = shown_at(static_cast<std::size_t>(x), static_cast<std::size_t>(z));
            const auto expected = expected_at(static_cast<std::size_t>(x), static_cast<std::size_t>(z));
            for (std::size_t part = 0; part < 3; ++part) {
                CHECK(std::abs(shown[part] - expected[part]) <= slack);
            }
        }
    };

    // Under the light the shade is 185 and 235 of 255 is the ground's own colour.
    CHECK(expected_at(4, 4) == Rgb{177, 185, 174});
    // Beyond the light's radius the ground is in the light of the day alone.
    CHECK(expected_at(8, 4) == Rgb{50, 100, 25});
    CHECK(expected_at(5, 4) != expected_at(6, 6));
    check_points();

    SUBCASE("the Steam release tints it a pale blue, and leaves its shade") {
        scene.renderer.lights.rules = terrain::steam_rules;
        CHECK(expected_at(4, 4) == Rgb{78, 92, 178});
        check_points();
    }
    SUBCASE("half as much at noon") {
        scene.renderer.lights.rules = terrain::steam_rules;
        scene.renderer.lights.hour = 12.0F;
        CHECK(expected_at(4, 4) == Rgb{64, 96, 101});
        check_points();
    }
    SUBCASE("the light is where it is in the world, wherever the block and the camera are") {
        origin = {14.0 * double{Terrain::block_size}, 0.0, 12.0 * double{Terrain::block_size}};
        scene.set_block(level_ground(100, ground_height), tiles_of_one_texture(), origin);
        scene.renderer.lights.sources[0].position.x += static_cast<float>(origin.x);
        scene.renderer.lights.sources[0].position.z += static_cast<float>(origin.z);
        CHECK(expected_at(4, 4) == Rgb{177, 185, 174});
        check_points();
    }
    SUBCASE("the distance to the light counts the height of the ground") {
        scene.set_block(level_ground(100, -1950.0F), tiles_of_one_texture());
        // 2300 units under the light, of its 4000.
        CHECK(shown_at(4, 4) != Rgb{177, 185, 174});
        check_colour(scene.draw(), 0.0F, 0.0F, lit_ground(scene.renderer.lights, scene.renderer.day.ground,
                                                           {4096.0F, -1950.0F, 4096.0F}, 100));
    }
    SUBCASE("a point takes the most that any of the lights gives it") {
        scene.renderer.lights.sources.push_back({{5120.0F, 150.0F, 4096.0F}, 2000.0F, {0.0F, 250.0F, 0.0F}});
        CHECK(expected_at(5, 4) == lit_ground({terrain::collectors_rules, {scene.renderer.lights.sources[1]}, 0.0F},
                                              scene.renderer.day.ground, {5120.0F, ground_height, 4096.0F}, 100));
        check_points();
    }
    SUBCASE("a frame shows the first sixteen lights") {
        const auto over_the_point = scene.renderer.lights.sources[0];
        scene.renderer.lights.sources.assign(render::GroundLightsData::max_lights,
                                             {{90000.0F, 0.0F, 90000.0F}, 1000.0F, {255.0F, 255.0F, 255.0F}});
        scene.renderer.lights.sources.push_back(over_the_point);
        check_colour((shown_at(4, 4), scene.draw()), 0.0F, 0.0F, {50, 100, 25});
        scene.renderer.lights.sources.erase(scene.renderer.lights.sources.begin());
        check_colour(scene.draw(), 0.0F, 0.0F, {177, 185, 174});
    }
    SUBCASE("unlit ground takes none of it") {
        scene.renderer.lit = false;
        CHECK(shown_at(4, 4) == white);
    }
    SUBCASE("without lights the ground is as the day lights it") {
        scene.renderer.lights.sources.clear();
        CHECK(shown_at(4, 4) == Rgb{50, 100, 25});
    }
}

TEST_CASE("the water is brighter over ground whose shade a light source raises") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    auto tree = tiles_of_one_texture();
    tile_at(tree, 0, 0).water = true;
    const level::WaterTextures water{image(1, 1, {40, 80, 120, 255}), flat_bump_map};
    TerrainScene scene(*graphics);
    // Under black ground, which shows nothing through the water.
    scene.load({black565}, {}, &water);
    scene.look_straight_at(cell_size, cell_size, static_cast<float>(cell_size) / 2.0F);
    const auto over_ground_of = [&](std::uint8_t shade, float ground_height = 0.0F) {
        scene.set_block(level_ground(shade, ground_height, 100.0F), tree);
        return colour_at(scene.draw_with_water(), 0.0F, 0.0F);
    };
    const auto unlit_100 = over_ground_of(100);
    const auto unlit_127 = over_ground_of(127);
    CHECK(unlit_127[1] > unlit_100[1] + 5);

    // Over the middle of the tile, on the ground: 0.638 of it reaches each corner of the quad.
    scene.renderer.lights = {terrain::collectors_rules,
                             {{{1024.0F, 0.0F, 1024.0F}, 4000.0F, {200.0F, 100.0F, 50.0F}}},
                             0.0F};
    CHECK(over_ground_of(100) == unlit_127);

    SUBCASE("by the height of the ground under it, not by its own") {
        // 3331 units from the corners of the ground, which leaves a shade of 33.
        CHECK(over_ground_of(100, -3000.0F) == unlit_100);
    }
    SUBCASE("a shade above what the light raises it to stays") {
        CHECK(over_ground_of(127) == unlit_127);
        const auto unlit_200 = (scene.renderer.lights.sources.clear(), over_ground_of(200));
        scene.renderer.lights.sources = {{{1024.0F, 0.0F, 1024.0F}, 4000.0F, {200.0F, 100.0F, 50.0F}}};
        CHECK(over_ground_of(200) == unlit_200);
    }
    SUBCASE("in the Steam release, where a light leaves the shade, it is as without the light") {
        scene.renderer.lights.rules = terrain::steam_rules;
        CHECK(over_ground_of(100) == unlit_100);
    }
}

TEST_CASE("a block of terrain without ground draws none") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    scene.load({red565});
    scene.look_straight_at(tile_size, tile_size, static_cast<float>(tile_size));
    scene.set_block(level_ground(), tiles_of_one_texture());
    check_quarters(scene.draw(), {red, red, red, red});

    scene.renderer.set_block(0, glm::dvec3(0.0), terrain::GroundMesh{});
    CHECK(scene.renderer.has_block(0));
    check_quarters(scene.draw_with_water(), {background, background, background, background});
    CHECK(scene.renderer.visible_blocks() == 0);
}

TEST_CASE("a tile's texture coordinates are inset from the texture's edges, the rest stretched over the tile") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    TerrainScene scene(*graphics);
    // 4x4 texels, the left half red and the right half green.
    scene.renderer.load({1, 4, {}, nullptr});
    scene.renderer.set_texture(0, in_quarters<std::uint16_t>({red565, green565, red565, green565}));
    scene.set_block(level_ground(), tiles_of_one_texture());
    // One tile fills the frame.
    scene.look_straight_at(tile_size / 2.0, tile_size / 2.0, static_cast<float>(tile_size / 2.0));

    // Between the centres of the texture's second and third texels the red blends to green.
    const auto expected_at = [](float x, float inset) {
        const auto width = static_cast<float>(frame_size.width);
        const float across = (std::floor((x + 1.0F) / 2.0F * width) + 0.5F) / width;
        const float in_texture = inset + across * (1.0F - 2.0F * inset);
        const float green_share = std::clamp((in_texture - 0.375F) / 0.25F, 0.0F, 1.0F);
        return as_drawn({1.0F - green_share, green_share, 0.0F});
    };
    for (const float inset : {0.0F, 1.0F / 32.0F, 0.25F, 0.375F}) {
        CAPTURE(inset);
        scene.renderer.texture_inset = inset;
        const auto drawn = scene.draw();
        for (const float x : {-0.9F, -0.5F, -0.2F, 0.0F, 0.3F, 0.6F, 0.95F}) {
            check_colour(drawn, x, 0.5F, expected_at(x, inset));
            check_colour(drawn, x, -0.5F, expected_at(x, inset));
        }
    }
    CHECK(expected_at(-0.5F, 0.0F) == red);
    CHECK(expected_at(-0.5F, 0.375F) != red);
}
