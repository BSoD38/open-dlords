#pragma once

#include "engine/data/model_table.h"
#include "engine/data/source_id.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

// What a creature or a character is drawn as: a model and the animations that the game plays on it by number. The
// model's animations are sorted by number.
struct BodyType {
    Model model;
    // The weapon stance that the game initially puts a creature of this body type in.
    std::optional<std::uint8_t> style;
    // Index of the style set in the table that holds this body type's animations for each stance.
    std::uint8_t style_set = 0;

    bool operator==(const BodyType&) const = default;
};

// Body types, indexed by the number in a monster's record or a character. The importer takes them from the game
// executable.
struct BodyTable {
    static constexpr std::string_view file_name = "bodies.odl";
    static constexpr std::size_t max_body_types = 1024;
    static constexpr std::size_t max_style_sets = 255;
    static constexpr std::size_t style_count = 7;

    // For each weapon stance, the animations that override those with the same numbers, sorted by number.
    using StyleSet = std::array<std::vector<Model::Animation>, style_count>;

    SourceId source;
    std::vector<BodyType> body_types;
    std::vector<StyleSet> style_sets;

    // Returns body type 0 for a number past the end, as the game does.
    const BodyType& body_type(std::size_t number) const;
    // The body type's animations, overridden by those of `style`, sorted by number.
    std::vector<Model::Animation> animations(const BodyType& body_type, std::optional<std::uint8_t> style) const;

    static BodyTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
