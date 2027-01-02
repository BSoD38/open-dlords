#pragma once

#include "engine/assets/effect_textures.h"
#include "engine/assets/install.h"
#include "engine/assets/tables.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/image.h"
#include "engine/model/animation.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <vector>

namespace odl::assets {

// The models of a game with their textures and animations. Any thread may read them.
class ModelLibrary {
public:
    // `install` and `tables` must outlive the library. Throws for a game without a model folder.
    ModelLibrary(const Install& install, const Tables& tables);

    // Loads the files that are needed at once or often and keeps them in memory as long as the library exists: the
    // body types of player characters with their hair, the props and body types in many parts of the world, and the
    // models of effects, each with all their animations. Every function below then takes them from memory. The
    // textures of effects follow on another thread. To be called before other threads use the library.
    void load_resident();
    // Keeps every file that is read from now on in memory too, for tests that load the same scenes many times. To be
    // called before other threads use the library.
    void keep_all_files();
    // Whether the file is kept in memory from the start.
    bool is_resident(const std::filesystem::path& file) const;

    // The file that the game opens for a name from one of its tables. Empty for an empty name.
    std::optional<std::filesystem::path> file_of(std::string_view name) const;
    // The contents of a file, without the leaves that the game's tables give some models.
    model::Drawable load(const std::filesystem::path& file) const;
    // The first animation of a file, bound to `model`. Empty when the file has no animation, or
    // Granny does not play it on the model.
    std::optional<model::Animation> animation(const std::filesystem::path& file, const model::Model& model) const;

    // The functions below return nothing when the game has no file for the model.

    // A model of the model table as drawn for a prop (a tree with its leaves), with the animation
    // that a new prop plays (`model::bind_starting_animation`).
    std::optional<model::Drawable> load_model(std::size_t number) const;
    // The same for an entry of another model table.
    std::optional<model::Drawable> load_model(const data::Model& entry) const;
    // An item as it lies in the world, by its index in the item model table.
    std::optional<model::Drawable> load_item_model(std::size_t number) const;
    // The model of a body type, as the game creates a monster of it. Its animation is the standing one:
    // number 0 in the body type's initial style. If the body type has no such animation that Granny plays
    // on the model, the model keeps its file's own animation.
    std::optional<model::Drawable> load_body(std::size_t body_type) const;
    // The same with a monster's texture swaps applied. The substitute textures come from the
    // folders that the swaps name.
    std::optional<model::Drawable> load_dressed_body(std::size_t body_type,
                                                     std::span<const data::TextureSwap> swaps) const;
    // Applies the texture swaps of a player character to its body model. Returns the number of textures replaced.
    std::size_t dress_player(model::Drawable& body, std::span<const data::TextureSwap> swaps) const;
    // An item that a creature wears in place of hair. It has its own skeleton, which the standing
    // animation of the body type's monsters poses as it poses the body's.
    std::optional<model::Drawable> load_worn(std::size_t item_model, std::size_t body_type) const;

    // The models that the Steam release draws as the sky.
    struct SkyModels {
        std::vector<model::Drawable> models;
        // For each file of the table, the index of its model. Empty for one that cannot be read.
        std::vector<std::optional<std::size_t>> model_by_file;
    };
    SkyModels load_sky_models() const;

    // The animations that the table lists for a model, bound to `model`, the first of its file.
    model::AnimationSet prop_animations(std::size_t number, const model::Model& model) const;
    // The same for an entry of another model table.
    model::AnimationSet animations(const data::Model& entry, const model::Model& model) const;
    // The animations of a body type for a weapon stance, bound to `model`, the first of its file. Only
    // those in `numbers`, or all of them if `numbers` is empty.
    model::AnimationSet body_animations(std::size_t body_type, std::optional<std::uint8_t> style,
                                        const model::Model& model, const std::set<std::uint8_t>& numbers = {}) const;

    void add_leaves(model::Drawable& drawable, const data::Model& entry) const;
    const EffectTextures& effect_textures() const { return effect_textures_; }
    // The image of a file of the game's sprites. Throws when it cannot be read.
    formats::Image sprite(std::string_view file) const;

private:
    formats::Gr2Scene scene(const std::filesystem::path& file) const;
    model::Drawable read(const std::filesystem::path& file) const;
    // Returns a reader of the game's Granny files by the names that its tables use.
    model::AnimationSet::SceneSource scenes() const;
    // Gives `drawable` the standing animation of a body type's monsters, if the game has the file and
    // Granny plays it on the drawable's first model.
    void bind_standing_animation(model::Drawable& drawable, const data::BodyType& body_type) const;
    // Returns a reader of substitute textures from the folders that the swaps name.
    model::Drawable::SwapSource substitutes() const;

    const Install* install_;
    const Tables* tables_;
    EffectTextures effect_textures_;
    std::map<std::filesystem::path, model::Drawable> resident_models_;
    std::map<std::filesystem::path, formats::Gr2Scene> resident_animations_;
    struct Kept {
        std::mutex mutex;
        std::map<std::filesystem::path, model::Drawable> models;
        std::map<std::filesystem::path, formats::Gr2Scene> scenes;
    };
    // Empty unless all files are kept.
    std::unique_ptr<Kept> kept_;
};

} // namespace odl::assets
