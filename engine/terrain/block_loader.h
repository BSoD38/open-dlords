#pragma once

#include "engine/data/attachment_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/formats/picture.h"
#include "engine/formats/terrain.h"
#include "engine/formats/terrain_files.h"
#include "engine/model/drawable.h"
#include "engine/terrain/cover.h"
#include "engine/terrain/ground.h"
#include "engine/terrain/rules.h"
#include "engine/terrain/scenery.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace odl::terrain {

// Where the blocks of an overworld are read. A loader calls these from its own thread, one at
// a time.
struct BlockSource {
    std::size_t texture_count = 0;
    std::function<formats::TerrainGrid(std::size_t block)> grid;
    std::function<formats::TerrainQuadtree(std::size_t block)> quadtree;
    // A square, RGB565 by rows from the top.
    std::function<std::vector<std::uint16_t>(std::size_t number)> texture;
    std::function<std::vector<formats::TerrainObject>(std::size_t block)> objects;
    // What is placed on the overworld by hand, all of it.
    std::vector<formats::TerrainPlacement> placements{};

    static BlockSource reading(formats::TerrainFiles files);
};

// What the scenery is made by. A loader calls `model` and `sprite` from its own thread, once for
// a model and once for a kind of sprite.
struct ScenerySource {
    formats::RecordTable kinds;
    data::ModelTable models;
    // Reads a model of the table. Nothing when it cannot be had.
    std::function<std::optional<model::Drawable>(std::size_t model)> model;
    // The kinds of sprite of the ground cover, and a reader of the picture of one. Without a
    // reader the blocks have no ground cover.
    std::vector<data::SpriteKind> sprites;
    std::function<std::optional<formats::Picture>(std::size_t kind)> sprite;
    Rules rules = collectors_rules;
    // The kinds of prop that the game lights by the numbers of their models where there is
    // terrain, in rising order.
    std::vector<std::uint16_t> lit_by_their_models{};
    // What the monsters and the items among what is placed by hand are made by. Without it the
    // blocks have neither. A loader calls `body` and `item_model` as it calls `model`.
    struct Inhabitants {
        formats::RecordTable monsters;
        data::BodyTable bodies;
        data::ItemTable items;
        data::ItemModelTable item_models;
        // Reads the model of a body with the animation a monster of it stands in as its own.
        std::function<std::optional<model::Drawable>(std::size_t body)> body;
        std::function<std::optional<model::Drawable>(std::size_t model)> item_model;
        // What the monsters wear, and which of them are mirrored. Without it they are bare and
        // as their bodies are.
        std::optional<data::AttachmentTable> attachments{};
        // Reads the model of an item for a body that wears it on its own skeleton, with the
        // animation a monster of the body stands in. A loader calls it once for the two.
        std::function<std::optional<model::Drawable>(std::size_t model, std::size_t body)> worn{};
        // The pictures that a body shows by what a monster wears.
        data::BodyTextureTable body_textures{};
        // Reads the model of a body as `body` does, with those pictures in place of its
        // textures. A loader calls it once for a body and its pictures.
        std::function<std::optional<model::Drawable>(std::size_t body, const std::vector<data::TextureSwap>& swaps)>
            dressed{};
    };
    std::optional<Inhabitants> inhabitants{};
};

struct GroundTexture {
    std::uint32_t number = 0;
    // As `texture_levels` gives them.
    std::vector<std::vector<std::uint16_t>> levels;
};

struct SceneryModel {
    // In the game's table of models, of bodies or of item models.
    std::size_t number = 0;
    model::Drawable drawable;
};

struct WornModel {
    // In the game's tables of item models and of bodies.
    std::size_t item_model = 0;
    std::size_t body = 0;
    model::Drawable drawable;
};

struct DressedBody {
    // In the game's table of bodies.
    std::size_t body = 0;
    std::vector<data::TextureSwap> swaps;
    model::Drawable drawable;
};

struct CoverPicture {
    // Among the game's kinds of sprite.
    std::size_t kind = 0;
    formats::Picture picture;
};

struct LoadedBlock {
    std::uint32_t number = 0;
    GroundMesh mesh;
    // Those of its tiles that no block loaded before it has brought. A texture comes once, so
    // it is to be kept even when its block no longer is.
    std::vector<GroundTexture> textures;
    // None from a loader without a source of scenery.
    Scenery scenery;
    // The props among what is placed on it by hand. None from such a loader either.
    Scenery placed;
    // The models of the props of both, which come once as the textures do.
    std::vector<SceneryModel> models;
    // The monsters and the items among what is placed on it by hand, with the bodies and the
    // models they bring. None from a loader whose source has no inhabitants.
    Monsters monsters;
    Items items;
    std::vector<SceneryModel> bodies;
    // Of the items and of what the monsters hold.
    std::vector<SceneryModel> item_models;
    // Of what the monsters wear on their own skeletons.
    std::vector<WornModel> worn;
    // The bodies of the monsters that show other pictures, as they show them.
    std::vector<DressedBody> dressed;
    Cover cover;
    // The pictures of its ground cover, which come once as well.
    std::vector<CoverPicture> pictures;
};

// Reads and builds blocks of the overworld on a thread of its own, so that no frame waits for
// a disk. Whoever draws the frames says which blocks are wanted and takes them when they are
// ready.
class BlockLoader {
public:
    BlockLoader(BlockSource source, formats::IndexedPicture noise,
                std::optional<ScenerySource> scenery = std::nullopt);
    ~BlockLoader();
    BlockLoader(const BlockLoader&) = delete;
    BlockLoader& operator=(const BlockLoader&) = delete;

    // The blocks to load, the most wanted first. They take the place of those wanted before: a
    // block not begun is forgotten, and one that is being loaded or waits to be taken is not
    // loaded again.
    void request(std::span<const std::uint32_t> blocks);
    // The blocks that are ready, in the order they were loaded, `most` of them at most. Where
    // loading a block failed, throws what it threw in that block's place.
    std::vector<LoadedBlock> take(std::size_t most);
    // Waits until a block is ready or nothing is left to load. False when nothing is ready.
    bool wait();

private:
    struct Ready {
        LoadedBlock block;
        std::exception_ptr failure;
    };

    void work();
    LoadedBlock load(std::uint32_t number);
    void load_scenery(LoadedBlock& block, const formats::TerrainGrid& grid);

    const BlockSource source_;
    const formats::IndexedPicture noise_;
    const std::optional<ScenerySource> scenery_;
    // The worker's own.
    std::vector<bool> textures_given_;
    // The vertices each model met so far is measured by; none for a model that cannot be had.
    using Measured = std::unordered_map<std::size_t, std::optional<std::vector<formats::Vec3>>>;
    Measured measured_;
    Measured measured_bodies_;
    Measured measured_item_models_;
    // The names of the bones of the first model of each body met so far.
    using Bones = std::unordered_map<std::size_t, std::vector<std::string>>;
    Bones bones_of_bodies_;
    // Whether each model worn on a body's skeleton that was met so far can be had, by the
    // numbers of the model and of the body.
    using Worn = std::map<std::pair<std::size_t, std::size_t>, bool>;
    Worn worn_;
    // Whether each body with other pictures that was met so far can be had.
    using Dressed = std::map<std::pair<std::size_t, std::vector<data::TextureSwap>>, bool>;
    Dressed dressed_;
    // How many times as high as wide the picture of each kind of sprite met so far is; none for
    // a kind whose picture cannot be had.
    std::unordered_map<std::size_t, std::optional<std::uint32_t>> tall_;

    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<std::uint32_t> requested_;
    std::optional<std::uint32_t> loading_;
    std::deque<Ready> ready_;
    bool stopping_ = false;
    std::thread worker_;
};

} // namespace odl::terrain
