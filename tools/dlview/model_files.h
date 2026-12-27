#pragma once

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/data/model_table.h"
#include "engine/model/drawable.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The Granny files of a game's models, to show one after another, and what the game's tables have
// about each.
class ModelFiles {
public:
    // All three have to outlive it.
    ModelFiles(const odl::assets::Install& install, const odl::assets::Tables& tables,
               const odl::assets::ModelLibrary& library);

    // Sorted by name.
    const std::vector<std::filesystem::path>& files() const { return files_; }
    // The index in `files` of a file given by its name, with or without `.gr2`. Throws when there is none.
    std::size_t find(std::string_view name) const;
    // What `files()[index]` holds, with the leaves of the first model of the tables that is made of it.
    odl::model::Drawable load(std::size_t index) const;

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

    // The bodies of the game's table that are made of the model of `files()[index]`.
    std::vector<std::size_t> bodies_of(std::size_t index) const;
    // The index in `files` of a body's model. Throws when the game has no file for the body.
    std::size_t file_of_body(std::size_t body) const;

private:
    bool is_made_of(const odl::data::Model& entry, std::size_t index) const;

    const odl::assets::Tables* tables_;
    const odl::assets::ModelLibrary* library_;
    std::vector<std::filesystem::path> files_;
};

std::string describe(const odl::model::Drawable& drawable);
