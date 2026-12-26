#include "byte_builder.h"
#include "inhabitants.h"

#include "engine/formats/byte_reader.h"
#include "engine/level/items.h"
#include "engine/model/world_transform.h"
#include "engine/terrain/block_loader.h"
#include "engine/terrain/ground.h"

#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

using namespace odl;
using formats::Terrain;
using formats::TerrainGrid;
using formats::TerrainQuadtree;

namespace {

constexpr std::size_t texture_count = 5;

formats::IndexedImage noise() {
    return {2, 2, {0, 10, 20, 30}};
}

// Each block at a height and in a shade of its own.
TerrainGrid grid_of(std::size_t block) {
    TerrainGrid grid;
    grid.points.resize(Terrain::points_per_side * Terrain::points_per_side);
    for (auto& point : grid.points) {
        point.height = static_cast<float>(block) * 100.0F;
        point.shade = static_cast<std::uint8_t>(block * 10);
    }
    return grid;
}

// The left half in the texture of the block's number, the right half in the one after it.
TerrainQuadtree tiles_of(std::size_t block) {
    TerrainQuadtree tree;
    tree.tiles.resize(TerrainQuadtree::tiles_per_side * TerrainQuadtree::tiles_per_side);
    for (std::size_t tile = 0; tile < tree.tiles.size(); ++tile) {
        const bool right = tile % TerrainQuadtree::tiles_per_side >= TerrainQuadtree::tiles_per_side / 2;
        tree.tiles[tile].texture = static_cast<std::uint16_t>((block + (right ? 1 : 0)) % texture_count);
    }
    return tree;
}

std::vector<std::uint16_t> pixels_of(std::size_t texture) {
    return std::vector<std::uint16_t>(4, static_cast<std::uint16_t>(0x0841 * (texture + 1)));
}

// What a loader was asked to read, and a door that holds it inside one block until opened.
struct Reads {
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<std::size_t> grids;
    std::vector<std::size_t> textures;
    std::optional<std::size_t> held_block;
    bool inside = false;
    bool open = false;
    std::optional<std::size_t> unreadable;
    std::function<std::vector<formats::TerrainObject>(std::size_t)> objects;
    std::vector<formats::TerrainPlacement> placements;

    terrain::BlockSource source() {
        return {texture_count,
                [this](std::size_t block) {
                    {
                        const std::lock_guard lock(mutex);
                        grids.push_back(block);
                    }
                    changed.notify_all();
                    if (block == unreadable) {
                        throw formats::FormatError("a block that cannot be read");
                    }
                    return grid_of(block);
                },
                [this](std::size_t block) {
                    std::unique_lock lock(mutex);
                    if (block == held_block) {
                        inside = true;
                        changed.notify_all();
                        changed.wait(lock, [this] { return open; });
                    }
                    return tiles_of(block);
                },
                [this](std::size_t texture) {
                    const std::lock_guard lock(mutex);
                    textures.push_back(texture);
                    return pixels_of(texture);
                },
                objects, placements};
    }

    void wait_until_inside() {
        std::unique_lock lock(mutex);
        changed.wait(lock, [this] { return inside; });
    }

    void let_out() {
        {
            const std::lock_guard lock(mutex);
            open = true;
        }
        changed.notify_all();
    }

    bool wait_for_grids(std::size_t count) {
        std::unique_lock lock(mutex);
        return changed.wait_for(lock, std::chrono::seconds(20), [&] { return grids.size() >= count; });
    }

    std::vector<std::size_t> grids_read() {
        const std::lock_guard lock(mutex);
        return grids;
    }

    std::vector<std::size_t> textures_read() {
        const std::lock_guard lock(mutex);
        return textures;
    }
};

std::vector<terrain::LoadedBlock> all_of(terrain::BlockLoader& loader) {
    std::vector<terrain::LoadedBlock> blocks;
    while (loader.wait()) {
        for (auto& block : loader.take(3)) {
            blocks.push_back(std::move(block));
        }
    }
    return blocks;
}

std::vector<std::uint32_t> numbers_of(const std::vector<terrain::LoadedBlock>& blocks) {
    std::vector<std::uint32_t> numbers;
    for (const auto& block : blocks) {
        numbers.push_back(block.number);
    }
    return numbers;
}

std::vector<std::uint32_t> textures_of(const terrain::LoadedBlock& block) {
    std::vector<std::uint32_t> numbers;
    for (const auto& texture : block.textures) {
        numbers.push_back(texture.number);
    }
    return numbers;
}

} // namespace

TEST_CASE("a loader builds the requested blocks, the most wanted first, and delivers each texture once") {
    Reads reads;
    terrain::BlockLoader loader(reads.source(), noise());
    CHECK_FALSE(loader.wait());
    CHECK(loader.take(8).empty());

    const std::vector<std::uint32_t> wanted{2, 1};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(numbers_of(blocks) == wanted);
    for (const auto& block : blocks) {
        CAPTURE(block.number);
        const auto built = terrain::build_ground(grid_of(block.number), tiles_of(block.number), noise());
        CHECK(block.mesh.points == built.points);
        CHECK(block.mesh.water == built.water);
        CHECK(block.mesh.road_tiles == built.road_tiles);
    }
    CHECK(textures_of(blocks[0]) == std::vector<std::uint32_t>{2, 3});
    CHECK(textures_of(blocks[1]) == std::vector<std::uint32_t>{1});
    CHECK(blocks[0].textures[1].levels == terrain::ground_mip_levels(pixels_of(3)));
    CHECK(reads.textures_read() == std::vector<std::size_t>{2, 3, 1});

    SUBCASE("a block taken and requested again is rebuilt, with no texture to deliver") {
        const std::vector<std::uint32_t> again{2};
        loader.request(again);
        const auto second = all_of(loader);
        REQUIRE(numbers_of(second) == again);
        CHECK(second[0].textures.empty());
        CHECK(reads.grids_read() == std::vector<std::size_t>{2, 1, 2});
    }
}

TEST_CASE("a new request replaces the previous one, except for the block being loaded") {
    Reads reads;
    reads.held_block = 5;
    terrain::BlockLoader loader(reads.source(), noise());
    const std::vector<std::uint32_t> first{5, 6, 7};
    loader.request(first);
    reads.wait_until_inside();
    const std::vector<std::uint32_t> then{7, 5, 7};
    loader.request(then);
    reads.let_out();

    CHECK(numbers_of(all_of(loader)) == std::vector<std::uint32_t>{5, 7});
    CHECK(reads.grids_read() == std::vector<std::size_t>{5, 7});
}

TEST_CASE("a block that waits to be taken is not loaded again") {
    Reads reads;
    terrain::BlockLoader loader(reads.source(), noise());
    const std::vector<std::uint32_t> wanted{4};
    loader.request(wanted);
    REQUIRE(loader.wait());
    loader.request(wanted);
    CHECK(numbers_of(loader.take(8)) == wanted);
    CHECK_FALSE(loader.wait());
    CHECK(reads.grids_read() == std::vector<std::size_t>{4});
}

TEST_CASE("a block that fails to load throws where it would have been taken, and the others still come") {
    Reads reads;
    reads.unreadable = 2;
    terrain::BlockLoader loader(reads.source(), noise());
    const std::vector<std::uint32_t> wanted{1, 2, 3};
    loader.request(wanted);
    REQUIRE(reads.wait_for_grids(3));

    std::vector<terrain::LoadedBlock> blocks;
    std::size_t failures = 0;
    std::vector<std::size_t> taken_before_the_failure;
    while (loader.wait()) {
        try {
            for (auto& block : loader.take(8)) {
                blocks.push_back(std::move(block));
            }
        } catch (const formats::FormatError&) {
            ++failures;
            taken_before_the_failure.push_back(blocks.size());
        }
    }
    CHECK(failures == 1);
    CHECK(taken_before_the_failure == std::vector<std::size_t>{1});
    REQUIRE(numbers_of(blocks) == std::vector<std::uint32_t>{1, 3});
    // The texture that the unreadable block read comes with the next block that has it.
    CHECK(textures_of(blocks[0]) == std::vector<std::uint32_t>{1, 2});
    CHECK(textures_of(blocks[1]) == std::vector<std::uint32_t>{3, 4});
}

TEST_CASE("a loader pauses while eight blocks wait to be taken") {
    Reads reads;
    terrain::BlockLoader loader(reads.source(), noise());
    std::vector<std::uint32_t> wanted;
    for (std::uint32_t block = 0; block < 12; ++block) {
        wanted.push_back(block);
    }
    loader.request(wanted);
    REQUIRE(reads.wait_for_grids(8));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(reads.grids_read().size() == 8);
    CHECK(numbers_of(all_of(loader)) == wanted);
}

TEST_CASE("a loader destroyed with blocks left to load stops after the one in progress") {
    Reads reads;
    reads.held_block = 0;
    std::thread release;
    {
        terrain::BlockLoader loader(reads.source(), noise());
        const std::vector<std::uint32_t> wanted{0, 1, 2};
        loader.request(wanted);
        reads.wait_until_inside();
        // Nothing outside the loader shows that its destructor is waiting, so the block is let out after a delay.
        release = std::thread([&reads] {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            reads.let_out();
        });
    }
    release.join();
    CHECK(reads.grids_read() == std::vector<std::size_t>{0});
}

namespace {

// Two units long along model-space x, with a bone three units along model-space z.
model::Drawable a_stick() {
    model::Drawable stick;
    stick.models.push_back(
        {"stick", {{"Flame", std::nullopt, formats::Gr2Transform{1, {0.0F, 0.0F, 3.0F}}, model::identity}}});
    model::Mesh mesh;
    mesh.vertices = {{{0, 0, 0}, {}, {}}, {{2, 0, 0}, {}, {}}};
    stick.meshes.push_back(std::move(mesh));
    return stick;
}

// Kind 1 is of model 1, a stick, kind 2 of model 2, which cannot be had, and kind 3 of model 3, a
// stick as well.
struct Models {
    std::mutex mutex;
    std::vector<std::size_t> asked;
    data::PropLightTable prop_lights;

    terrain::ScenerySource source() {
        ByteBuilder table;
        table.u32(3).pad_to(formats::PropRecord::size);
        for (const std::int16_t model : std::initializer_list<std::int16_t>{1, 2, 3}) {
            ByteBuilder record;
            record.fixed_text("prop", 22).i16(model);
            table.append(record.pad_to(formats::PropRecord::size));
        }
        data::ModelTable models;
        models.models = {{"", 1.0F, {}, {}, {}, {}}, {"stick.grn", 1.0F, {}, {}, {}, {}},
                         {"gone.grn", 1.0F, {}, {}, {}, {}}, {"wall.grn", 2.0F, {}, {}, {}, {1.5F, 0.0F, 0.25F}}};
        return {formats::RecordTable::parse(table.bytes, formats::PropRecord::size), std::move(models),
                [this](std::size_t model) -> std::optional<model::Drawable> {
                    {
                        const std::lock_guard lock(mutex);
                        asked.push_back(model);
                    }
                    return model == 2 ? std::nullopt : std::optional(a_stick());
                },
                {},
                {},
                terrain::collectors_rules,
                prop_lights};
    }

    std::vector<std::size_t> models_asked() {
        const std::lock_guard lock(mutex);
        return asked;
    }
};

formats::TerrainObject prop_in(std::size_t block, std::int16_t kind, float x, float z) {
    return {formats::TerrainObject::Kind::Prop, kind,
            {static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size + x, 0.0F,
             static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size + z},
            {}, 1.0F, false};
}

formats::TerrainPlacement placed_in(std::size_t block, std::int32_t kind, float x, float y, float z) {
    formats::TerrainPlacement placement;
    placement.number = kind;
    placement.flags = formats::TerrainPlacement::Present;
    placement.position = {static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size + x, y,
                          static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size + z};
    placement.angles = {0, 256, 0};
    return placement;
}

} // namespace

TEST_CASE("a loader with a scenery source gives each block its props, and a model with the first block that has it") {
    Reads reads;
    reads.objects = [](std::size_t block) {
        return std::vector{prop_in(block, 1, 5000.0F, 6000.0F), prop_in(block, 2, 7000.0F, 8000.0F)};
    };
    Models models;
    terrain::BlockLoader loader(reads.source(), noise(), models.source());
    const std::vector<std::uint32_t> wanted{3, 4};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(numbers_of(blocks) == wanted);

    for (const auto& block : blocks) {
        CAPTURE(block.number);
        CHECK(block.scenery.refused == 0);
        CHECK(block.scenery.without_model == 1);
        REQUIRE(block.scenery.props.size() == 1);
        const auto& prop = block.scenery.props[0];
        CHECK(prop.kind == 1);
        CHECK(prop.model == 1);
        // On the ground of its block, in the block's shade, with the bounding sphere of the stick.
        CHECK(prop.position == formats::Vec3{static_cast<float>(block.number) * Terrain::block_size + 5000.0F,
                                             static_cast<float>(block.number) * 100.0F, 6000.0F});
        CHECK(prop.shade == block.number * 10);
        CHECK(prop.centre.x - prop.position.x == doctest::Approx(1.0).epsilon(0.02));
        CHECK(prop.radius == doctest::Approx(1.0).epsilon(0.02));
    }
    REQUIRE(blocks[0].models.size() == 1);
    CHECK(blocks[0].models[0].number == 1);
    CHECK(blocks[0].models[0].drawable.meshes.size() == 1);
    CHECK(blocks[1].models.empty());
    CHECK(models.models_asked() == std::vector<std::size_t>{1, 2});
}

TEST_CASE("a loader gives each block the lights that its props carry, at the bones of their models") {
    Reads reads;
    reads.objects = [](std::size_t block) {
        return block == 4 ? std::vector{prop_in(block, 1, 5000.0F, 6000.0F)} : std::vector<formats::TerrainObject>{};
    };
    reads.placements = {placed_in(3, 1, 1000.0F, 950.0F, 2000.0F), placed_in(4, 3, 3000.0F, 250.0F, 4000.0F)};
    Models models;
    models.prop_lights.lights = {{{1, "Flame", 1, 0, {}, 0, 0, 0}, false, {255, 255, 255}, 2000},
                                 {{1, "Wick", 1, 0, {}, 0, 0, 0}, false, {255, 255, 255}, 2000},
                                 {{3, "", 0, 1, {0, 100, 0}, 0, 0, 0}, false, {255, 0, 0}, 1000}};
    terrain::BlockLoader loader(reads.source(), noise(), models.source());
    const std::vector<std::uint32_t> wanted{3, 4};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(numbers_of(blocks) == wanted);

    const auto& third = blocks[0];
    CHECK(third.scenery.lights.empty());
    REQUIRE(third.placed.lights.size() == 1);
    // The bone is three units up the model, whose scale is 1.
    CHECK(third.placed.lights[0].position.x == doctest::Approx(3.0 * Terrain::block_size + 1000.0));
    CHECK(third.placed.lights[0].position.y == doctest::Approx(953.0));
    CHECK(third.placed.lights[0].position.z == doctest::Approx(2000.0));
    CHECK(third.placed.lights[0].range == 2000.0F);
    CHECK(third.placed.lights[0].colour == level::Colour{1.0F, 1.0F, 1.0F});

    // The model of the fourth block's prop came with the third: its bone is known still.
    const auto& fourth = blocks[1];
    REQUIRE(fourth.scenery.lights.size() == 1);
    CHECK(fourth.scenery.lights[0].position.x == doctest::Approx(4.0 * Terrain::block_size + 5000.0));
    CHECK(fourth.scenery.lights[0].position.y == doctest::Approx(403.0));
    CHECK(fourth.scenery.lights[0].position.z == doctest::Approx(6000.0));
    REQUIRE(fourth.placed.lights.size() == 1);
    CHECK(fourth.placed.lights[0] ==
          terrain::ObjectLight{{4.0F * Terrain::block_size + 3000.0F, 350.0F, 4000.0F}, 1000.0F, {1.0F, 0.0F, 0.0F}});
    CHECK(models.models_asked() == std::vector<std::size_t>{1, 3});
}

TEST_CASE("a loader gives each block the props placed on it, and a model once for them and the scenery") {
    Reads reads;
    reads.objects = [](std::size_t block) {
        return block == 4 ? std::vector{prop_in(block, 3, 5000.0F, 6000.0F)} : std::vector<formats::TerrainObject>{};
    };
    auto an_item = placed_in(3, 1, 100.0F, 0.0F, 100.0F);
    an_item.kind = formats::TerrainPlacement::Kind::Item;
    reads.placements = {placed_in(4, 1, 1000.0F, 950.0F, 2000.0F), placed_in(3, 3, 3000.0F, 250.0F, 4000.0F),
                        placed_in(3, 2, 100.0F, 0.0F, 100.0F),      an_item,
                        placed_in(4, 3, 100.0F, 0.0F, 200.0F),      placed_in(9, 1, 100.0F, 0.0F, 100.0F)};
    Models models;
    models.prop_lights.outdoors_lit_by_their_models = {3};
    terrain::BlockLoader loader(reads.source(), noise(), models.source());
    const std::vector<std::uint32_t> wanted{3, 4};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(numbers_of(blocks) == wanted);

    const auto& third = blocks[0];
    CHECK(third.scenery.props.empty());
    CHECK(third.placed.refused == 0);
    CHECK(third.placed.without_model == 1);
    REQUIRE(third.placed.props.size() == 1);
    const auto& wall = third.placed.props[0];
    CHECK(wall.kind == 3);
    CHECK(wall.model == 3);
    // At its own height and its own angles, at the scale of its model, in the block's shade.
    const formats::Vec3 stands{3.0F * Terrain::block_size + 3000.0F, 250.0F, 4000.0F};
    CHECK(wall.position == stands);
    CHECK(wall.transform == model::world_transform(stands, {0, 256, 0}, 2.0F));
    CHECK(wall.shade == 30);
    CHECK(wall.radius == doctest::Approx(2.0).epsilon(0.02));
    CHECK(wall.factors == data::LightFactors{1.5F, 0.0F, 0.25F});
    REQUIRE(third.models.size() == 1);
    CHECK(third.models[0].number == 3);

    const auto& fourth = blocks[1];
    REQUIRE(fourth.scenery.props.size() == 1);
    CHECK(fourth.scenery.props[0].model == 3);
    CHECK(fourth.scenery.props[0].factors == data::LightFactors{1.5F, 0.0F, 0.25F});
    REQUIRE(fourth.placed.props.size() == 2);
    CHECK(fourth.placed.props[0].model == 1);
    CHECK(fourth.placed.props[0].position.y == 950.0F);
    CHECK_FALSE(fourth.placed.props[0].factors.has_value());
    // One at height 0 is set on the block's ground.
    CHECK(fourth.placed.props[1].position.y == 400.0F);
    REQUIRE(fourth.models.size() == 1);
    CHECK(fourth.models[0].number == 1);
    CHECK(models.models_asked() == std::vector<std::size_t>{3, 2, 1});

    SUBCASE("and one whose blocks have no objects to read gives them still") {
        Reads without_objects;
        without_objects.placements = reads.placements;
        Models again;
        terrain::BlockLoader bare(without_objects.source(), noise(), again.source());
        bare.request(wanted);
        const auto bare_blocks = all_of(bare);
        REQUIRE(bare_blocks.size() == 2);
        CHECK(bare_blocks[0].scenery.props.empty());
        CHECK(bare_blocks[0].placed.props.size() == 1);
        CHECK(bare_blocks[1].scenery.props.empty());
        CHECK(bare_blocks[1].placed.props.size() == 2);
        CHECK(bare_blocks[1].cover.sprites.empty());
    }
}

namespace {

// Kind 1 is 100 wide and has an image three times as high as wide; the image of kind 2
// cannot be had, and that of kind 3 is empty.
struct Sprites {
    std::mutex mutex;
    std::vector<std::size_t> asked;

    void give_to(terrain::ScenerySource& source) {
        source.sprites = {
            {"", 0.0F, 0.0F}, {"grass.al8", 100.0F, 0.5F}, {"gone.al8", 50.0F, 0.0F}, {"empty.al8", 50.0F, 0.0F}};
        source.sprite = [this](std::size_t kind) -> std::optional<formats::Image> {
            {
                const std::lock_guard lock(mutex);
                asked.push_back(kind);
            }
            if (kind == 3) {
                return formats::Image{};
            }
            if (kind != 1) {
                return std::nullopt;
            }
            return formats::Image{2, 6, true, std::vector<std::byte>(2 * 6 * 4)};
        };
    }

    std::vector<std::size_t> kinds_asked() {
        const std::lock_guard lock(mutex);
        return asked;
    }
};

formats::TerrainObject sprite_in(std::size_t block, std::int16_t kind, float x, float z) {
    auto sprite = prop_in(block, kind, x, z);
    sprite.kind = formats::TerrainObject::Kind::Sprite;
    return sprite;
}

} // namespace

TEST_CASE("a loader gives each block its ground cover, and the image of a kind with the first that has it") {
    Reads reads;
    reads.objects = [](std::size_t block) {
        return std::vector{sprite_in(block, 1, 5000.0F, 6000.0F), prop_in(block, 1, 5000.0F, 6000.0F),
                           sprite_in(block, 2, 7000.0F, 8000.0F), sprite_in(block, 1, 5100.0F, 6100.0F),
                           sprite_in(block, 3, 5150.0F, 6150.0F), sprite_in(block, 1, 5200.0F, 6200.0F)};
    };
    Models models;
    Sprites sprites;
    auto source = models.source();
    sprites.give_to(source);
    SUBCASE("by the rules of the release it is given") {
        source.rules.cover_per_cell = 2;
    }
    const std::size_t held = source.rules.cover_per_cell == 2 ? 2 : 3;
    terrain::BlockLoader loader(reads.source(), noise(), std::move(source));
    const std::vector<std::uint32_t> wanted{3, 4};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(numbers_of(blocks) == wanted);

    for (const auto& block : blocks) {
        CAPTURE(block.number);
        CHECK(block.scenery.props.size() == 1);
        CHECK(block.cover.refused == 3 - held);
        CHECK(block.cover.without_texture == 2);
        REQUIRE(block.cover.sprites.size() == held);
        const auto& grass = block.cover.sprites[0];
        CHECK(grass.kind == 1);
        CHECK(grass.width == 100.0F);
        CHECK(grass.height == 300.0F);
        // Half its height above the ground of its block, in the block's shade.
        CHECK(grass.position == formats::Vec3{static_cast<float>(block.number) * Terrain::block_size + 5000.0F,
                                              static_cast<float>(block.number) * 100.0F + 150.0F, 6000.0F});
        CHECK(grass.shade == block.number * 10);
        CHECK(!grass.mirrored);
        CHECK(block.cover.sprites[1].mirrored);
    }
    REQUIRE(blocks[0].images.size() == 1);
    CHECK(blocks[0].images[0].kind == 1);
    CHECK(blocks[0].images[0].image.width == 2);
    CHECK(blocks[0].images[0].image.height == 6);
    CHECK(blocks[1].images.empty());
    CHECK(sprites.kinds_asked() == std::vector<std::size_t>{1, 2, 3});
}

TEST_CASE("a loader whose source has no sprite images gives no ground cover") {
    Reads reads;
    reads.objects = [](std::size_t block) { return std::vector{sprite_in(block, 1, 5000.0F, 6000.0F)}; };
    Models models;
    terrain::BlockLoader loader(reads.source(), noise(), models.source());
    const std::vector<std::uint32_t> wanted{3};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(blocks.size() == 1);
    CHECK(blocks[0].cover.sprites.empty());
    CHECK(blocks[0].cover.refused == 0);
    CHECK(blocks[0].cover.without_texture == 0);
    CHECK(blocks[0].images.empty());
}

TEST_CASE("a prop at a block's edge is lit by the shade of the block beside it too") {
    Reads reads;
    reads.objects = [](std::size_t block) { return std::vector{prop_in(block, 1, 500.0F, 5.0F * 1024.0F + 100.0F)}; };
    Models models;
    terrain::BlockLoader loader(reads.source(), noise(), models.source());
    const std::vector<std::uint32_t> wanted{17};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(blocks.size() == 1);
    REQUIRE(blocks[0].scenery.props.size() == 1);
    // Its own point and five round it have block 17's 170, three have block 16's 160.
    CHECK(blocks[0].scenery.props[0].shade == 168);
    CHECK(reads.grids_read() == std::vector<std::size_t>{17, 16});
}

TEST_CASE("a loader without a source of scenery reads no objects and gives no props") {
    Reads reads;
    std::atomic<int> read{0};
    reads.objects = [&](std::size_t block) {
        ++read;
        return std::vector{prop_in(block, 1, 5000.0F, 6000.0F)};
    };
    reads.placements = {placed_in(3, 1, 1000.0F, 950.0F, 2000.0F)};
    terrain::BlockLoader loader(reads.source(), noise());
    const std::vector<std::uint32_t> wanted{3};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(blocks.size() == 1);
    CHECK(blocks[0].scenery.props.empty());
    CHECK(blocks[0].placed.props.empty());
    CHECK(blocks[0].models.empty());
    CHECK(read == 0);

    SUBCASE("nor does one whose blocks have no objects to read") {
        Reads without_objects;
        Models models;
        terrain::BlockLoader bare(without_objects.source(), noise(), models.source());
        bare.request(wanted);
        const auto bare_blocks = all_of(bare);
        REQUIRE(bare_blocks.size() == 1);
        CHECK(bare_blocks[0].scenery.props.empty());
        CHECK(models.models_asked().empty());
    }
}

namespace {

// Monster 1 is of body 1 and item 1 lies as the item model 1, both sticks; monster 2 is of body 2
// and item 2 lies as the item model 2, neither of which can be had.
struct Inhabitants {
    std::mutex mutex;
    std::vector<std::size_t> bodies;
    std::vector<std::size_t> item_models;
    std::vector<std::pair<std::size_t, std::size_t>> worn;
    using Look = std::pair<std::size_t, std::vector<odl::data::TextureSwap>>;
    std::vector<Look> looks;
    bool looks_can_be_had = true;

    terrain::ScenerySource::Inhabitants source() {
        const auto reading = [this](std::vector<std::size_t>& asked) {
            return [this, &asked](std::size_t number) {
                const std::lock_guard lock(mutex);
                asked.push_back(number);
                return number == 2 ? std::nullopt : std::optional(a_stick());
            };
        };
        return {monsters_of({{1}, {2}}),
                bodies_of({1.0F, 2.0F, 3.0F}),
                items_of({1, 2}),
                item_models_of({{"", 0.0F}, {"cup.gr2", 4.0F}, {"gone.gr2", 1.0F}}),
                reading(bodies),
                reading(item_models)};
    }

    // Monster 1 has a sword, a wig that it wears in place of its hair, a helm and a shield. A
    // body has a bone for the sword and the shield and none for the helm. The sword and the wig
    // are of the item model 1, the shield of the item model 2.
    terrain::ScenerySource::Inhabitants dressed() {
        using odl::data::ItemRecord;
        auto inhabitants = source();
        inhabitants.monsters = monsters_of({{1, 0, 0, 0, {{1, 100, 3}, {7, 100, 4}, {8, 100, 5}, {4, 100, 6}}}, {2}});
        const auto shown = [](ItemRecord::Category category, std::uint16_t kind, std::uint16_t world_model,
                              std::uint32_t more = 0) {
            ItemRecord item;
            item.category = category;
            item.kind = kind;
            item.world_model = world_model;
            item.flags = ItemRecord::ShownOnCharacter | more;
            return item;
        };
        inhabitants.items.items.push_back(shown(ItemRecord::Weapon, 0, 1));
        inhabitants.items.items.push_back(shown(ItemRecord::Armour, 6, 1, ItemRecord::WornInPlaceOfHair));
        inhabitants.items.items.push_back(shown(ItemRecord::Armour, 5, 1));
        inhabitants.items.items.push_back(shown(ItemRecord::Shield, 0, 2));
        odl::data::AttachmentTable attachments;
        attachments.sockets = {"Grip", "S1", "S2", "S3", "S4", "S5", "S6", "S7", "S8", "S9", "CrownTop"};
        attachments.other_bodies = {true, std::uint8_t{0}, 2, 1};
        inhabitants.attachments = attachments;
        inhabitants.body = [this](std::size_t number) -> std::optional<model::Drawable> {
            const std::lock_guard lock(mutex);
            bodies.push_back(number);
            if (number == 2) {
                return std::nullopt;
            }
            auto body = a_stick();
            body.models.front().bones = {{"Root", {}, {}, {}}, {"Grip", 0, {}, {}}};
            return body;
        };
        inhabitants.worn = [this](std::size_t model, std::size_t body) {
            const std::lock_guard lock(mutex);
            worn.emplace_back(model, body);
            return std::optional(a_stick());
        };
        return inhabitants;
    }

    // Monster 1 is of body 25 and wears a wig, under which the head of that body has a swapped
    // texture; monster 3 is of the same body and bare.
    terrain::ScenerySource::Inhabitants with_other_textures() {
        using odl::data::BodyTextureTable;
        auto inhabitants = dressed();
        inhabitants.monsters = monsters_of({{25, 0, 0, 0, {{7, 100, 4}}}, {2}, {25}});
        inhabitants.bodies.bodies.resize(26, inhabitants.bodies.bodies[1]);
        inhabitants.items.items[3].body_variant = 1;
        BodyTextureTable::Variants variants;
        variants.body = 25;
        variants.slots[BodyTextureTable::Head] = {"ogrehead", {"ogreheadhair"}};
        inhabitants.body_textures.variant_folder = "textures/";
        inhabitants.body_textures.variants = {variants};
        inhabitants.dressed = [this](std::size_t body, const std::vector<odl::data::TextureSwap>& swaps) {
            const std::lock_guard lock(mutex);
            looks.emplace_back(body, swaps);
            return looks_can_be_had ? std::optional(a_stick()) : std::nullopt;
        };
        return inhabitants;
    }

    std::vector<std::pair<std::size_t, std::size_t>> worn_asked() {
        const std::lock_guard lock(mutex);
        return worn;
    }

    std::vector<Look> looks_asked() {
        const std::lock_guard lock(mutex);
        return looks;
    }

    std::vector<std::size_t> bodies_asked() {
        const std::lock_guard lock(mutex);
        return bodies;
    }

    std::vector<std::size_t> item_models_asked() {
        const std::lock_guard lock(mutex);
        return item_models;
    }
};

formats::TerrainPlacement placed_in(formats::TerrainPlacement::Kind what, std::size_t block, std::int32_t number,
                                    float x, float y, float z) {
    auto placement = placed_in(block, number, x, y, z);
    placement.kind = what;
    return placement;
}

} // namespace

TEST_CASE("a loader gives each block the monsters and the items placed on it, and a body or a model of an item "
          "with the first that has it") {
    using Kind = formats::TerrainPlacement::Kind;
    Reads reads;
    reads.placements = {placed_in(Kind::Monster, 3, 1, 3000.0F, 950.0F, 2000.0F),
                        placed_in(Kind::Item, 3, 1, 3000.0F, 250.0F, 4000.0F),
                        placed_in(3, 1, 500.0F, 0.0F, 500.0F),
                        placed_in(Kind::Monster, 4, 1, 100.0F, 0.0F, 200.0F),
                        placed_in(Kind::Monster, 4, 2, 300.0F, 0.0F, 400.0F),
                        placed_in(Kind::Item, 4, 2, 500.0F, 0.0F, 600.0F),
                        placed_in(Kind::Item, 4, 1, 700.0F, 0.0F, 800.0F),
                        placed_in(Kind::Monster, 9, 1, 100.0F, 0.0F, 100.0F)};
    Models models;
    Inhabitants inhabitants;
    auto scenery = models.source();
    scenery.inhabitants = inhabitants.source();
    terrain::BlockLoader loader(reads.source(), noise(), std::move(scenery));
    const std::vector<std::uint32_t> wanted{3, 4};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(numbers_of(blocks) == wanted);

    const auto& third = blocks[0];
    CHECK(third.monsters.refused + third.monsters.without_model + third.monsters.unseen == 0);
    REQUIRE(third.monsters.monsters.size() == 1);
    const auto& monster = third.monsters.monsters[0];
    CHECK(monster.kind == 1);
    CHECK(monster.model == 1);
    // On the ground of its block, facing as it is placed, at the scale of its body, in the block's shade.
    const formats::Vec3 stands{3.0F * Terrain::block_size + 3000.0F, 300.0F, 2000.0F};
    CHECK(monster.position == stands);
    CHECK(monster.transform == model::world_transform(stands, {0, 256, 0}, 2.0F));
    CHECK(monster.shade == 30);
    CHECK(monster.radius == doctest::Approx(2.0).epsilon(0.02));
    CHECK_FALSE(monster.factors.has_value());

    CHECK(third.items.refused + third.items.without_model == 0);
    REQUIRE(third.items.items.size() == 1);
    const auto& item = third.items.items[0];
    CHECK(item.kind == 1);
    CHECK(item.model == 1);
    // At its own height, at the scale of its model.
    const formats::Vec3 lies{3.0F * Terrain::block_size + 3000.0F, 250.0F, 4000.0F};
    CHECK(item.position == lies);
    CHECK(item.transform == model::world_transform(lies, {0, 256, 0}, 4.0F));
    CHECK(item.shade == 30);
    CHECK(item.radius == doctest::Approx(4.0).epsilon(0.02));

    REQUIRE(third.bodies.size() == 1);
    CHECK(third.bodies[0].number == 1);
    CHECK(third.bodies[0].drawable.meshes.size() == 1);
    REQUIRE(third.item_models.size() == 1);
    CHECK(third.item_models[0].number == 1);
    // The prop of the same number has the model of that number, which is another.
    CHECK(third.placed.props.size() == 1);
    REQUIRE(third.models.size() == 1);
    CHECK(third.models[0].number == 1);

    const auto& fourth = blocks[1];
    CHECK(fourth.monsters.without_model == 1);
    REQUIRE(fourth.monsters.monsters.size() == 1);
    CHECK(fourth.monsters.monsters[0].position.y == 400.0F);
    CHECK(fourth.items.without_model == 1);
    REQUIRE(fourth.items.items.size() == 1);
    CHECK(fourth.items.items[0].position.y == 400.0F + level::item_over_the_ground);
    CHECK(fourth.bodies.empty());
    CHECK(fourth.item_models.empty());
    CHECK(fourth.models.empty());

    CHECK(inhabitants.bodies_asked() == std::vector<std::size_t>{1, 2});
    CHECK(inhabitants.item_models_asked() == std::vector<std::size_t>{1, 2});
    CHECK(models.models_asked() == std::vector<std::size_t>{1});

    SUBCASE("and one whose source has no inhabitants gives neither") {
        Reads again;
        again.placements = reads.placements;
        Models alone;
        terrain::BlockLoader bare(again.source(), noise(), alone.source());
        bare.request(wanted);
        const auto bare_blocks = all_of(bare);
        REQUIRE(bare_blocks.size() == 2);
        for (const auto& block : bare_blocks) {
            CHECK(block.monsters.monsters.empty());
            CHECK(block.items.items.empty());
            CHECK(block.bodies.empty());
            CHECK(block.item_models.empty());
        }
        CHECK(bare_blocks[0].placed.props.size() == 1);
    }
}

TEST_CASE("a loader dresses the monsters of a block, and delivers what they wear with the first block that has it") {
    using Kind = formats::TerrainPlacement::Kind;
    Reads reads;
    reads.placements = {placed_in(Kind::Monster, 3, 1, 3000.0F, 950.0F, 2000.0F),
                        placed_in(Kind::Monster, 4, 1, 100.0F, 0.0F, 200.0F)};
    Models models;
    Inhabitants inhabitants;
    auto scenery = models.source();
    scenery.inhabitants = inhabitants.dressed();
    terrain::BlockLoader loader(reads.source(), noise(), std::move(scenery));
    const std::vector<std::uint32_t> wanted{3, 4};
    loader.request(wanted);
    const auto blocks = all_of(loader);
    REQUIRE(numbers_of(blocks) == wanted);

    // The sword at the bone of its socket, twice as large on a body of half its scale, and the
    // wig on the body's own skeleton. The body has no bone for the helm, and the shield no model.
    const std::vector<terrain::WornPiece> pieces{{0, 1, std::size_t{1}, 2.0F}, {0, 1, std::nullopt, 1.0F}};
    const auto& third = blocks[0];
    REQUIRE(third.monsters.monsters.size() == 1);
    CHECK(third.monsters.monsters[0].transform ==
          model::world_transform(third.monsters.monsters[0].position, {0, 256, 0}, 2.0F));
    CHECK(third.monsters.pieces == pieces);
    CHECK(third.monsters.pieces_skipped == 2);
    REQUIRE(third.item_models.size() == 1);
    CHECK(third.item_models[0].number == 1);
    REQUIRE(third.worn.size() == 1);
    CHECK(third.worn[0].item_model == 1);
    CHECK(third.worn[0].body == 1);
    CHECK(third.worn[0].drawable.meshes.size() == 1);

    // The second monster of the list is the odd one.
    const auto& fourth = blocks[1];
    REQUIRE(fourth.monsters.monsters.size() == 1);
    CHECK(fourth.monsters.monsters[0].transform ==
          model::mirrored(model::world_transform(fourth.monsters.monsters[0].position, {0, 256, 0}, 2.0F)));
    CHECK(fourth.monsters.pieces == pieces);
    CHECK(fourth.bodies.empty());
    CHECK(fourth.item_models.empty());
    CHECK(fourth.worn.empty());

    CHECK(inhabitants.bodies_asked() == std::vector<std::size_t>{1});
    CHECK(inhabitants.item_models_asked() == std::vector<std::size_t>{1, 2});
    CHECK(inhabitants.worn_asked() == std::vector<std::pair<std::size_t, std::size_t>>{{1, 1}});
}

TEST_CASE("a loader delivers the body of a monster with texture swaps with the swaps applied, once") {
    using Kind = formats::TerrainPlacement::Kind;
    Reads reads;
    reads.placements = {placed_in(Kind::Monster, 3, 1, 3000.0F, 950.0F, 2000.0F),
                        placed_in(Kind::Monster, 4, 3, 150.0F, 0.0F, 250.0F),
                        placed_in(Kind::Monster, 4, 1, 100.0F, 0.0F, 200.0F)};
    Models models;
    Inhabitants inhabitants;
    const std::vector<data::TextureSwap> hair{{"ogrehead", "textures/", "ogreheadhair"}};
    const std::vector<std::uint32_t> wanted{3, 4};

    SUBCASE("with the first block that has it") {
        auto scenery = models.source();
        scenery.inhabitants = inhabitants.with_other_textures();
        terrain::BlockLoader loader(reads.source(), noise(), std::move(scenery));
        loader.request(wanted);
        const auto blocks = all_of(loader);
        REQUIRE(numbers_of(blocks) == wanted);

        const auto& third = blocks[0];
        REQUIRE(third.monsters.monsters.size() == 1);
        CHECK(third.monsters.dressed == std::vector<terrain::DressedMonster>{{0, hair}});
        REQUIRE(third.dressed.size() == 1);
        CHECK(third.dressed[0].body == 25);
        CHECK(third.dressed[0].swaps == hair);
        CHECK(third.dressed[0].drawable.meshes.size() == 1);
        // The unswapped body comes too: the monster's bounds are computed from it.
        REQUIRE(third.bodies.size() == 1);
        CHECK(third.bodies[0].number == 25);

        // The bare one first, then the one in a wig.
        const auto& fourth = blocks[1];
        REQUIRE(fourth.monsters.monsters.size() == 2);
        CHECK(fourth.monsters.dressed == std::vector<terrain::DressedMonster>{{1, hair}});
        CHECK(fourth.dressed.empty());
        CHECK(fourth.bodies.empty());
        CHECK(inhabitants.looks_asked() == std::vector<Inhabitants::Look>{{25, hair}});
    }
    SUBCASE("once for the monsters of one block with the same swaps") {
        reads.placements.push_back(placed_in(Kind::Monster, 3, 1, 2500.0F, 950.0F, 1500.0F));
        auto scenery = models.source();
        scenery.inhabitants = inhabitants.with_other_textures();
        terrain::BlockLoader loader(reads.source(), noise(), std::move(scenery));
        loader.request(wanted);
        const auto blocks = all_of(loader);
        REQUIRE(numbers_of(blocks) == wanted);
        CHECK(blocks[0].monsters.dressed == std::vector<terrain::DressedMonster>{{0, hair}, {1, hair}});
        CHECK(blocks[0].dressed.size() == 1);
        CHECK(inhabitants.looks_asked().size() == 1);
    }
    SUBCASE("and leaves the monster with its unswapped body when the swapped one cannot be had") {
        inhabitants.looks_can_be_had = false;
        auto scenery = models.source();
        scenery.inhabitants = inhabitants.with_other_textures();
        terrain::BlockLoader loader(reads.source(), noise(), std::move(scenery));
        loader.request(wanted);
        const auto blocks = all_of(loader);
        REQUIRE(numbers_of(blocks) == wanted);
        CHECK(blocks[0].monsters.monsters.size() == 1);
        CHECK(blocks[0].monsters.dressed.empty());
        CHECK(blocks[0].dressed.empty());
        CHECK(blocks[1].monsters.monsters.size() == 2);
        CHECK(blocks[1].monsters.dressed.empty());
        CHECK(inhabitants.looks_asked().size() == 1);
    }
    SUBCASE("or when the source reads no such bodies") {
        auto scenery = models.source();
        scenery.inhabitants = inhabitants.with_other_textures();
        scenery.inhabitants->dressed = nullptr;
        terrain::BlockLoader loader(reads.source(), noise(), std::move(scenery));
        loader.request(wanted);
        const auto blocks = all_of(loader);
        REQUIRE(numbers_of(blocks) == wanted);
        CHECK(blocks[0].monsters.dressed.empty());
        CHECK(blocks[0].dressed.empty());
        CHECK(blocks[0].monsters.pieces.size() == 1);
    }
}

TEST_CASE("the texture-swapped body of a monster of a failed block comes with the next block that has it") {
    using Kind = formats::TerrainPlacement::Kind;
    Reads reads;
    reads.unreadable = 16;
    // The first monster of block 17 is placed clear of the block that cannot be read, the second
    // in its shade.
    reads.placements = {placed_in(Kind::Monster, 20, 1, 5000.0F, 0.0F, 6000.0F),
                        placed_in(Kind::Monster, 17, 1, 5000.0F, 0.0F, 6000.0F),
                        placed_in(Kind::Monster, 17, 1, 500.0F, 0.0F, 6000.0F)};
    Models models;
    Inhabitants inhabitants;
    auto scenery = models.source();
    scenery.inhabitants = inhabitants.with_other_textures();
    terrain::BlockLoader loader(reads.source(), noise(), std::move(scenery));
    const std::vector<std::uint32_t> wanted{17, 20};
    loader.request(wanted);

    std::vector<terrain::LoadedBlock> blocks;
    std::size_t failures = 0;
    while (loader.wait()) {
        try {
            for (auto& block : loader.take(8)) {
                blocks.push_back(std::move(block));
            }
        } catch (const formats::FormatError&) {
            ++failures;
        }
    }
    CHECK(failures == 1);
    REQUIRE(numbers_of(blocks) == std::vector<std::uint32_t>{20});
    CHECK(blocks[0].monsters.dressed.size() == 1);
    CHECK(blocks[0].dressed.size() == 1);
    CHECK(inhabitants.looks_asked().size() == 2);
}

TEST_CASE("what the monsters of a failed block wear comes with the next block that has it") {
    using Kind = formats::TerrainPlacement::Kind;
    Reads reads;
    reads.unreadable = 16;
    reads.placements = {placed_in(Kind::Monster, 20, 1, 5000.0F, 0.0F, 6000.0F),
                        placed_in(Kind::Monster, 17, 1, 500.0F, 0.0F, 6000.0F),
                        placed_in(Kind::Monster, 20, 1, 5000.0F, 0.0F, 7000.0F)};
    Models models;
    Inhabitants inhabitants;
    auto scenery = models.source();
    scenery.inhabitants = inhabitants.dressed();
    terrain::BlockLoader loader(reads.source(), noise(), std::move(scenery));
    const std::vector<std::uint32_t> wanted{17, 20};
    loader.request(wanted);

    std::vector<terrain::LoadedBlock> blocks;
    std::size_t failures = 0;
    while (loader.wait()) {
        try {
            for (auto& block : loader.take(8)) {
                blocks.push_back(std::move(block));
            }
        } catch (const formats::FormatError&) {
            ++failures;
        }
    }
    CHECK(failures == 1);
    REQUIRE(numbers_of(blocks) == std::vector<std::uint32_t>{20});
    CHECK(blocks[0].monsters.monsters.size() == 2);
    CHECK(blocks[0].monsters.pieces.size() == 4);
    CHECK(blocks[0].monsters.pieces[0].bone == std::size_t{1});
    CHECK(blocks[0].bodies.size() == 1);
    CHECK(blocks[0].item_models.size() == 1);
    CHECK(blocks[0].worn.size() == 1);
}

TEST_CASE("a body and a model of an item that a failed block read come with the next block that has them") {
    using Kind = formats::TerrainPlacement::Kind;
    Reads reads;
    // What is placed at block 17's edge takes its shade from block 16's grid, which cannot be read.
    reads.unreadable = 16;
    reads.placements = {placed_in(Kind::Item, 17, 1, 600.0F, 0.0F, 6000.0F),
                        placed_in(Kind::Monster, 17, 1, 500.0F, 0.0F, 6000.0F),
                        placed_in(Kind::Monster, 20, 1, 5000.0F, 0.0F, 6000.0F),
                        placed_in(Kind::Item, 20, 1, 5000.0F, 0.0F, 7000.0F)};
    Models models;
    Inhabitants inhabitants;
    auto scenery = models.source();
    scenery.inhabitants = inhabitants.source();
    terrain::BlockLoader loader(reads.source(), noise(), std::move(scenery));
    const std::vector<std::uint32_t> wanted{17, 20};
    loader.request(wanted);

    std::vector<terrain::LoadedBlock> blocks;
    std::size_t failures = 0;
    while (loader.wait()) {
        try {
            for (auto& block : loader.take(8)) {
                blocks.push_back(std::move(block));
            }
        } catch (const formats::FormatError&) {
            ++failures;
        }
    }
    CHECK(failures == 1);
    REQUIRE(numbers_of(blocks) == std::vector<std::uint32_t>{20});
    REQUIRE(blocks[0].bodies.size() == 1);
    CHECK(blocks[0].bodies[0].number == 1);
    CHECK(blocks[0].monsters.monsters.size() == 1);
    CHECK(inhabitants.bodies_asked() == std::vector<std::size_t>{1, 1});
    REQUIRE(blocks[0].item_models.size() == 1);
    CHECK(blocks[0].items.items.size() == 1);
}

TEST_CASE("a model that a failed block read comes with the next block that has it") {
    Reads reads;
    // Block 17's prop is placed at its edge, where its shade takes block 16's grid, which cannot be read.
    reads.unreadable = 16;
    reads.objects = [](std::size_t block) { return std::vector{prop_in(block, 1, 500.0F, 6000.0F)}; };
    Models models;
    terrain::BlockLoader loader(reads.source(), noise(), models.source());
    const std::vector<std::uint32_t> wanted{17, 20};
    loader.request(wanted);

    std::vector<terrain::LoadedBlock> blocks;
    std::size_t failures = 0;
    while (loader.wait()) {
        try {
            for (auto& block : loader.take(8)) {
                blocks.push_back(std::move(block));
            }
        } catch (const formats::FormatError&) {
            ++failures;
        }
    }
    CHECK(failures == 1);
    REQUIRE(numbers_of(blocks) == std::vector<std::uint32_t>{20});
    REQUIRE(blocks[0].models.size() == 1);
    CHECK(blocks[0].models[0].number == 1);
    CHECK(blocks[0].scenery.props.size() == 1);
    CHECK(models.models_asked() == std::vector<std::size_t>{1, 1});
}

TEST_CASE("the image of a sprite that a failed block read comes with the next block that has it") {
    Reads reads;
    // Block 17's sprite is placed at its edge, where its shade takes block 16's grid, which cannot be read.
    reads.unreadable = 16;
    reads.objects = [](std::size_t block) { return std::vector{sprite_in(block, 1, 500.0F, 6000.0F)}; };
    Models models;
    Sprites sprites;
    auto source = models.source();
    sprites.give_to(source);
    terrain::BlockLoader loader(reads.source(), noise(), std::move(source));
    const std::vector<std::uint32_t> wanted{17, 20};
    loader.request(wanted);

    std::vector<terrain::LoadedBlock> blocks;
    std::size_t failures = 0;
    while (loader.wait()) {
        try {
            for (auto& block : loader.take(8)) {
                blocks.push_back(std::move(block));
            }
        } catch (const formats::FormatError&) {
            ++failures;
        }
    }
    CHECK(failures == 1);
    REQUIRE(numbers_of(blocks) == std::vector<std::uint32_t>{20});
    REQUIRE(blocks[0].images.size() == 1);
    CHECK(blocks[0].images[0].kind == 1);
    CHECK(blocks[0].cover.sprites.size() == 1);
    CHECK(sprites.kinds_asked() == std::vector<std::size_t>{1, 1});
}
