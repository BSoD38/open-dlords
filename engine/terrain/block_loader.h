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

// The callbacks that read the blocks of an overworld. A loader calls them from its own thread, one
// at a time.
struct BlockSource {
    std::size_t texture_count = 0;
    std::function<formats::TerrainGrid(std::size_t block)> grid;
    std::function<formats::TerrainQuadtree(std::size_t block)> quadtree;
    // A square texture, RGB565, top row first.
    std::function<std::vector<std::uint16_t>(std::size_t number)> texture;
    std::function<std::vector<formats::TerrainObject>(std::size_t block)> objects;
    // All objects placed by hand on the overworld.
    std::vector<formats::TerrainPlacement> placements{};

    static BlockSource reading(formats::TerrainFiles files);
};

// The tables and callbacks that the scenery is created from. A loader calls `model` once for each
// model and `sprite` once for each sprite kind, from its own thread.
struct ScenerySource {
    formats::RecordTable kinds;
    data::ModelTable models;
    // Reads a model of the model table. Empty when it cannot be loaded.
    std::function<std::optional<model::Drawable>(std::size_t model)> model;
    // The sprite kinds of the ground cover, and a callback that reads the image of a kind. Without
    // the callback the blocks have no ground cover.
    std::vector<data::SpriteKind> sprites;
    std::function<std::optional<formats::Image>(std::size_t kind)> sprite;
    Rules rules = collectors_rules;
    // The lights that props carry, and the prop kinds that are lit differently on terrain.
    data::PropLightTable prop_lights{};
    // The data that the monsters and items placed by hand are created from. Without it the blocks
    // have neither. A loader calls `body` and `item_model` in the same way as `model`.
    struct Inhabitants {
        formats::RecordTable monsters;
        data::BodyTable bodies;
        data::ItemTable items;
        data::ItemModelTable item_models;
        // Reads the model of a body type, with the standing animation of its monsters as the model's own
        // animation.
        std::function<std::optional<model::Drawable>(std::size_t body_type)> body;
        std::function<std::optional<model::Drawable>(std::size_t model)> item_model;
        // What the monsters wear, and which of them are mirrored. Without it they wear nothing and
        // are not mirrored.
        std::optional<data::AttachmentTable> attachments{};
        // Reads the model of an item that a body type wears with a skeleton of its own, with the
        // standing animation of the body type's monsters. A loader calls it once for each pair of
        // item model and body type.
        std::function<std::optional<model::Drawable>(std::size_t model, std::size_t body_type)> worn{};
        // The texture swaps that a body type gets from what a monster wears.
        data::BodyTextureTable body_textures{};
        // Reads the model of a body type as `body` does, with texture swaps applied. A loader calls
        // it once for each combination of body type and swaps.
        std::function<std::optional<model::Drawable>(std::size_t body_type,
                                                     const std::vector<data::TextureSwap>& swaps)>
            dressed{};
        // The animations that monsters of a body type play besides standing, bound to `model`: the
        // first model of the body type, or of an item that they wear with a skeleton of its own.
        std::function<model::AnimationSet(std::size_t body_type, const model::Model& model)> animations{};
        // What the scripts of the monsters can put on them.
        level::ScriptItems script_items{};
    };
    std::optional<Inhabitants> inhabitants{};
    // The animations that the table lists for a model, bound to `model`, the first of its file. Without it the props
    // have none to turn with.
    std::function<model::AnimationSet(std::size_t number, const model::Model& model)> animations{};
};

struct GroundTexture {
    std::uint32_t number = 0;
    // Its mip levels, as `ground_mip_levels` gives them.
    std::vector<std::vector<std::uint16_t>> levels;
};

struct SceneryModel {
    // The index in the game's model table, body table or item model table.
    std::size_t number = 0;
    model::Drawable drawable;
    // Of a prop's model or of a body type: see `ScenerySource::animations` and
    // `ScenerySource::Inhabitants::animations`.
    model::AnimationSet animations{};
};

struct WornModel {
    // Indices in the game's item model table and body table.
    std::size_t item_model = 0;
    std::size_t body_type = 0;
    model::Drawable drawable;
    // The body type's animations, bound to this model.
    model::AnimationSet animations{};
};

struct DressedBody {
    // The index in the game's body table.
    std::size_t body_type = 0;
    std::vector<data::TextureSwap> swaps;
    model::Drawable drawable;
};

struct CoverTexture {
    // The index of the sprite kind.
    std::size_t kind = 0;
    formats::Image image;
};

struct LoadedBlock {
    std::uint32_t number = 0;
    // Why the block could not be loaded. All other fields except `number` are then empty.
    std::optional<std::string> failure;
    GroundMesh mesh;
    // The textures of the block's tiles that no earlier block has delivered. Each texture is
    // delivered only once, so keep it after its block is unloaded.
    std::vector<GroundTexture> textures;
    // Empty from a loader without a scenery source.
    Scenery scenery;
    // The props placed by hand on the block. Also empty from such a loader.
    Scenery placed;
    // The models of the props in both, and those that the placed props show once they are opened or broken. Like the
    // textures, each is delivered only once.
    std::vector<SceneryModel> models;
    // The monsters and items placed by hand on the block, with the body type and item models that they
    // need and no earlier block has delivered. Empty from a loader whose source has no inhabitants.
    Monsters monsters;
    Items items;
    std::vector<SceneryModel> bodies;
    // The models of the items and of what the monsters hold.
    std::vector<SceneryModel> item_models;
    // The models of the worn items that have skeletons of their own.
    std::vector<WornModel> worn;
    // The bodies of the monsters that have texture swaps, with the swaps applied.
    std::vector<DressedBody> dressed;
    Cover cover;
    // The textures of the block's ground cover, each delivered only once as well.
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

    // Sets the blocks to load, in priority order, replacing the previous request. Blocks not yet
    // started are dropped. A block that is being loaded, is waiting to be taken or could not be
    // loaded is not loaded again.
    void request(std::span<const std::uint32_t> blocks);
    // Returns at most `max_count` of the loaded blocks, in the order they were loaded.
    std::vector<LoadedBlock> take(std::size_t max_count);
    // Waits until a block is ready or nothing is left to load. Returns false when no block is
    // ready.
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
    // For each model seen so far, the vertices that its bounds are computed from. Empty for a model
    // that cannot be loaded.
    using BoundsVertices = std::unordered_map<std::size_t, std::optional<std::vector<formats::Vec3>>>;
    BoundsVertices bounds_vertices_;
    BoundsVertices body_bounds_vertices_;
    BoundsVertices item_model_bounds_vertices_;
    // The names of the bones that a prop's light can be attached to, and for each model seen so
    // far, the model-space positions of those bones that it has.
    const std::vector<std::string> light_bone_names_;
    using LightBones = std::unordered_map<std::size_t, std::vector<std::pair<std::string, formats::Vec3>>>;
    LightBones light_bones_;
    // The bone names of the first model of each body type seen so far.
    using Bones = std::unordered_map<std::size_t, std::vector<std::string>>;
    Bones bones_of_body_types_;
    // Whether each item model worn with a skeleton of its own could be loaded, by model index and
    // body type, for those seen so far.
    using Worn = std::map<std::pair<std::size_t, std::size_t>, bool>;
    Worn worn_;
    // Whether each body type with texture swaps seen so far could be loaded.
    using Dressed = std::map<std::pair<std::size_t, std::vector<data::TextureSwap>>, bool>;
    Dressed dressed_;
    // The height-to-width ratio of the image of each sprite kind seen so far. Empty for a kind
    // whose image cannot be loaded.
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
