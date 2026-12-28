#pragma once

#include "engine/assets/install.h"
#include "engine/assets/tables.h"
#include "engine/formats/image.h"
#include "engine/model/animation.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <vector>

namespace odl::assets {

// The models of a game with their textures, and their animations. Any thread may read them.
class ModelLibrary {
public:
    // Both have to outlive it. Throws for a game without a folder of models.
    ModelLibrary(const Install& install, const Tables& tables);

    // The file the game opens for a name of one of its tables, none for an empty one.
    std::optional<std::filesystem::path> file_of(std::string_view name) const;
    // What a file holds, without the leaves that the game's tables give some models.
    model::Drawable load(const std::filesystem::path& file) const;
    // The first animation of a file, bound to `model`. Nothing when the file has no animation,
    // or none that Granny plays on the model.
    std::optional<model::Animation> animation(const std::filesystem::path& file, const model::Model& model) const;

    // Those that follow give nothing when the game has no file for the model.

    // A model of the table as a prop of it is drawn, a tree with its leaves, with the animation
    // that a new prop plays (`model::bind_starting_animation`).
    std::optional<model::Drawable> load_model(std::size_t number) const;
    // The same for a model of another table.
    std::optional<model::Drawable> load_model(const data::Model& entry) const;
    // An item as it lies in the world, by its number among the item models.
    std::optional<model::Drawable> load_item_model(std::size_t number) const;
    // A body as the game makes a monster of it: its model, whose animation is the one the game
    // plays by the number 0 on a body in the style it is set up in, which a monster stands in.
    // The model keeps its file's own where the body has no such animation that Granny plays on
    // it.
    std::optional<model::Drawable> load_body(std::size_t body) const;
    // The body with a monster's texture swaps applied, which the game reads from the folders
    // the swaps name.
    std::optional<model::Drawable> load_dressed_body(std::size_t body, std::span<const data::TextureSwap> swaps) const;
    // Applies the texture swaps of a member of the party to the model of its body. Gives how
    // many textures were replaced.
    std::size_t dress_member(model::Drawable& body, std::span<const data::TextureSwap> swaps) const;
    // An item as a body wears it in place of hair: on a skeleton of its own, which the animation
    // that a monster of the body stands in poses as it poses the body's.
    std::optional<model::Drawable> load_worn(std::size_t item_model, std::size_t body) const;

    // The models that the Steam release draws as the sky.
    struct SkyModels {
        std::vector<model::Drawable> models;
        // For each file of the table, the index of its model. Nothing for one that cannot be read.
        std::vector<std::optional<std::size_t>> of_file;
    };
    SkyModels load_sky_models() const;

    // The animations that the table lists for a model, bound to `model`, the first of its file.
    model::AnimationSet prop_animations(std::size_t number, const model::Model& model) const;
    // The same for a model of another table.
    model::AnimationSet animations(const data::Model& entry, const model::Model& model) const;
    // Those of a body in a way of holding a weapon, bound to `model`, the first of its file: those
    // of `numbers` alone, or all without any.
    model::AnimationSet body_animations(std::size_t body, std::optional<std::uint8_t> style, const model::Model& model,
                                        const std::set<std::uint8_t>& numbers = {}) const;

    // Gives a model the leaves that `entry` has for it.
    void add_leaves(model::Drawable& drawable, const data::Model& entry) const;
    // The image of a file of the game's sprites. Throws when it cannot be read.
    formats::Image sprite(std::string_view file) const;

private:
    // Reads the game's Granny file of a name as its tables spell it.
    model::AnimationSet::SceneSource scenes() const;
    // Gives `drawable` the animation that a monster of a body stands in, where the game has the
    // file and Granny plays it on the drawable's first model.
    void bind_standing_animation(model::Drawable& drawable, const data::Body& body) const;
    // Reads a substitute texture from the folder its swap names.
    model::Drawable::SwapSource substitutes() const;

    const Install* install_;
    const Tables* tables_;
};

} // namespace odl::assets
