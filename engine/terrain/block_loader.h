#pragma once

#include "engine/data/attachment_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/formats/image.h"
#include "engine/formats/terrain.h"
#include "engine/formats/terrain_files.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"
#include "engine/terrain/cover.h"
#include "engine/terrain/ground.h"
#include "engine/terrain/rules.h"
#include "engine/terrain/scenery.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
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
    // A square texture, RGB565, top row first.
    std::function<std::vector<std::uint16_t>(std::size_t number)> texture;
    std::function<std::vector<formats::TerrainObject>(std::size_t block)> objects;
    // What is placed on the overworld by hand, all of it.
    std::vector<formats::TerrainPlacement> placements{};

    static BlockSource reading(formats::TerrainFiles files);
};

// What the scenery is made by. A loader calls `model` and `sprite` from its own thread, once for
// a model and once for a sprite kind.
struct ScenerySource {
    formats::RecordTable kinds;
    data::ModelTable models;
    // Reads a model of the table. Nothing when it cannot be had.
    std::function<std::optional<model::Drawable>(std::size_t model)> model;
    // The sprite kinds of the ground cover, and a reader of the image of one. Without a reader
    // the blocks have no ground cover.
    std::vector<data::SpriteKind> sprites;
    std::function<std::optional<formats::Image>(std::size_t kind)> sprite;
    Rules rules = collectors_rules;
    // The lights that props carry, and the kinds of prop that take light in a way of their own
    // where there is terrain.
    data::PropLightTable prop_lights{};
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
        // The texture swaps that a body gets from what a monster wears.
        data::BodyTextureTable body_textures{};
        // Reads the model of a body as `body` does, with texture swaps applied. A loader calls
        // it once for a body and its swaps.
        std::function<std::optional<model::Drawable>(std::size_t body, const std::vector<data::TextureSwap>& swaps)>
            dressed{};
        // What the monsters of a body play when they do more than stand, bound to `model`: the
        // first of the body, or of an item that they wear on their own skeleton.
        std::function<model::AnimationSet(std::size_t body, const model::Model& model)> animations{};
    };
    std::optional<Inhabitants> inhabitants{};
};

struct GroundTexture {
    std::uint32_t number = 0;
    // Its mip levels, as `ground_mip_levels` gives them.
    std::vector<std::vector<std::uint16_t>> levels;
};

struct SceneryModel {
    // In the game's table of models, of bodies or of item models.
    std::size_t number = 0;
    model::Drawable drawable;
    // Of a body: see `ScenerySource::Inhabitants::animations`.
    model::AnimationSet animations{};
};

struct WornModel {
    // In the game's tables of item models and of bodies.
    std::size_t item_model = 0;
    std::size_t body = 0;
    model::Drawable drawable;
    // The body's, bound to this model.
    model::AnimationSet animations{};
};

struct DressedBody {
    // In the game's table of bodies.
    std::size_t body = 0;
    std::vector<data::TextureSwap> swaps;
    model::Drawable drawable;
};

struct CoverTexture {
    // Its index among the game's sprite kinds.
    std::size_t kind = 0;
    formats::Image image;
};

struct LoadedBlock {
    std::uint32_t number = 0;
    // Why the block could not be loaded. It then has nothing else.
    std::optional<std::string> failure;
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
    // The bodies of the monsters with texture swaps, with the swaps applied.
    std::vector<DressedBody> dressed;
    Cover cover;
    // The textures of its ground cover, which come once as well.
    std::vector<CoverTexture> images;
};

// Reads and builds blocks of the overworld on a worker thread, so that no frame waits for disk
// I/O. The render loop requests the blocks it wants and takes them when they are ready.
class BlockLoader {
public:
    BlockLoader(BlockSource source, formats::IndexedImage noise,
                std::optional<ScenerySource> scenery = std::nullopt);
    ~BlockLoader();
    BlockLoader(const BlockLoader&) = delete;
    BlockLoader& operator=(const BlockLoader&) = delete;

    // The blocks to load, in priority order. They replace those requested before: a block not
    // begun is dropped, and one that is being loaded, waits to be taken or could not be loaded is
    // not loaded again.
    void request(std::span<const std::uint32_t> blocks);
    // The blocks that are ready, in the order they were loaded, at most `most` of them.
    std::vector<LoadedBlock> take(std::size_t most);
    // Waits until a block is ready or nothing is left to load. False when nothing is ready.
    bool wait();

private:
    void work();
    LoadedBlock load(std::uint32_t number);
    void load_scenery(LoadedBlock& block, const formats::TerrainGrid& grid);

    const BlockSource source_;
    const formats::IndexedImage noise_;
    const std::optional<ScenerySource> scenery_;
    // Owned by the worker thread.
    std::vector<bool> textures_set_;
    // The vertices that the bounds of each model met so far are computed from; none for a model
    // that cannot be had.
    using BoundsVertices = std::unordered_map<std::size_t, std::optional<std::vector<formats::Vec3>>>;
    BoundsVertices bounds_vertices_;
    BoundsVertices body_bounds_vertices_;
    BoundsVertices item_model_bounds_vertices_;
    // The bones that a prop's light can be at, and the model-space positions of those that
    // each model met so far has.
    const std::vector<std::string> light_bone_names_;
    using LightBones = std::unordered_map<std::size_t, std::vector<std::pair<std::string, formats::Vec3>>>;
    LightBones light_bones_;
    // The names of the bones of the first model of each body met so far.
    using Bones = std::unordered_map<std::size_t, std::vector<std::string>>;
    Bones bones_of_bodies_;
    // Whether each model worn on a body's skeleton that was met so far can be had, by the
    // numbers of the model and of the body.
    using Worn = std::map<std::pair<std::size_t, std::size_t>, bool>;
    Worn worn_;
    // Whether each body with texture swaps that was met so far can be had.
    using Dressed = std::map<std::pair<std::size_t, std::vector<data::TextureSwap>>, bool>;
    Dressed dressed_;
    // The height-to-width ratio of the image of each sprite kind met so far; none for a kind
    // whose image cannot be had.
    std::unordered_map<std::size_t, std::optional<std::uint32_t>> height_per_width_;

    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<std::uint32_t> requested_;
    std::optional<std::uint32_t> loading_;
    std::deque<LoadedBlock> ready_;
    std::set<std::uint32_t> unreadable_;
    bool stopping_ = false;
    std::thread worker_;
};

} // namespace odl::terrain
