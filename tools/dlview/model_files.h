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

// The game's Granny model files, for browsing, with what the game's tables say about each.
class ModelFiles {
public:
    // All three have to outlive it.
    ModelFiles(const odl::assets::Install& install, const odl::assets::Tables& tables,
               const odl::assets::ModelLibrary& library);

    // Sorted by name.
    const std::vector<std::filesystem::path>& files() const { return files_; }
    // The index in `files` of a file given by its name, with or without `.gr2`. Throws when there is none.
    std::size_t find(std::string_view name) const;
    // Loads `files()[index]`, with the leaves of the first model in the tables that uses this file and has leaves.
    odl::model::Drawable load(std::size_t index) const;

    // Animation files that may apply to a model, besides the animation in the model's own file.
    struct Animations {
        struct Entry {
            std::filesystem::path file;
            // The animation number on a creature's body.
            std::optional<std::uint8_t> number;
        };
        std::vector<Entry> entries;
        // True: the game's tables list these files, and a new object of the model plays the first. False: the viewer
        // guessed them from the name of a `_basemodel` file.
        bool listed = false;
    };
    // For a model that no body type uses.
    Animations animations_of(std::size_t index) const;
    // A body type's animations in number order. Those of the weapon stance `style`, if given, override them. Animations
    // whose file is missing are left out.
    Animations animations_of_body(std::size_t body_type, std::optional<std::uint8_t> style) const;

    // The body types in the game's body table that use the model of `files()[index]`.
    std::vector<std::size_t> body_types_of(std::size_t index) const;
    // The index in `files` of a body type's model. Throws when the game has no file for the body type.
    std::size_t file_of_body(std::size_t body_type) const;

private:
    bool is_made_of(const odl::data::Model& entry, std::size_t index) const;

    const odl::assets::Tables* tables_;
    const odl::assets::ModelLibrary* library_;
    std::vector<std::filesystem::path> files_;
};

std::string describe(const odl::model::Drawable& drawable);
