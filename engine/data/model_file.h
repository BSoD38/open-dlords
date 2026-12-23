#pragma once

#include "engine/data/imported_file.h"
#include "engine/data/model_table.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace odl::data {

enum ModelFlag : std::uint8_t {
    HasLeaves = 1,
    HasSecondLeaves = 2,
};

inline void append_animations(std::vector<std::byte>& file, const std::vector<Model::Animation>& animations) {
    append(file, animations.size(), 1);
    for (const auto& animation : animations) {
        append(file, animation.number, 1);
        append_text(file, animation.file);
    }
}

inline std::vector<Model::Animation> read_animations(formats::ByteReader& reader) {
    std::vector<Model::Animation> animations(reader.read<std::uint8_t>());
    for (auto& animation : animations) {
        animation.number = reader.read<std::uint8_t>();
        animation.file = read_text(reader);
    }
    return animations;
}

inline void append_model(std::vector<std::byte>& file, const Model& model) {
    append_text(file, model.file);
    append(file, std::bit_cast<std::uint32_t>(model.scale), 4);
    append(file, (model.leaves ? HasLeaves : 0) | (model.second_leaves ? HasSecondLeaves : 0), 1);
    if (model.leaves) {
        append(file, *model.leaves, 2);
    }
    if (model.second_leaves) {
        append(file, *model.second_leaves, 2);
    }
    append_animations(file, model.animations);
}

inline Model read_model(formats::ByteReader& reader, const std::string& what) {
    Model model;
    model.file = read_text(reader);
    model.scale = reader.read<float>();
    const auto flags = reader.read<std::uint8_t>();
    if ((flags & ~(HasLeaves | HasSecondLeaves)) != 0) {
        throw formats::FormatError(what + ": a model of a kind the reader does not know");
    }
    if ((flags & HasLeaves) != 0) {
        model.leaves = reader.read<std::uint16_t>();
    }
    if ((flags & HasSecondLeaves) != 0) {
        model.second_leaves = reader.read<std::uint16_t>();
    }
    model.animations = read_animations(reader);
    return model;
}

} // namespace odl::data
