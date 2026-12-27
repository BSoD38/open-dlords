#pragma once

#include "engine/data/action_table.h"
#include "engine/data/attachment_table.h"
#include "engine/data/body_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class ModelLibrary {
public:
    // `import_dir` holds what the importer took out of the game's executable; it is filled when
    // it does not hold an import of this game.
    ModelLibrary(const std::filesystem::path& game_dir, const std::filesystem::path& import_dir);

    // The Granny files of the game's models, sorted by name.
    const std::vector<std::filesystem::path>& files() const { return files_; }
    // The index in `files` of a file given by its name, with or without `.gr2`. Throws when there is none.
    std::size_t find(std::string_view name) const;
    // What the file holds, without the leaves that the game's tables give some models.
    odl::model::Drawable load(const std::filesystem::path& file) const;
    // A model of the game's table as a prop of it is drawn, a tree with its leaves, with the
    // animation that a new prop plays (`model::bind_starting_animation`). Nothing when the game
    // has no file for the model.
    std::optional<odl::model::Drawable> load_model(std::size_t number) const;
    // The same for a model of another table.
    std::optional<odl::model::Drawable> load_model(const odl::data::Model& entry) const;
    // The animations that the table lists for a model, bound to `model`, the first of its file.
    odl::model::AnimationSet prop_animations(std::size_t number, const odl::model::Model& model) const;
    // The leaves that the table gives a model of `entry`. An image that cannot be read is
    // reported on the error stream.
    void add_leaves(odl::model::Drawable& drawable, const odl::data::Model& entry) const;
    const odl::data::SpriteKindTable& sprite_kinds() const { return sprites_; }
    // The image of a file of the game's sprites. Throws when it cannot be read.
    odl::formats::Image sprite(std::string_view file) const;
    // The first model of the table with leaves that is made of `files()[index]`.
    const odl::data::Model* leafy_model_of(std::size_t index) const;

    // The files whose animations may go with a model, besides its own.
    struct Animations {
        struct Entry {
            std::filesystem::path file;
            // What the game plays it by on a creature's body.
            std::optional<std::uint8_t> number;
        };
        std::vector<Entry> entries;
        // The game's table of models lists them, and a new object of the model plays the first.
        // Otherwise they are the viewer's guess: the files named like a `_basemodel` file.
        bool listed = false;
    };
    // For a model that no body is made of.
    Animations animations_of(std::size_t index) const;
    // A body's animations in the order of their numbers, with those of a way of holding a
    // weapon over them. Those whose file the game does not have are left out.
    Animations animations_of_body(std::size_t body, std::optional<std::uint8_t> style) const;

    // The same bound to `model`, the first of the body's file: those of `numbers` alone, or all without any.
    odl::model::AnimationSet body_animations(std::size_t body, std::optional<std::uint8_t> style,
                                             const odl::model::Model& model,
                                             const std::set<std::uint8_t>& numbers = {}) const;
    // What creatures play for each action.
    const odl::data::ActionTable& actions() const { return actions_; }

    const odl::data::ModelTable& models() const { return table_; }
    // The index in `files` of the file the game opens for a model of its table. Nothing when the
    // game has no such file.
    std::optional<std::size_t> file_of_model(std::size_t number) const;

    // The lights the game gives props of some kinds.
    const odl::data::PropLightTable& prop_lights() const { return prop_lights_; }

    // The models that the Steam release draws as the sky.
    const odl::data::SkyModelTable& sky_models() const { return sky_models_; }
    // What the file of a name of that table holds. Nothing when the game has no such file.
    std::optional<odl::model::Drawable> load_sky_model(std::string_view file) const;

    const odl::data::ItemTable& items() const { return items_; }
    const odl::data::ItemModelTable& item_models() const { return item_models_; }
    // The model of the table of item models that an item lies in the world as. Nothing when the
    // table has none of that number, or the game no file for it.
    std::optional<odl::model::Drawable> load_item_model(std::size_t number) const;

    const odl::data::BodyTable& bodies() const { return bodies_; }
    // A body as the game makes a monster of it: its model, whose animation is the one the game
    // plays by the number 0 on a body in the style it is set up in, which a monster stands in.
    // The model keeps its file's own where the body has no such animation that Granny plays on
    // it. Nothing when the game has no file for the body.
    std::optional<odl::model::Drawable> load_body(std::size_t body) const;
    // The body with a monster's texture swaps applied, which the game reads from the folders
    // the swaps name.
    std::optional<odl::model::Drawable> load_dressed_body(std::size_t body,
                                                          std::span<const odl::data::TextureSwap> swaps) const;
    // The texture swaps that the game's code applies to a body by what a creature wears.
    const odl::data::BodyTextureTable& body_textures() const { return body_textures_; }
    // What the game's code has about what a creature wears.
    const odl::data::AttachmentTable& attachments() const { return attachments_; }
    // The model of an item as a body wears it in place of hair: on a skeleton of its own, which
    // the animation that a monster of the body stands in poses as it poses the body's. Nothing
    // as for `load_item_model`.
    std::optional<odl::model::Drawable> load_worn(std::size_t item_model, std::size_t body) const;
    // The bodies of the game's table that are made of the model of `files()[index]`.
    std::vector<std::size_t> bodies_of(std::size_t index) const;
    // The index in `files` of a body's model. Throws when the game has no file for the body.
    std::size_t file_of_body(std::size_t body) const;

    // The first animation of a file, bound to `model`. Nothing when the file has no animation,
    // or none that Granny plays on the model.
    std::optional<odl::model::Animation> animation(const std::filesystem::path& file,
                                                   const odl::model::Model& model) const;

private:
    // The index in `files_` of the file the game opens for a name of one of its tables.
    std::optional<std::size_t> opened(std::string_view name) const;
    // Reads the game's Granny file of a name as its tables spell it.
    odl::model::AnimationSet::SceneSource scenes() const;
    // Gives `drawable` the animation that a monster of a body stands in, where the game has the
    // file and Granny plays it on the drawable's first model.
    void bind_standing_animation(odl::model::Drawable& drawable, const odl::data::Body& body) const;

    std::filesystem::path game_dir_;
    std::filesystem::path cache_dir_;
    std::filesystem::path sprite_dir_;
    odl::data::SpriteKindTable sprites_;
    odl::data::TextureRules rules_;
    odl::data::ModelTable table_;
    odl::data::BodyTable bodies_;
    odl::data::ActionTable actions_;
    odl::data::ItemTable items_;
    odl::data::ItemModelTable item_models_;
    odl::data::AttachmentTable attachments_;
    odl::data::BodyTextureTable body_textures_;
    odl::data::PropLightTable prop_lights_;
    odl::data::SkyModelTable sky_models_;
    std::vector<std::filesystem::path> files_;
    // By file name in lower case.
    std::unordered_map<std::string, std::size_t> places_;
};

std::string describe(const odl::model::Drawable& drawable);
