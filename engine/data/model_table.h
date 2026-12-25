#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// How much an object takes of the light on it, as docs/systems/model-drawing.md sums it.
struct LightFactors {
    // Of the diffuse light on a face.
    float diffuse = 0;
    float specular = 0;
    float ambient = 0;

    bool operator==(const LightFactors&) const = default;
};

// A model that props are made of: a Granny file, the animation files that go with it and,
// for a tree, the sprites the game draws as its leaves.
struct Model {
    struct Animation {
        // The number the game plays the animation by. 0 stands for the model's own file.
        std::uint8_t number = 0;
        std::string file;

        bool operator==(const Animation&) const = default;
    };

    // As the executable spells it, which is not how the game opens it: see opened_file.
    // Empty for a number without a model.
    std::string file;
    // The scale an object of the model starts with.
    float scale = 1;
    // An object starts in the first one.
    std::vector<Animation> animations;
    // The sprite kind drawn at each bone whose name starts with LeafBase.
    std::optional<std::uint16_t> leaves;
    // The sprite kind drawn at each bone whose name starts with BLeafBase.
    std::optional<std::uint16_t> second_leaves;
    // The game lights a prop by these only if the prop is of one of some kinds. The model of a
    // body has none of its own.
    LightFactors light;

    bool operator==(const Model&) const = default;
};

// The models by number, which the importer takes from the game executable.
struct ModelTable {
    static constexpr std::string_view file_name = "models.odl";
    static constexpr std::size_t max_models = 4096;
    static constexpr std::size_t max_file_length = 79;

    SourceId source;
    std::vector<Model> models;

    const Model& model(std::size_t number) const;

    static bool valid_file(std::string_view name);
    // The name in the folder grn_model that the game opens for a model or an animation: one
    // that does not end in .gr2 gets a 2 for its last character, which turns .grn into .gr2.
    static std::string opened_file(std::string_view name);
    static bool valid_model(const Model& model);
    static ModelTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
