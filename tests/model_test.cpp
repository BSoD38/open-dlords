#include "engine/data/texture_rules.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/gr2_scene.h"
#include "engine/model/animation.h"
#include "engine/model/draw_rules.h"
#include "engine/model/drawable.h"
#include "engine/model/placement.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using namespace odl;
using formats::FormatError;
using formats::Gr2Scene;
using formats::Vec3;
using model::Drawable;
using Source = model::Texture::Source;
using data::TextureTraits;

namespace {

// One pixel of four bytes, with or without alpha in its layout.
Gr2Scene::Texture file_texture(std::string file, bool alpha) {
    Gr2Scene::Texture texture;
    texture.file = std::move(file);
    texture.width = 1;
    texture.height = 1;
    texture.encoding = Gr2Scene::Texture::raw_encoding;
    texture.bytes_per_pixel = 4;
    texture.component_shifts = {16, 8, 0, 24};
    texture.component_bits = {8, 8, 8, alpha ? 8 : 0};
    texture.mip_levels.push_back({4, {std::byte{30}, std::byte{20}, std::byte{10}, std::byte{40}}});
    return texture;
}

Gr2Scene::Texture named_texture(std::string file) {
    Gr2Scene::Texture texture;
    texture.file = std::move(file);
    return texture;
}

// A material for each texture, coloured by it through a map as an art tool writes it. The
// material of texture `i` is `2 * i`.
void add_materials(Gr2Scene& scene) {
    for (std::size_t i = 0; i < scene.textures.size(); ++i) {
        Gr2Scene::Material surface;
        surface.maps.push_back({"Diffuse Color", scene.materials.size() + 1});
        scene.materials.push_back(surface);
        Gr2Scene::Material map;
        map.texture = i;
        scene.materials.push_back(map);
    }
}

// Triangles side by side along x, each with its own three vertices, in groups of one triangle
// with the materials given.
Gr2Scene::Mesh strip(std::vector<std::uint32_t> group_materials, std::vector<std::optional<std::size_t>> materials) {
    Gr2Scene::Mesh mesh;
    mesh.name = "strip";
    mesh.materials = std::move(materials);
    for (std::uint32_t i = 0; i < group_materials.size(); ++i) {
        const auto x = static_cast<float>(i);
        mesh.positions.insert(mesh.positions.end(), {{x, 0, 0}, {x + 1, 0, 0}, {x, 1, 0}});
        mesh.normals.insert(mesh.normals.end(), 3, Vec3{0, 0, 1});
        mesh.texture_coordinates.insert(mesh.texture_coordinates.end(), {{0.0F, 0.0F}, {1.0F, 0.0F}, {0.0F, 1.0F}});
        mesh.indices.insert(mesh.indices.end(), {i * 3, i * 3 + 1, i * 3 + 2});
        mesh.groups.push_back({group_materials[i], i, 1});
    }
    return mesh;
}

Gr2Scene scene_of(Gr2Scene::Mesh mesh) {
    Gr2Scene scene;
    scene.meshes.push_back(std::move(mesh));
    Gr2Scene::Model model;
    model.name = "model";
    model.meshes = {0};
    scene.models.push_back(model);
    return scene;
}

formats::Gr2Transform at(float x, float y, float z) {
    formats::Gr2Transform transform;
    transform.position = {x, y, z};
    return transform;
}

std::array<float, 16> matrix_to(float x, float y, float z) {
    return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1};
}

constexpr std::array<float, 16> no_change{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
// A quarter turn about z, which takes x to y.
const std::array<float, 4> quarter_turn{0, 0, std::numbers::sqrt2_v<float> / 2, std::numbers::sqrt2_v<float> / 2};

// A model of one triangle that follows the bone `bone` of a skeleton with the bones given.
Gr2Scene boned(std::vector<Gr2Scene::Bone> bones, std::string bone) {
    auto mesh = strip({0}, {});
    mesh.bones.push_back({std::move(bone), {}, {}});
    auto scene = scene_of(std::move(mesh));
    scene.skeletons.push_back({"skeleton", std::move(bones)});
    scene.models[0].skeleton = 0;
    return scene;
}

Gr2Scene::Curve constant(std::vector<float> value) {
    return {0, {0.0F}, std::move(value)};
}

void animate(Gr2Scene& scene, std::string group, std::vector<Gr2Scene::TransformTrack> tracks) {
    Gr2Scene::TrackGroup track_group;
    track_group.name = std::move(group);
    track_group.transform_tracks = std::move(tracks);
    scene.track_groups.push_back(std::move(track_group));
    scene.animations.push_back({"animation", 1.0F, 1.0F / 30.0F, {scene.track_groups.size() - 1}});
}

// Where the vertices of a mesh are as the file's own animation starts.
std::vector<Vec3> positions_of(const Drawable& drawable, std::size_t mesh = 0) {
    std::vector<Vec3> positions;
    for (const auto& vertex : drawable.posed(drawable.first_posture(), mesh)) {
        positions.push_back(vertex.position);
    }
    return positions;
}

// A curve of one dimension at a time.
float value_of(const Gr2Scene::Curve& curve, float seconds, model::Wrap wrap) {
    std::array<float, 1> value{-99.0F};
    model::sample(curve, seconds, wrap, value);
    return value[0];
}

float value_of(const Gr2Scene::Curve& curve, float seconds, bool goes_round) {
    return value_of(curve, seconds, model::Wrap{goes_round, goes_round});
}

void check_near(const Vec3& value, const Vec3& expected) {
    CHECK(value.x == doctest::Approx(expected.x).epsilon(1e-5));
    CHECK(value.y == doctest::Approx(expected.y).epsilon(1e-5));
    CHECK(value.z == doctest::Approx(expected.z).epsilon(1e-5));
}

Drawable built(const Gr2Scene& scene) {
    return Drawable::build(scene, data::TextureRules{}, nullptr);
}

} // namespace

TEST_CASE("Gr2Scene::diffuse_texture follows the maps of a material the way Granny does") {
    Gr2Scene scene;
    scene.textures.resize(3);
    const auto material = [&](std::optional<std::size_t> texture, std::vector<Gr2Scene::Material::Map> maps) {
        Gr2Scene::Material made;
        made.texture = texture;
        made.maps = std::move(maps);
        scene.materials.push_back(made);
        return scene.materials.size() - 1;
    };
    const auto with_0 = material(0, {});
    const auto with_1 = material(1, {});
    const auto bare = material(std::nullopt, {});

    SUBCASE("the texture of the map that colours the material") {
        CHECK(scene.diffuse_texture(material(std::nullopt, {{"Diffuse Color", with_1}})) == 1);
    }
    SUBCASE("each art tool has its word for the colour, in any letter case") {
        for (const char* usage : {"Diffuse Color", "diffuse color", "color", "COLOR", "BaseColor", "basecolor"}) {
            CAPTURE(usage);
            CHECK(scene.diffuse_texture(material(std::nullopt, {{usage, with_0}})) == 0);
        }
        for (const char* usage : {"Bump", "Diffuse", "Diffuse Color ", "", "Opacity"}) {
            CAPTURE(usage);
            CHECK(!scene.diffuse_texture(material(std::nullopt, {{usage, with_0}})));
        }
    }
    SUBCASE("a material's own texture does not count") {
        CHECK(!scene.diffuse_texture(with_0));
        CHECK(scene.diffuse_texture(material(2, {{"Diffuse Color", with_1}})) == 1);
    }
    SUBCASE("the first map of the right use that leads to a texture") {
        CHECK(scene.diffuse_texture(material(std::nullopt, {{"Bump", with_0}, {"color", with_1}})) == 1);
        CHECK(scene.diffuse_texture(material(std::nullopt, {{"color", bare}, {"color", with_1}, {"color", with_0}})) == 1);
        CHECK(scene.diffuse_texture(material(std::nullopt, {{"color", std::nullopt}, {"color", with_0}})) == 0);
    }
    SUBCASE("a map without a texture is looked into, its maps in turn") {
        const auto inner = material(std::nullopt, {{"anything", bare}, {"anything", with_1}});
        const auto middle = material(std::nullopt, {{"anything", inner}, {"anything", with_0}});
        CHECK(scene.diffuse_texture(material(std::nullopt, {{"color", middle}})) == 1);
    }
    SUBCASE("materials that lead back to themselves end the search") {
        const auto first = material(std::nullopt, {});
        const auto second = material(std::nullopt, {{"color", first}});
        scene.materials[first].maps.push_back({"color", second});
        CHECK(!scene.diffuse_texture(first));
        CHECK(!scene.diffuse_texture(second));
    }
    SUBCASE("a material or a map the scene does not have gives nothing") {
        CHECK(!scene.diffuse_texture(scene.materials.size()));
        CHECK(!scene.diffuse_texture(material(std::nullopt, {{"color", 999}})));
    }
}

TEST_CASE("Drawable takes each texture from the model's file, else from the loose pictures") {
    Gr2Scene scene = scene_of(strip({0, 1, 2, 3, 4, 0, 9}, {0, 2, 4, 6, 8, std::nullopt}));
    scene.textures = {file_texture("c:/art/MASK_leaf.tga", true), named_texture("d:\\walls\\SCRLp2n1_wall.bmp"),
                      named_texture("gone/MASK_gone.tga"), file_texture("ALPHA_veil.tif", false),
                      file_texture("LITE_lamp.bmp", false)};
    add_materials(scene);

    std::vector<std::string> asked;
    const auto cache = [&](std::string_view name) -> std::optional<formats::Picture> {
        asked.emplace_back(name);
        if (name != "SCRLp2n1_wall.bmp") {
            return std::nullopt;
        }
        return formats::Picture{2, 1, false, std::vector<std::byte>(8, std::byte{9})};
    };
    const auto drawable = Drawable::build(scene, data::TextureRules{}, cache);

    REQUIRE(drawable.textures.size() == 5);
    const auto& leaf = drawable.textures[0];
    CHECK(leaf.name == "MASK_leaf.tga");
    CHECK(leaf.source == Source::File);
    CHECK(leaf.traits == TextureTraits{TextureTraits::Masked, 0, 0});
    CHECK(leaf.picture == formats::Picture{1, 1, true, {std::byte{10}, std::byte{20}, std::byte{30}, std::byte{40}}});
    CHECK(!leaf.alpha_is_undefined());

    const auto& wall = drawable.textures[1];
    CHECK(wall.name == "SCRLp2n1_wall.bmp");
    CHECK(wall.source == Source::Cache);
    CHECK(wall.traits == TextureTraits{0, 2, -1});
    CHECK(wall.picture.width == 2);
    CHECK(!wall.alpha_is_undefined());

    // What the game cannot find it draws as if the name said nothing.
    const auto& gone = drawable.textures[2];
    CHECK(gone.name == "MASK_gone.tga");
    CHECK(gone.source == Source::Missing);
    CHECK(gone.traits == TextureTraits{});
    CHECK(gone.picture.rgba.empty());

    const auto& veil = drawable.textures[3];
    CHECK(veil.source == Source::File);
    CHECK(veil.traits.has(TextureTraits::Blended));
    CHECK(!veil.picture.has_alpha);
    CHECK(veil.picture.rgba[3] == std::byte{255});
    CHECK(veil.alpha_is_undefined());

    const auto& lamp = drawable.textures[4];
    CHECK(lamp.traits == TextureTraits{TextureTraits::Unlit, 0, 0});
    CHECK(!lamp.alpha_is_undefined());

    CHECK(asked == std::vector<std::string>{"SCRLp2n1_wall.bmp", "MASK_gone.tga"});

    REQUIRE(drawable.meshes.size() == 1);
    const auto& batches = drawable.meshes[0].batches;
    REQUIRE(batches.size() == 7);
    for (std::uint32_t i = 0; i < 7; ++i) {
        CAPTURE(i);
        CHECK(batches[i].first_index == i * 3);
        CHECK(batches[i].index_count == 3);
    }
    CHECK(batches[0].texture == 0);
    CHECK(batches[1].texture == 1);
    CHECK(batches[2].texture == 2);
    CHECK(batches[3].texture == 3);
    CHECK(batches[4].texture == 4);
    // A texture met again is the one already taken.
    CHECK(batches[5].texture == 0);
    // The mesh has no material in that place.
    CHECK(!batches[6].texture);
}

TEST_CASE("Drawable knows a texture by its name, as the game does") {
    SUBCASE("the first texture of a name stands for all of that name") {
        Gr2Scene scene = scene_of(strip({0}, {2}));
        scene.textures = {named_texture("a/skin.bmp"), file_texture("b/skin.bmp", false)};
        add_materials(scene);
        int asked = 0;
        const auto drawable = Drawable::build(scene, data::TextureRules{}, [&](std::string_view) {
            ++asked;
            return std::optional<formats::Picture>{};
        });
        REQUIRE(drawable.textures.size() == 1);
        CHECK(drawable.textures[0].source == Source::Missing);
        CHECK(asked == 1);
    }
    SUBCASE("names differ by their letter case") {
        Gr2Scene scene = scene_of(strip({0, 1}, {0, 2}));
        scene.textures = {file_texture("Skin.bmp", false), file_texture("skin.bmp", false)};
        add_materials(scene);
        CHECK(built(scene).textures.size() == 2);
    }
    SUBCASE("the names the executable lists count") {
        Gr2Scene scene = scene_of(strip({0}, {0}));
        scene.textures = {file_texture("x/Cape.bmp", false)};
        add_materials(scene);
        data::TextureRules rules;
        rules.names.push_back({"cape", TextureTraits::TwoSided});
        const auto drawable = Drawable::build(scene, rules, nullptr);
        CHECK(drawable.textures.at(0).traits == TextureTraits{TextureTraits::TwoSided, 0, 0});
    }
    SUBCASE("without a source of loose pictures those textures are missing") {
        Gr2Scene scene = scene_of(strip({0}, {0}));
        scene.textures = {named_texture("wall.bmp")};
        add_materials(scene);
        CHECK(built(scene).textures.at(0).source == Source::Missing);
    }
    SUBCASE("a material that leads to no texture leaves the batch without one") {
        Gr2Scene scene = scene_of(strip({0, 1}, {0, 5}));
        scene.materials.resize(1);
        const auto drawable = built(scene);
        CHECK(drawable.textures.empty());
        CHECK(!drawable.meshes.at(0).batches.at(0).texture);
        CHECK(!drawable.meshes.at(0).batches.at(1).texture);
    }
}

TEST_CASE("Drawable gives the meshes of every model with their vertices and batches") {
    auto first = strip({0, 0}, {});
    first.groups = {{0, 0, 0}, {0, 0, 2}, {0, 2, 0}};
    first.normals[1] = {std::numeric_limits<float>::quiet_NaN(), 2, std::numeric_limits<float>::infinity()};
    first.texture_coordinates[2] = {std::numeric_limits<float>::quiet_NaN(), 0.5F};
    auto second = strip({0}, {});
    second.name = "skinned";
    second.normals.clear();
    second.texture_coordinates.clear();
    second.bones = {{"a", {}, {}}, {"b", {}, {}}};

    Gr2Scene scene;
    scene.meshes = {first, second};
    scene.models.resize(2);
    scene.models[0].meshes = {1};
    scene.models[1].meshes = {0, 1};
    const auto drawable = built(scene);

    REQUIRE(drawable.meshes.size() == 3);
    CHECK(drawable.meshes[0].name == "skinned");
    CHECK(drawable.meshes[0].model == 0);
    CHECK(!drawable.meshes[0].rigid);
    CHECK(drawable.meshes[1].name == "strip");
    CHECK(drawable.meshes[1].model == 1);
    CHECK(drawable.meshes[1].rigid);
    CHECK(drawable.meshes[2].model == 1);

    const auto& mesh = drawable.meshes[1];
    CHECK(mesh.indices == first.indices);
    // Groups without triangles are left out.
    REQUIRE(mesh.batches.size() == 1);
    CHECK(mesh.batches[0] == model::Batch{0, 6, std::nullopt});
    REQUIRE(mesh.vertices.size() == 6);
    CHECK(mesh.vertices[4] == model::Vertex{{2, 0, 0}, {0, 0, 1}, {1.0F, 0.0F}});
    CHECK(mesh.vertices[1].normal == Vec3{0, 2, 0});
    CHECK(mesh.vertices[2].texture_coordinates == std::array<float, 2>{0.0F, 0.5F});

    CHECK(drawable.meshes[0].vertices[1] == model::Vertex{{1, 0, 0}, {0, 0, 0}, {0.0F, 0.0F}});

    REQUIRE(drawable.models.size() == 2);
    CHECK(drawable.models[0].bones.empty());
    CHECK(!drawable.animation);
}

TEST_CASE("Drawable knows the bones of each model and which of them a mesh follows") {
    auto rigid = strip({0}, {});
    rigid.bones = {{"second", {}, {}}};
    auto skinned = strip({0}, {});
    skinned.bones = {{"second", {}, {}}, {"no such bone", {}, {}}, {"first", {}, {}}};
    skinned.weights_per_vertex = 2;
    skinned.bone_weights = {255, 0, 255, 0, 128, 127};
    skinned.bone_indices = {0, 0, 2, 0, 0, 2};

    Gr2Scene scene;
    scene.meshes = {rigid, skinned};
    scene.skeletons.push_back({"skeleton", {{"first", std::nullopt, at(1, 0, 0), no_change}, {"second", 0, {}, no_change}}});
    scene.models.resize(2);
    scene.models[0].name = "boned";
    scene.models[0].skeleton = 0;
    scene.models[0].meshes = {0, 1};
    scene.models[1].name = "boneless";
    scene.models[1].meshes = {0};
    const auto drawable = built(scene);

    REQUIRE(drawable.models.size() == 2);
    CHECK(drawable.models[0].name == "boned");
    REQUIRE(drawable.models[0].bones.size() == 2);
    CHECK(drawable.models[0].bones[1].name == "second");
    CHECK(drawable.models[1].bones.empty());

    REQUIRE(drawable.meshes.size() == 3);
    CHECK(drawable.meshes[0].bones == std::vector<std::optional<std::size_t>>{1});
    CHECK(drawable.meshes[0].bone_weights.empty());
    CHECK(drawable.meshes[1].bones == std::vector<std::optional<std::size_t>>{1, std::nullopt, 0});
    CHECK(drawable.meshes[1].weights_per_vertex == 2);
    CHECK(drawable.meshes[1].bone_weights == skinned.bone_weights);
    CHECK(drawable.meshes[1].bone_indices == skinned.bone_indices);
    CHECK(drawable.meshes[2].bones == std::vector<std::optional<std::size_t>>{std::nullopt});
}

TEST_CASE("Drawable refuses a scene whose parts do not fit together") {
    const auto refused = [](const Gr2Scene& scene, const char* why) {
        CHECK_THROWS_WITH_AS(built(scene), why, FormatError);
    };
    const char* mesh_error = "model: a mesh whose vertices and triangles do not fit together";
    {
        auto mesh = strip({0}, {});
        mesh.indices[2] = 3;
        refused(scene_of(mesh), mesh_error);
    }
    {
        auto mesh = strip({0}, {});
        mesh.indices.pop_back();
        refused(scene_of(mesh), mesh_error);
    }
    {
        auto mesh = strip({0}, {});
        mesh.normals.pop_back();
        refused(scene_of(mesh), mesh_error);
    }
    {
        auto mesh = strip({0}, {});
        mesh.texture_coordinates.pop_back();
        refused(scene_of(mesh), mesh_error);
    }
    {
        auto mesh = strip({0}, {});
        mesh.weights_per_vertex = 2;
        mesh.bone_weights.assign(6, 0);
        mesh.bone_indices.assign(5, 0);
        refused(scene_of(mesh), mesh_error);
    }
    {
        auto mesh = strip({0}, {});
        mesh.groups = {{0, 1, 1}};
        refused(scene_of(mesh), "model: a group of triangles that its mesh does not have");
        mesh.groups = {{0, 0, 2}};
        refused(scene_of(mesh), "model: a group of triangles that its mesh does not have");
        mesh.groups = {{0, 0xFFFFFFFFu, 2}};
        refused(scene_of(mesh), "model: a group of triangles that its mesh does not have");
    }
    {
        auto scene = scene_of(strip({0}, {}));
        scene.models[0].meshes = {1};
        refused(scene, "model: a model with a mesh its file does not have");
    }
}

TEST_CASE("sample works a curve out the way Granny does") {
    SUBCASE("a curve without knots, or without a control for a knot, leaves the value alone") {
        CHECK(value_of({2, {}, {}}, 0.5F, false) == -99.0F);
        CHECK(value_of({2, {0.0F, 1.0F}, {}}, 0.5F, false) == -99.0F);
    }
    SUBCASE("a curve of one knot is its control") {
        CHECK(value_of({2, {0.0F}, {7.0F}}, 0.5F, true) == 7.0F);
    }
    SUBCASE("of degree 0, it is the control of the first knot from the second on that the time has not passed") {
        const Gr2Scene::Curve steps{0, {0.0F, 1.0F, 2.0F}, {10, 20, 30}};
        CHECK(value_of(steps, 0.0F, false) == 20.0F);
        CHECK(value_of(steps, 1.0F, false) == 20.0F);
        CHECK(value_of(steps, 1.5F, false) == 30.0F);
        CHECK(value_of(steps, 2.0F, true) == 30.0F);
    }
    SUBCASE("of degree 1, it goes straight from each control to the next") {
        const Gr2Scene::Curve line{1, {0.0F, 1.0F, 3.0F}, {0, 10, 30}};
        CHECK(value_of(line, 0.0F, false) == doctest::Approx(0.0F));
        CHECK(value_of(line, 0.5F, false) == doctest::Approx(5.0F));
        CHECK(value_of(line, 2.0F, false) == doctest::Approx(20.0F));
        CHECK(value_of(line, 3.0F, false) == doctest::Approx(30.0F));
        SUBCASE("and going round, from the control before the last to the first") {
            CHECK(value_of(line, 0.5F, true) == doctest::Approx(5.0F));
            CHECK(value_of(line, 2.0F, true) == doctest::Approx(5.0F));
            CHECK(value_of(line, 3.0F, true) == doctest::Approx(0.0F));
            // With two knots that leaves the first control alone.
            CHECK(value_of({1, {0.0F, 2.0F}, {3, 9}}, 1.0F, true) == doctest::Approx(3.0F));
        }
    }
    SUBCASE("of degree 2, it passes half way between two controls at an even knot") {
        const Gr2Scene::Curve curve{2, {0.0F, 1.0F, 2.0F, 3.0F}, {0, 8, 4, 20}};
        CHECK(value_of(curve, 2.0F, false) == doctest::Approx(6.0F));
        SUBCASE("held at its ends, it starts at its first control and ends at its last") {
            CHECK(value_of(curve, 0.0F, false) == doctest::Approx(0.0F));
            CHECK(value_of(curve, 1.0F, false) == doctest::Approx(4.0F));
            CHECK(value_of(curve, 3.0F, false) == doctest::Approx(20.0F));
        }
        SUBCASE("going round, it starts and ends between the control before the last and the first") {
            CHECK(value_of(curve, 0.0F, true) == doctest::Approx(2.0F));
            CHECK(value_of(curve, 3.0F, true) == doctest::Approx(2.0F));
            CHECK(value_of(curve, 2.0F, true) == doctest::Approx(6.0F));
        }
        SUBCASE("each end wraps or holds by itself") {
            const model::Wrap first_round{false, true};
            CHECK(value_of(curve, 0.0F, first_round) == doctest::Approx(0.0F));
            CHECK(value_of(curve, 3.0F, first_round) == doctest::Approx(2.0F));
            const model::Wrap last_round{true, false};
            CHECK(value_of(curve, 0.0F, last_round) == doctest::Approx(2.0F));
            CHECK(value_of(curve, 3.0F, last_round) == doctest::Approx(20.0F));
        }
        SUBCASE("a short first span brings the start of a round close to the first control") {
            const Gr2Scene::Curve exported{2, {0.0F, 0.001F, 1.0F, 2.0F}, {0, 8, 4, 20}};
            CHECK(value_of(exported, 0.0F, true) == doctest::Approx(0.0F).epsilon(0.01).scale(4.0));
        }
    }
    SUBCASE("of degree 3, it takes a sixth, two thirds and a sixth of three controls at an even knot") {
        const Gr2Scene::Curve curve{3, {0, 1, 2, 3, 4, 5, 6}, {0, 6, 12, 36, 6, 0, 60}};
        CHECK(value_of(curve, 3.0F, false) == doctest::Approx((6.0F + 4 * 12.0F + 36.0F) / 6));
        CHECK(value_of(curve, 0.0F, false) == doctest::Approx(0.0F));
        CHECK(value_of(curve, 6.0F, false) == doctest::Approx(60.0F));
        // Round the end: the controls before the last two, then the first.
        CHECK(value_of(curve, 6.0F, true) == doctest::Approx((6.0F + 4 * 0.0F + 0.0F) / 6));
        CHECK(value_of(curve, 0.0F, true) == doctest::Approx((6.0F + 4 * 0.0F + 0.0F) / 6));
    }
    SUBCASE("a curve that goes round is where it started when its time is up, and one of equal controls never moves") {
        for (std::int32_t degree = 0; degree <= 3; ++degree) {
            CAPTURE(degree);
            const Gr2Scene::Curve curve{degree, {0.0F, 0.002F, 0.4F, 1.1F, 1.5F, 2.0F, 2.6F}, {3, -1, 4, 1, -5, 9, 2}};
            if (degree > 0) {
                CHECK(value_of(curve, 0.0F, true) == doctest::Approx(value_of(curve, 2.6F, true)));
            }
            const Gr2Scene::Curve level{degree, curve.knots, {5, 5, 5, 5, 5, 5, 5}};
            for (const float seconds : {0.0F, 0.001F, 0.3F, 1.1F, 1.9F, 2.5F, 2.6F}) {
                CAPTURE(seconds);
                CHECK(value_of(level, seconds, true) == doctest::Approx(5.0F));
                CHECK(value_of(level, seconds, false) == doctest::Approx(5.0F));
            }
        }
    }
    SUBCASE("a curve with fewer knots than its degree asks for still runs from its first control to its last") {
        const Gr2Scene::Curve curve{3, {0.0F, 2.0F}, {1, 9}};
        CHECK(value_of(curve, 0.0F, false) == doctest::Approx(1.0F));
        CHECK(value_of(curve, 2.0F, false) == doctest::Approx(9.0F));
        CHECK(std::isfinite(value_of(curve, 1.0F, true)));
    }
    SUBCASE("a degree Granny does not know gives the first control") {
        CHECK(value_of({4, {0.0F, 1.0F}, {3, 5}}, 1.0F, false) == 3.0F);
        CHECK(value_of({-1, {0.0F, 1.0F}, {3, 5}}, 1.0F, false) == 3.0F);
    }
    SUBCASE("every dimension of the value has its own controls") {
        const Gr2Scene::Curve line{1, {0.0F, 2.0F}, {0, 10, 100, 2, 30, 500}};
        std::array<float, 3> value{};
        model::sample(line, 1.0F, {}, value);
        CHECK(value[0] == doctest::Approx(1.0F));
        CHECK(value[1] == doctest::Approx(20.0F));
        CHECK(value[2] == doctest::Approx(300.0F));
    }
    SUBCASE("quaternions gathered across an end are put on one side before they are mixed") {
        // The same turn written with either sign, at the two ends that going round brings together.
        const Gr2Scene::Curve turns{1, {0.0F, 1.0F, 2.0F}, {0, 0, 0, 1, 0, 0, 0, -1, 0, 0, 0, 1}};
        std::array<float, 4> value{};
        model::sample(turns, 1.5F, {true, true}, value);
        CHECK(value[3] == doctest::Approx(-1.0F));
        SUBCASE("those of a span inside the curve are mixed as the file has them") {
            const Gr2Scene::Curve inside{1, {0.0F, 1.0F, 2.0F, 3.0F}, {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, -1, 0, 0, 0, 1}};
            model::sample(inside, 1.5F, {}, value);
            CHECK(value[3] == doctest::Approx(0.0F));
        }
    }
}

TEST_CASE("Animation finds the tracks of a model's bones the way Granny does") {
    const model::Model model{"Model", {{"a", std::nullopt, {}, no_change}, {"b", 0, {}, no_change}, {"c", 1, {}, no_change}}};
    Gr2Scene scene;
    const auto group = [&](std::string name, std::vector<std::string> tracks, std::int32_t flags) {
        Gr2Scene::TrackGroup track_group;
        track_group.name = std::move(name);
        track_group.accumulation_flags = flags;
        float mark = 0;
        for (auto& track : tracks) {
            track_group.transform_tracks.push_back({std::move(track), constant({++mark, 0, 0}), {}, {}});
        }
        scene.track_groups.push_back(std::move(track_group));
        return scene.track_groups.size() - 1;
    };
    const auto marks = [&](const model::Animation& animation) {
        std::vector<float> found;
        for (const auto& track : animation.tracks) {
            found.push_back(track ? track->position->controls[0] : 0.0F);
        }
        return found;
    };

    SUBCASE("the first track group of the model's name, in any letter case") {
        scene.animations.push_back({"animation", 2.5F, 0.1F, {group("other", {"a"}, 0), 9, group("MODEL", {"b"}, 0),
                                                              group("Model", {"c"}, 0)}});
        const auto animation = model::Animation::bind(scene, 0, model);
        REQUIRE(animation);
        CHECK(animation->duration == 2.5F);
        CHECK(marks(*animation) == std::vector<float>{0, 1, 0});
    }
    SUBCASE("nothing without such a group, or without the animation") {
        scene.animations.push_back({"animation", 1.0F, 0.1F, {group("Model 2", {"a"}, 0)}});
        CHECK(!model::Animation::bind(scene, 0, model));
        CHECK(!model::Animation::bind(scene, 1, model));
    }
    SUBCASE("a track by the exact name of its bone, the first of that name") {
        scene.animations.push_back({"animation", 1.0F, 0.1F, {group("Model", {"B", "c", "b", "b"}, 0)}});
        CHECK(marks(*model::Animation::bind(scene, 0, model)) == std::vector<float>{0, 3, 2});
    }
    SUBCASE("in a group marked as sorted, the track that halving the group lands on") {
        scene.animations.push_back({"animation", 1.0F, 0.1F, {group("Model", {"a", "b", "b", "b", "c"}, 2)}});
        CHECK(marks(*model::Animation::bind(scene, 0, model)) == std::vector<float>{1, 3, 5});
        SUBCASE("which misses a track that is out of order") {
            scene.track_groups.clear();
            scene.animations = {{"animation", 1.0F, 0.1F, {group("Model", {"c", "b", "a"}, 2)}}};
            CHECK(marks(*model::Animation::bind(scene, 0, model)) == std::vector<float>{0, 2, 0});
        }
    }
}

TEST_CASE("Animation::pose goes round with the time") {
    const model::Model model{"model", {{"bone", std::nullopt, at(5, 5, 5), no_change}, {"still", 0, at(1, 2, 3), no_change}}};
    model::Animation animation;
    animation.duration = 2.0F;
    animation.tracks.resize(2);
    animation.tracks[0] = Gr2Scene::TransformTrack{
        "bone", Gr2Scene::Curve{1, {0.0F, 1.0F, 2.0F}, {0, 0, 0, 10, 0, 0, 0, 0, 0}}, Gr2Scene::Curve{}, Gr2Scene::Curve{}};
    const auto x_at = [&](float seconds) { return animation.pose(model, seconds).at(0).position[0]; };

    CHECK(x_at(0.0F) == doctest::Approx(0.0F));
    CHECK(x_at(0.5F) == doctest::Approx(5.0F));
    CHECK(x_at(1.0F) == doctest::Approx(10.0F));
    CHECK(x_at(1.5F) == doctest::Approx(5.0F));
    CHECK(x_at(2.0F) == doctest::Approx(0.0F));
    CHECK(x_at(2.5F) == doctest::Approx(5.0F));
    CHECK(x_at(7.0F) == doctest::Approx(10.0F));
    CHECK(x_at(-0.5F) == doctest::Approx(5.0F));
    CHECK(x_at(std::numeric_limits<float>::infinity()) == doctest::Approx(0.0F));

    const auto pose = animation.pose(model, 0.5F);
    REQUIRE(pose.size() == 2);
    CHECK(pose[0].orientation == std::array<float, 4>{0, 0, 0, 1});
    CHECK(pose[1] == at(1, 2, 3));

    SUBCASE("an animation without a length stays at its start") {
        animation.duration = 0.0F;
        CHECK(x_at(1.0F) == doctest::Approx(0.0F));
    }
    SUBCASE("played a number of times, it holds its ends and stays at the last") {
        // Held, the curve ends at its last control and not at its first again.
        animation.tracks[0]->position->controls = {0, 0, 0, 10, 0, 0, 4, 0, 0};
        const auto once = [&](float seconds) { return animation.pose(model, seconds, 1).at(0).position[0]; };
        CHECK(once(0.0F) == doctest::Approx(0.0F));
        CHECK(once(1.5F) == doctest::Approx(7.0F));
        CHECK(once(2.0F) == doctest::Approx(4.0F));
        CHECK(once(2.5F) == doctest::Approx(4.0F));
        CHECK(once(99.0F) == doctest::Approx(4.0F));
        CHECK(once(-1.0F) == doctest::Approx(0.0F));

        const auto twice = [&](float seconds) { return animation.pose(model, seconds, 2).at(0).position[0]; };
        CHECK(twice(1.5F) == doctest::Approx(5.0F));
        CHECK(twice(2.5F) == doctest::Approx(5.0F));
        CHECK(twice(3.5F) == doctest::Approx(7.0F));
        CHECK(twice(4.0F) == doctest::Approx(4.0F));
        CHECK(twice(9.0F) == doctest::Approx(4.0F));

        // Without end, the last control is never reached.
        CHECK(x_at(1.5F) == doctest::Approx(5.0F));
        CHECK(x_at(2.0F) == doctest::Approx(0.0F));
    }
}

TEST_CASE("Drawable puts a mesh where its bone is as the first animation starts") {
    const std::vector<Vec3> stored{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    const auto moved_by = [&](const Gr2Scene& scene, const Vec3& by) {
        const auto positions = positions_of(built(scene));
        REQUIRE(positions.size() == stored.size());
        for (std::size_t i = 0; i < stored.size(); ++i) {
            CAPTURE(i);
            check_near(positions[i], {stored[i].x + by.x, stored[i].y + by.y, stored[i].z + by.z});
        }
    };

    SUBCASE("without an animation the bone's own transform places it") {
        moved_by(boned({{"bone", std::nullopt, at(10, 0, 0), no_change}}, "bone"), {10, 0, 0});
    }
    SUBCASE("a bone that is where the file stored the mesh for leaves it there") {
        const auto scene = boned({{"bone", std::nullopt, at(10, 2, -3), matrix_to(-10, -2, 3)}}, "bone");
        CHECK(positions_of(built(scene)) == stored);
    }
    SUBCASE("a bone is placed in its parent") {
        formats::Gr2Transform turned = at(0, 5, 0);
        turned.orientation = quarter_turn;
        const auto scene = boned({{"root", std::nullopt, turned, no_change}, {"bone", 0, at(1, 0, 0), no_change}}, "bone");
        const auto positions = positions_of(built(scene));
        // The child's step along x points along y once the parent has turned.
        check_near(positions[0], {0, 6, 0});
        check_near(positions[1], {0, 7, 0});
        check_near(positions[2], {-1, 6, 0});
    }
    SUBCASE("scale comes before the turn") {
        formats::Gr2Transform transform;
        transform.orientation = quarter_turn;
        transform.scale_shear = {2, 0, 0, 0, 3, 0, 0, 0, 1};
        const auto positions = positions_of(built(boned({{"bone", std::nullopt, transform, no_change}}, "bone")));
        check_near(positions[1], {0, 2, 0});
        check_near(positions[2], {-3, 0, 0});
    }
    SUBCASE("the normals turn with the mesh") {
        formats::Gr2Transform transform = at(4, 4, 4);
        transform.orientation = {std::numbers::sqrt2_v<float> / 2, 0, 0, std::numbers::sqrt2_v<float> / 2};
        const auto drawable = built(boned({{"bone", std::nullopt, transform, no_change}}, "bone"));
        check_near(drawable.posed(drawable.first_posture(), 0)[0].normal, {0, -1, 0});
        CHECK(drawable.meshes[0].vertices[0].normal == Vec3{0, 0, 1});
    }
    SUBCASE("the curves of the animation's track take the place of the bone's transform") {
        formats::Gr2Transform own = at(10, 0, 0);
        own.orientation = quarter_turn;
        own.scale_shear = {2, 0, 0, 0, 2, 0, 0, 0, 2};
        auto scene = boned({{"bone", std::nullopt, own, no_change}}, "bone");

        SUBCASE("a curve of one knot is its value") {
            animate(scene, "model", {{"other", constant({9, 9, 9}), {}, {}},
                                     {"bone", constant({0, 5, 0}), constant({0, 0, 0, 1}),
                                      constant({1, 0, 0, 0, 1, 0, 0, 0, 1})}});
            moved_by(scene, {0, 5, 0});
        }
        SUBCASE("a curve of several knots is where going round starts it") {
            animate(scene, "model", {{"bone", Gr2Scene::Curve{2, {0.0F, 0.5F, 1.0F}, {1, 2, 3, 7, 7, 7, 8, 8, 8}},
                                      constant({0, 0, 0, 1}), constant({1, 0, 0, 0, 1, 0, 0, 0, 1})}});
            moved_by(scene, {4, 4.5F, 5});
        }
        SUBCASE("a curve without knots leaves its part out") {
            animate(scene, "model", {{"bone", Gr2Scene::Curve{}, Gr2Scene::Curve{}, Gr2Scene::Curve{}}});
            moved_by(scene, {0, 0, 0});
        }
        SUBCASE("a curve the reader left out keeps the bone's own") {
            animate(scene, "model", {{"bone", std::nullopt, constant({0, 0, 0, 1}), std::nullopt}});
            const auto positions = positions_of(built(scene));
            check_near(positions[0], {10, 0, 0});
            check_near(positions[1], {12, 0, 0});
            check_near(positions[2], {10, 2, 0});
        }
        SUBCASE("an orientation is brought to length one") {
            animate(scene, "model", {{"bone", constant({0, 0, 0}), constant({0, 0, 3, 3}),
                                      constant({1, 0, 0, 0, 1, 0, 0, 0, 1})}});
            const auto positions = positions_of(built(scene));
            check_near(positions[1], {0, 1, 0});
            check_near(positions[2], {-1, 0, 0});
        }
        SUBCASE("a bone without a track keeps its own transform") {
            animate(scene, "model", {{"other", constant({9, 9, 9}), {}, {}}});
            check_near(positions_of(built(scene))[0], {10, 0, 0});
        }
        SUBCASE("only the track group of the model's name moves it") {
            animate(scene, "another model", {{"bone", constant({0, 5, 0}), Gr2Scene::Curve{}, Gr2Scene::Curve{}}});
            const auto drawable = built(scene);
            CHECK(!drawable.animation);
            check_near(positions_of(drawable)[0], {10, 0, 0});
        }
        SUBCASE("only the first animation counts") {
            animate(scene, "model", {{"bone", constant({0, 5, 0}), Gr2Scene::Curve{}, Gr2Scene::Curve{}}});
            animate(scene, "model", {{"bone", constant({0, 0, 8}), Gr2Scene::Curve{}, Gr2Scene::Curve{}}});
            moved_by(scene, {0, 5, 0});
        }
    }
    SUBCASE("a mesh whose bone the skeleton lacks, or whose model has no skeleton, stays where it is stored") {
        auto scene = boned({{"bone", std::nullopt, at(10, 0, 0), no_change}}, "no such bone");
        CHECK(positions_of(built(scene)) == stored);
        scene = boned({{"bone", std::nullopt, at(10, 0, 0), no_change}}, "bone");
        scene.models[0].skeleton = std::nullopt;
        CHECK(positions_of(built(scene)) == stored);
        scene.models[0].skeleton = 5;
        CHECK(positions_of(built(scene)) == stored);
    }
    SUBCASE("a mesh without bones stays where it is stored") {
        auto scene = boned({{"bone", std::nullopt, at(10, 0, 0), no_change}}, "bone");
        scene.meshes[0].bones.clear();
        CHECK(positions_of(built(scene)) == stored);
    }
}

TEST_CASE("Drawable::posture plays an animation on the first model alone") {
    auto scene = boned({{"bone", std::nullopt, at(10, 0, 0), no_change}}, "bone");
    scene.models.push_back(scene.models[0]);
    scene.models[1].name = "second";
    Gr2Scene::TrackGroup first{
        "model", {{"bone", Gr2Scene::Curve{1, {0.0F, 2.0F, 4.0F}, {0, 0, 0, 0, 0, 8, 0, 0, 0}}, {}, {}}}, {}, 0, {}};
    Gr2Scene::TrackGroup second = first;
    second.name = "second";
    scene.track_groups = {first, second};
    scene.animations.push_back({"animation", 4.0F, 0.1F, {0, 1}});
    const auto drawable = built(scene);
    REQUIRE(drawable.meshes.size() == 2);
    REQUIRE(drawable.animation);

    const auto origin = [&](const model::Posture& posture, std::size_t mesh) {
        return drawable.posed(posture, mesh).at(0).position;
    };
    SUBCASE("the other models keep their bones where the bones' own transforms have them") {
        const auto posture = drawable.posture(&*drawable.animation, 1.0F);
        check_near(origin(posture, 0), {0, 0, 4});
        check_near(origin(posture, 1), {10, 0, 0});
    }
    SUBCASE("without an animation the first model does too") {
        const auto posture = drawable.posture(nullptr, 1.0F);
        check_near(origin(posture, 0), {10, 0, 0});
        check_near(origin(posture, 1), {10, 0, 0});
    }
    SUBCASE("a posture has a skin matrix for each bone of each model, after one that moves nothing") {
        const auto posture = drawable.posture(&*drawable.animation, 1.0F);
        REQUIRE(drawable.skin_matrix_count() == 3);
        REQUIRE(posture.skin_matrices.size() == 3);
        CHECK(posture.skin_matrices[0] == model::identity);
        CHECK(drawable.skin_matrix_of(drawable.meshes[0], 0) == 1);
        CHECK(drawable.skin_matrix_of(drawable.meshes[1], 0) == 2);
        CHECK(posture.skin_matrices[1] == matrix_to(0, 0, 4));
        CHECK(posture.skin_matrices[2] == matrix_to(10, 0, 0));
    }
    SUBCASE("a posture without matrices leaves every vertex where it is stored") {
        check_near(origin(model::Posture{}, 0), {0, 0, 0});
        check_near(origin(model::Posture{}, 1), {0, 0, 0});
    }
    SUBCASE("the first posture is that of the file's own animation as it starts") {
        const auto posture = drawable.first_posture();
        check_near(origin(posture, 0), {0, 0, 0});
        check_near(origin(posture, 1), {10, 0, 0});
    }
    SUBCASE("an animation of another file plays on the model") {
        Gr2Scene other;
        other.track_groups.push_back({"MODEL", {{"bone", constant({0, 3, 0}), {}, {}}}, {}, 0, {}});
        other.animations.push_back({"other", 1.0F, 0.1F, {0}});
        const auto animation = model::Animation::bind(other, 0, drawable.models.front());
        REQUIRE(animation);
        check_near(origin(drawable.posture(&*animation, 0.5F), 0), {0, 3, 0});
    }
    SUBCASE("played once, an animation ends where its curves end") {
        check_near(origin(drawable.posture(&*drawable.animation, 3.0F), 0), {0, 0, 4});
        check_near(origin(drawable.posture(&*drawable.animation, 3.0F, 1), 0), {0, 0, 4});
        check_near(origin(drawable.posture(&*drawable.animation, 5.0F), 0), {0, 0, 4});
        check_near(origin(drawable.posture(&*drawable.animation, 5.0F, 1), 0), {0, 0, 0});
    }
}

TEST_CASE("Drawable::bone_place gives where a bone of the first model is in a posture, by its exact name") {
    formats::Gr2Transform turned = at(0, 5, 0);
    turned.orientation = quarter_turn;
    auto scene = boned({{"root", std::nullopt, turned, no_change}, {"Tip", 0, at(1, 0, 0), no_change}}, "Tip");
    scene.skeletons.push_back({"other", {{"Far", std::nullopt, at(7, 7, 7), no_change}}});
    scene.models.push_back(scene.models[0]);
    scene.models[1].name = "second";
    scene.models[1].skeleton = 1;
    scene.meshes.push_back(scene.meshes[0]);
    scene.meshes[1].bones[0].bone = "Far";
    scene.models[1].meshes = {1};
    animate(scene, "model", {{"Tip", Gr2Scene::Curve{1, {0.0F, 2.0F, 4.0F}, {2, 0, 0, 4, 0, 0, 2, 0, 0}}, {}, {}}});
    const auto drawable = built(scene);
    REQUIRE(drawable.animation);

    SUBCASE("a bone is where its parents put it") {
        const auto resting = drawable.posture(nullptr, 0.0F);
        REQUIRE(resting.bones.size() == 2);
        check_near(drawable.bone_place(resting, "root").value(), {0, 5, 0});
        check_near(drawable.bone_place(resting, "Tip").value(), {0, 6, 0});
    }
    SUBCASE("an animation moves it") {
        check_near(drawable.bone_place(drawable.first_posture(), "Tip").value(), {0, 7, 0});
        check_near(drawable.bone_place(drawable.posture(&*drawable.animation, 1.0F), "Tip").value(), {0, 8, 0});
    }
    SUBCASE("a name in other letters, or of a bone of another model, finds nothing") {
        const auto resting = drawable.posture(nullptr, 0.0F);
        CHECK(!drawable.bone_place(resting, "tip"));
        CHECK(!drawable.bone_place(resting, "Ti"));
        CHECK(!drawable.bone_place(resting, "Far"));
        CHECK(!drawable.bone_place(model::Posture{}, "Tip"));
    }
}

TEST_CASE("Drawable moves each vertex of a skinned mesh by the weights of its bones") {
    auto mesh = strip({0, 0}, {});
    mesh.bones = {{"still", {}, {}}, {"raised", {}, {}}, {"missing", {}, {}}};
    mesh.weights_per_vertex = 2;
    mesh.bone_weights = {255, 0, 0, 255, 51, 204, 255, 0, 128, 127, 255, 0};
    mesh.bone_indices = {0, 1, 0, 1, 0, 1, 1, 0, 2, 1, 9, 0};
    auto scene = scene_of(std::move(mesh));
    scene.skeletons.push_back({"skeleton",
                               {{"still", std::nullopt, {}, no_change}, {"raised", std::nullopt, at(0, 0, 10), no_change}}});
    scene.models[0].skeleton = 0;

    const auto drawable = built(scene);
    REQUIRE(!drawable.meshes.at(0).rigid);
    const auto posture = drawable.first_posture();
    const auto& skinned = drawable.meshes[0];
    REQUIRE(skinned.has_weights());
    REQUIRE(posture.skin_matrices.size() == 3);
    CHECK(drawable.skin_matrix_of(skinned, 0) == 1);
    CHECK(drawable.skin_matrix_of(skinned, 1) == 2);
    // A bone the skeleton lacks, and one the mesh does not have.
    CHECK(drawable.skin_matrix_of(skinned, 2) == 0);
    CHECK(drawable.skin_matrix_of(skinned, 9) == 0);
    const auto posed = drawable.posed(posture, 0);
    REQUIRE(posed.size() == skinned.vertices.size());
    const auto positions = positions_of(drawable);
    check_near(positions[0], {0, 0, 0});
    check_near(positions[1], {1, 0, 10});
    check_near(positions[2], {0, 1, 8});
    check_near(positions[3], {1, 0, 10});
    // Those two bones hold a vertex where it is stored.
    check_near(positions[4], {2, 0, 10.0F * 127 / 255});
    check_near(positions[5], {1, 1, 0});
    check_near(posed[2].normal, {0, 0, 1});
    const auto alone = drawable.posed_positions(posture, 0);
    REQUIRE(alone.size() == posed.size());
    for (std::size_t i = 0; i < posed.size(); ++i) {
        CHECK(alone[i] == posed[i].position);
    }
    const std::array<std::uint32_t, 2> two{4, 1};
    const auto of_two = drawable.posed_positions(posture, 0, two);
    REQUIRE(of_two.size() == 2);
    CHECK(of_two[0] == posed[4].position);
    CHECK(of_two[1] == posed[1].position);
    const std::array<std::uint32_t, 1> not_there{99};
    CHECK_THROWS_AS(drawable.posed_positions(posture, 0, not_there), std::out_of_range);
    CHECK_THROWS_AS(drawable.posed_positions(posture, 7, two), std::out_of_range);
    CHECK(drawable.meshes[0].vertices[1].position == Vec3{1, 0, 0});

    SUBCASE("the bones move it again at each moment of an animation") {
        scene.track_groups.push_back(
            {"model", {{"raised", Gr2Scene::Curve{1, {0.0F, 1.0F, 2.0F}, {0, 0, 0, 0, 0, 20, 0, 0, 0}}, {}, {}}}, {}, 0, {}});
        scene.animations.push_back({"animation", 2.0F, 0.1F, {0}});
        const auto animated = built(scene);
        REQUIRE(animated.animation);
        const auto half_way = animated.posture(&*animated.animation, 0.5F);
        check_near(animated.posed(half_way, 0).at(1).position, {1, 0, 10});
        check_near(animated.posed_positions(half_way, 0).at(2), {0, 1, 8});
        check_near(animated.posed(animated.first_posture(), 0).at(1).position, {1, 0, 0});
    }
}

TEST_CASE("scrolling_texture is that of the first batch that moves, on a rigid mesh") {
    Gr2Scene scene = scene_of(strip({9, 0, 1, 2}, {0, 2, 4}));
    scene.textures = {file_texture("plain.bmp", false), file_texture("SCRLp1p0_sky.bmp", false),
                      file_texture("SCRAn3p2_cloud.tif", true)};
    add_materials(scene);
    auto drawable = built(scene);
    REQUIRE(drawable.textures.size() == 3);

    const auto* moving = model::scrolling_texture(drawable, drawable.meshes[0]);
    REQUIRE(moving != nullptr);
    CHECK(moving->name == "SCRLp1p0_sky.bmp");

    drawable.meshes[0].rigid = false;
    CHECK(model::scrolling_texture(drawable, drawable.meshes[0]) == nullptr);

    drawable.meshes[0].rigid = true;
    drawable.meshes[0].batches.resize(2);
    CHECK(model::scrolling_texture(drawable, drawable.meshes[0]) == nullptr);
}

TEST_CASE("advance moves texture coordinates a fifth of a texture a second for each unit") {
    SUBCASE("a step forward") {
        model::Scroll scroll;
        model::advance(scroll, {0, 2, 0}, {0.25F, 0.5F}, 0.05F);
        CHECK(scroll.u == doctest::Approx(0.02F));
        CHECK(scroll.v == 0.0F);
    }
    SUBCASE("a step back is made as a step forward of the rest of a texture") {
        model::Scroll scroll;
        model::advance(scroll, {0, 0, -5}, {0.0F, 0.0F}, 0.05F);
        CHECK(scroll.u == 0.0F);
        CHECK(scroll.v == doctest::Approx(0.95F));
    }
    SUBCASE("a whole texture comes off once the first vertex is past two") {
        model::Scroll scroll{1.6F, 0.0F};
        model::advance(scroll, {0, 5, 0}, {0.5F, 0.0F}, 0.1F);
        CHECK(scroll.u == doctest::Approx(0.7F));
        scroll = {1.4F, 0.0F};
        model::advance(scroll, {0, 5, 0}, {0.5F, 0.0F}, 0.1F);
        CHECK(scroll.u == doctest::Approx(1.5F));
    }
    SUBCASE("over many frames the coordinates stay near and keep the pace") {
        for (const int amount : {1, -3, 9, -9}) {
            CAPTURE(amount);
            model::Scroll scroll;
            const std::array<float, 2> first{0.3F, -0.4F};
            const float frame = 1.0F / 60.0F;
            for (int i = 1; i <= 2000; ++i) {
                model::advance(scroll, {0, amount, -amount}, first, frame);
                REQUIRE(first[0] + scroll.u < 3.0F);
                REQUIRE(first[0] + scroll.u > -1.0F);
                REQUIRE(first[1] + scroll.v < 3.0F);
                if (i % 500 == 0) {
                    const double wanted = amount * 0.2 * (i / 60.0);
                    const double off = scroll.u - wanted;
                    CHECK(std::abs(off - std::round(off)) < 2e-3);
                    const double other = scroll.v + wanted;
                    CHECK(std::abs(other - std::round(other)) < 2e-3);
                }
            }
        }
    }
    CHECK(model::longest_frame == 0.1F);
}

TEST_CASE("ordered_by_depth puts the triangle with the nearest corner first") {
    const std::vector<float> depths{0.9F, 0.8F, 0.7F, 0.2F, 0.95F, 0.99F, 0.5F, 0.5F, 0.5F, 0.2F};
    SUBCASE("by the nearest of the three corners") {
        const std::vector<std::uint32_t> indices{0, 1, 2, 3, 4, 5, 6, 7, 8};
        CHECK(model::ordered_by_depth(indices, depths) == std::vector<std::uint32_t>{3, 4, 5, 6, 7, 8, 0, 1, 2});
    }
    SUBCASE("triangles as near as each other keep their order") {
        const std::vector<std::uint32_t> indices{6, 7, 8, 9, 0, 1, 8, 7, 6, 3, 1, 0};
        CHECK(model::ordered_by_depth(indices, depths) == std::vector<std::uint32_t>{9, 0, 1, 3, 1, 0, 6, 7, 8, 8, 7, 6});
    }
    SUBCASE("nothing to order") {
        CHECK(model::ordered_by_depth({}, depths).empty());
    }
}

TEST_CASE("placement stands a model where its object is, turned by the object's angles and at its scale") {
    using model::moved;
    using model::placement;
    const Vec3 nowhere{0, 0, 0};
    const Vec3 x{1, 0, 0};
    const Vec3 y{0, 1, 0};
    const Vec3 z{0, 0, 1};

    SUBCASE("a place of the world is given in the axes of the file, whose Z is the world's upright") {
        const auto placed = placement({10, 20, 30}, nowhere, 1.0F);
        check_near(moved(placed, nowhere), {10, -30, 20});
        check_near(moved(placed, {1, 2, 3}), {11, -28, 23});
    }
    SUBCASE("the scale sizes the model and not the place") {
        check_near(moved(placement({10, 20, 30}, nowhere, 4.0F), {1, 2, 3}), {14, -22, 32});
    }
    SUBCASE("each angle is a turn about one axis of the file, 1024 to the turn") {
        const auto about_x = placement(nowhere, {256, 0, 0}, 1.0F);
        check_near(moved(about_x, x), x);
        check_near(moved(about_x, y), z);
        check_near(moved(about_x, z), {0, -1, 0});
        const auto about_upright = placement(nowhere, {0, 256, 0}, 1.0F);
        check_near(moved(about_upright, x), y);
        check_near(moved(about_upright, y), {-1, 0, 0});
        check_near(moved(about_upright, z), z);
        const auto about_y = placement(nowhere, {0, 0, 256}, 1.0F);
        check_near(moved(about_y, x), {0, 0, -1});
        check_near(moved(about_y, y), y);
        check_near(moved(about_y, z), x);
        check_near(moved(placement(nowhere, {0, 128, 0}, 2.0F), x), {std::numbers::sqrt2_v<float>, std::numbers::sqrt2_v<float>, 0});
    }
    SUBCASE("the X angle turns first, then the Y angle, then the Z angle") {
        check_near(moved(placement(nowhere, {256, 256, 0}, 1.0F), x), y);
        check_near(moved(placement(nowhere, {256, 256, 0}, 1.0F), y), z);
        check_near(moved(placement(nowhere, {0, 256, 256}, 1.0F), x), y);
        check_near(moved(placement(nowhere, {0, 256, 256}, 1.0F), y), {0, 0, 1});
        check_near(moved(placement(nowhere, {256, 0, 256}, 1.0F), y), x);
    }
    SUBCASE("an angle outside one turn counts as the angle it comes to") {
        for (const float angle : {-768.0F, 1280.0F, -1792.0F}) {
            CAPTURE(angle);
            check_near(moved(placement(nowhere, {0, angle, 0}, 1.0F), x), y);
        }
    }
}

TEST_CASE("order_blended puts the batches of the farthest model first") {
    std::vector<model::Blended> queue{{0, 0, 5.0F}, {1, 0, 9.0F}, {2, 0, 5.0F}, {2, 1, 5.0F}, {3, 0, 1.0F}, {4, 2, 9.0F}};
    model::order_blended(queue);
    std::vector<std::pair<std::size_t, std::size_t>> order;
    for (const auto& blended : queue) {
        order.emplace_back(blended.mesh, blended.batch);
    }
    CHECK(order == std::vector<std::pair<std::size_t, std::size_t>>{{1, 0}, {4, 2}, {0, 0}, {2, 0}, {2, 1}, {3, 0}});
}
