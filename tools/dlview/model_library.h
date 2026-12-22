#pragma once

#include "odl/data/model_table.h"
#include "odl/data/texture_rules.h"
#include "odl/model/drawable.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class ModelLibrary {
public:
    // `import_dir` holds what the importer took out of the game's executable; it is filled when
    // it does not hold an import of this game.
    ModelLibrary(const std::filesystem::path& game_dir, const std::filesystem::path& import_dir);

    // The Granny files of the game's models, in the order of their names.
    const std::vector<std::filesystem::path>& files() const { return files_; }
    // The place in `files` of a file given by its name, with or without `.gr2`. Throws when there is none.
    std::size_t find(std::string_view name) const;
    odl::model::Drawable load(const std::filesystem::path& file) const;

    // The files whose animations may go with the model of `files()[index]`, besides its own.
    struct Animations {
        std::vector<std::filesystem::path> files;
        // The game's table of models lists them, and a new object of the model plays the first.
        // Otherwise they are the viewer's guess: the files named like a `_basemodel` file.
        bool listed = false;
    };
    Animations animations_of(std::size_t index) const;
    // The first animation of a file as it moves `model`. Nothing when the file has no animation,
    // or none that Granny plays on the model.
    std::optional<odl::model::Animation> animation(const std::filesystem::path& file,
                                                   const odl::model::Model& model) const;

private:
    std::filesystem::path cache_dir_;
    odl::data::TextureRules rules_;
    odl::data::ModelTable table_;
    std::vector<std::filesystem::path> files_;
};

std::string describe(const odl::model::Drawable& drawable);
