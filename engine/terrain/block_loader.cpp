#include "engine/terrain/block_loader.h"

#include "engine/level/props.h"

#include <algorithm>
#include <exception>
#include <memory>
#include <string_view>
#include <utility>

namespace odl::terrain {

namespace {

// The worker pauses while this many loaded blocks wait to be taken, so that they do not pile up.
constexpr std::size_t max_ready = 8;

} // namespace

BlockSource BlockSource::reading(formats::TerrainFiles files) {
    const auto shared = std::make_shared<const formats::TerrainFiles>(std::move(files));
    return {shared->textures().textures.size(), [shared](std::size_t block) { return shared->grid(block); },
            [shared](std::size_t block) { return shared->quadtree(block); },
            [shared](std::size_t number) { return shared->texture(number).pixels; },
            [shared](std::size_t block) { return shared->objects(block); },
            shared->placements()};
}

namespace {

// The names of the bones that the lights and emitters of props are attached to.
std::vector<std::string> bones_with_lights(const std::optional<ScenerySource>& scenery) {
    std::vector<std::string> names;
    const auto add = [&](const data::PropAnchor& anchor) {
        if (!anchor.bone.empty() && std::find(names.begin(), names.end(), anchor.bone) == names.end()) {
            names.push_back(anchor.bone);
        }
    };
    if (scenery) {
        std::for_each(scenery->prop_lights.lights.begin(), scenery->prop_lights.lights.end(), add);
        std::for_each(scenery->prop_lights.emitter_anchors.begin(), scenery->prop_lights.emitter_anchors.end(), add);
    }
    return names;
}

} // namespace

BlockLoader::BlockLoader(BlockSource source, formats::IndexedImage noise, std::optional<ScenerySource> scenery)
    : source_(std::move(source)), noise_(std::move(noise)), scenery_(std::move(scenery)),
      textures_set_(source_.texture_count, false), light_bone_names_(bones_with_lights(scenery_)),
      worker_([this] { work(); }) {}

BlockLoader::~BlockLoader() {
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    changed_.notify_all();
    worker_.join();
}

void BlockLoader::request(std::span<const std::uint32_t> blocks) {
    {
        const std::lock_guard lock(mutex_);
        requested_.clear();
        for (const auto block : blocks) {
            const bool there = block == loading_ || std::find(requested_.begin(), requested_.end(), block) != requested_.end() ||
                               unreadable_.contains(block) ||
                               std::any_of(ready_.begin(), ready_.end(),
                                           [block](const LoadedBlock& ready) { return ready.number == block; });
            if (!there) {
                requested_.push_back(block);
            }
        }
    }
    changed_.notify_all();
}

std::vector<LoadedBlock> BlockLoader::take(std::size_t max_count) {
    std::vector<LoadedBlock> taken;
    {
        const std::lock_guard lock(mutex_);
        while (taken.size() < max_count && !ready_.empty()) {
            taken.push_back(std::move(ready_.front()));
            ready_.pop_front();
        }
    }
    changed_.notify_all();
    return taken;
}

bool BlockLoader::wait() {
    std::unique_lock lock(mutex_);
    changed_.wait(lock, [this] { return !ready_.empty() || (requested_.empty() && !loading_); });
    return !ready_.empty();
}

void BlockLoader::work() {
    for (;;) {
        std::uint32_t number = 0;
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [this] { return stopping_ || (!requested_.empty() && ready_.size() < max_ready); });
            if (stopping_) {
                return;
            }
            number = requested_.front();
            requested_.pop_front();
            loading_ = number;
        }
        LoadedBlock ready;
        try {
            ready = load(number);
        } catch (const std::exception& error) {
            ready.number = number;
            ready.failure = error.what();
        }
        {
            const std::lock_guard lock(mutex_);
            if (ready.failure) {
                unreadable_.insert(number);
            }
            ready_.push_back(std::move(ready));
            loading_.reset();
        }
        changed_.notify_all();
    }
}

LoadedBlock BlockLoader::load(std::uint32_t number) {
    LoadedBlock block;
    block.number = number;
    const auto quadtree = source_.quadtree(number);
    for (const auto& tile : quadtree.tiles) {
        const bool brought = std::any_of(block.textures.begin(), block.textures.end(),
                                         [&](const GroundTexture& texture) { return texture.number == tile.texture; });
        if (tile.texture < textures_set_.size() && !textures_set_[tile.texture] && !brought) {
            block.textures.push_back({tile.texture, ground_mip_levels(source_.texture(tile.texture))});
        }
    }
    const auto grid = source_.grid(number);
    block.mesh = build_ground(grid, quadtree, noise_);
    if (scenery_) {
        load_scenery(block, grid);
    }
    for (const auto& texture : block.textures) {
        textures_set_[texture.number] = true;
    }
    return block;
}

void BlockLoader::load_scenery(LoadedBlock& block, const formats::TerrainGrid& grid) {
    using formats::Terrain;
    constexpr auto cells = static_cast<std::int32_t>(Terrain::cells_per_block);
    constexpr auto side = static_cast<std::int32_t>(Terrain::blocks_per_side);

    // Models first read for this block are cached separately and merged into the loader's caches
    // once the whole block has loaded.
    struct Meeting {
        BoundsVertices& known;
        const std::function<std::optional<model::Drawable>(std::size_t)>& read;
        std::vector<SceneryModel>& brought;
        BoundsVertices met{};

        // If set, receives the bone names of the first model of each drawable that is read.
        Bones* bones = nullptr;
        // If set, the bones whose positions are wanted, and where the positions for each model that
        // is read are stored.
        const std::vector<std::string>* light_bone_names = nullptr;
        LightBones* light_bones = nullptr;

        const std::vector<formats::Vec3>* bounds_vertices(std::size_t model) {
            auto found = known.find(model);
            if (found == known.end()) {
                found = met.find(model);
                if (found == met.end()) {
                    auto drawable = read(model);
                    found = met.emplace(model, std::nullopt).first;
                    if (drawable) {
                        const auto pose = drawable->initial_pose();
                        found->second = level::bounds_vertices(*drawable, pose);
                        if (light_bones != nullptr) {
                            for (const auto& name : *light_bone_names) {
                                if (const auto position = drawable->bone_position(pose, name)) {
                                    (*light_bones)[model].emplace_back(name, *position);
                                }
                            }
                        }
                        if (bones != nullptr && !drawable->models.empty()) {
                            auto& names = (*bones)[model];
                            for (const auto& bone : drawable->models.front().bones) {
                                names.push_back(bone.name);
                            }
                        }
                        brought.push_back({model, std::move(*drawable)});
                    }
                }
            }
            return found->second ? &*found->second : nullptr;
        }
    };
    LightBones light_bones_met;
    Meeting models{bounds_vertices_, scenery_->model, block.models, {}, nullptr, &light_bone_names_, &light_bones_met};
    const auto bounds_vertices = [&](std::size_t model) { return models.bounds_vertices(model); };
    const auto bone_position = [&](std::size_t model, std::string_view bone) -> std::optional<formats::Vec3> {
        models.bounds_vertices(model);
        for (const auto* bones : {&light_bones_, &light_bones_met}) {
            if (const auto model_bones = bones->find(model); model_bones != bones->end()) {
                for (const auto& [name, position] : model_bones->second) {
                    if (name == bone) {
                        return position;
                    }
                }
            }
        }
        return std::nullopt;
    };

    std::unordered_map<std::size_t, formats::TerrainGrid> neighbours;
    const auto shade_at = [&](std::int32_t x, std::int32_t z) -> std::optional<std::uint8_t> {
        if (x < 0 || z < 0 || x >= cells * side || z >= cells * side) {
            return std::nullopt;
        }
        const auto block_number = static_cast<std::size_t>((z / cells) * side + x / cells);
        const auto* points = &grid;
        if (block_number != block.number) {
            auto found = neighbours.find(block_number);
            if (found == neighbours.end()) {
                found = neighbours.emplace(block_number, source_.grid(block_number)).first;
            }
            points = &found->second;
        }
        return points->at(static_cast<std::size_t>(x % cells), static_cast<std::size_t>(z % cells)).shade;
    };

    decltype(height_per_width_) seen;
    const auto height_per_width = [&](std::size_t kind) {
        auto known = height_per_width_.find(kind);
        if (known == height_per_width_.end()) {
            known = seen.find(kind);
            if (known == seen.end()) {
                auto image = scenery_->sprite(kind);
                known = seen.emplace(kind, std::nullopt).first;
                if (image && image->width != 0) {
                    known->second = image->height / image->width;
                    block.images.push_back({kind, std::move(*image)});
                }
            }
        }
        return known->second;
    };

    const auto objects = source_.objects ? source_.objects(block.number) : std::vector<formats::TerrainObject>{};
    const SceneryTables tables{scenery_->kinds,
                               scenery_->models,
                               bounds_vertices,
                               scenery_->prop_lights.outdoor_model_lit_kinds,
                               scenery_->prop_lights.outdoors_without_highlight,
                               &scenery_->prop_lights,
                               bone_position};
    block.scenery = scenery_of(objects, block.number, grid, tables, shade_at, scenery_->rules);
    block.placed = placed_scenery_of(source_.placements, block.number, grid, tables, shade_at);
    for (const auto& prop : block.placed.props) {
        if (prop.second_model) {
            models.bounds_vertices(*prop.second_model);
        }
    }
    if (scenery_->animations) {
        for (auto& model : block.models) {
            if (!model.drawable.models.empty()) {
                model.animations = scenery_->animations(model.number, model.drawable.models.front());
            }
        }
    }
    if (scenery_->sprite) {
        block.cover = cover_of(objects, block.number, grid, {scenery_->sprites, height_per_width}, shade_at,
                               scenery_->rules);
    }
    if (const auto& inhabitants = scenery_->inhabitants) {
        Bones bones_met;
        Worn worn_met;
        Meeting bodies{body_bounds_vertices_, inhabitants->body, block.bodies, {}, &bones_met};
        Meeting item_models{item_model_bounds_vertices_, inhabitants->item_model, block.item_models};
        const auto gear = inhabitants->attachments
                              ? std::optional(level::GearTables{inhabitants->items, inhabitants->item_models,
                                                                *inhabitants->attachments,
                                                                inhabitants->body_textures,
                                                                &inhabitants->script_items})
                              : std::nullopt;
        const auto bone_of = [&](std::size_t body_type, std::string_view bone) -> std::optional<std::size_t> {
            auto names = bones_of_body_types_.find(body_type);
            if (names == bones_of_body_types_.end()) {
                names = bones_met.find(body_type);
                if (names == bones_met.end()) {
                    return std::nullopt;
                }
            }
            const auto found = std::find(names->second.begin(), names->second.end(), bone);
            return found != names->second.end()
                       ? std::optional(static_cast<std::size_t>(found - names->second.begin()))
                       : std::nullopt;
        };
        const auto can_attach_piece = [&](std::size_t model, std::optional<std::size_t> worn_by) {
            if (!worn_by) {
                return item_models.bounds_vertices(model) != nullptr;
            }
            const std::pair wearing(model, *worn_by);
            auto found = worn_.find(wearing);
            if (found == worn_.end()) {
                found = worn_met.find(wearing);
                if (found == worn_met.end()) {
                    auto drawable = inhabitants->worn ? inhabitants->worn(model, *worn_by) : std::nullopt;
                    found = worn_met.emplace(wearing, drawable.has_value()).first;
                    if (drawable) {
                        block.worn.push_back({model, *worn_by, std::move(*drawable)});
                    }
                }
            }
            return found->second;
        };
        Dressed dressed_met;
        const auto can_dress = [&](std::size_t body_type, const std::vector<data::TextureSwap>& swaps) {
            const std::pair wearing(body_type, swaps);
            auto found = dressed_.find(wearing);
            if (found == dressed_.end()) {
                found = dressed_met.find(wearing);
                if (found == dressed_met.end()) {
                    auto drawable = inhabitants->dressed ? inhabitants->dressed(body_type, swaps) : std::nullopt;
                    found = dressed_met.emplace(wearing, drawable.has_value()).first;
                    if (drawable) {
                        block.dressed.push_back({body_type, swaps, std::move(*drawable)});
                    }
                }
            }
            return found->second;
        };
        block.monsters = placed_monsters_of(
            source_.placements, block.number, grid,
            {inhabitants->monsters, inhabitants->bodies,
             [&](std::size_t body_type) { return bodies.bounds_vertices(body_type); },
             gear ? &*gear : nullptr, bone_of, can_attach_piece, can_dress},
            shade_at);
        block.items = placed_items_of(source_.placements, block.number, grid,
                                      {inhabitants->items, inhabitants->item_models,
                                       [&](std::size_t model) { return item_models.bounds_vertices(model); }},
                                      shade_at);
        if (inhabitants->animations) {
            const auto animate = [&](auto& loaded, std::size_t body_type) {
                if (!loaded.drawable.models.empty()) {
                    loaded.animations = inhabitants->animations(body_type, loaded.drawable.models.front());
                }
            };
            for (auto& body : block.bodies) {
                animate(body, body.number);
            }
            for (auto& worn : block.worn) {
                animate(worn, worn.body_type);
            }
        }
        body_bounds_vertices_.merge(bodies.met);
        item_model_bounds_vertices_.merge(item_models.met);
        bones_of_body_types_.merge(bones_met);
        worn_.merge(worn_met);
        dressed_.merge(dressed_met);
    }
    bounds_vertices_.merge(models.met);
    light_bones_.merge(light_bones_met);
    height_per_width_.merge(seen);
}

} // namespace odl::terrain
