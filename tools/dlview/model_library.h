#pragma once

#include "odl/data/texture_rules.h"
#include "odl/model/drawable.h"

#include <cstddef>
#include <filesystem>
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

private:
    std::filesystem::path cache_dir_;
    odl::data::TextureRules rules_;
    std::vector<std::filesystem::path> files_;
};

std::string describe(const odl::model::Drawable& drawable);
