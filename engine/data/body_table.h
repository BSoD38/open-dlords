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

// What a creature or a character is drawn as: a model and the animations the game plays on
// it by number. The model's animations are in the order of their numbers.
struct Body {
    Model model;
    // The way of holding a weapon that the game sets the body up in.
    std::optional<std::uint8_t> style;
    // Which of the table's sets holds its animations for each style.
    std::uint8_t style_set = 0;

    bool operator==(const Body&) const = default;
};

// The bodies by the number that a monster's record or a character names, which the importer
// takes from the game executable.
struct BodyTable {
    static constexpr std::string_view file_name = "bodies.odl";
    static constexpr std::size_t max_bodies = 1024;
    static constexpr std::size_t max_style_sets = 255;
    static constexpr std::size_t style_count = 7;

    // For each way of holding a weapon, the animations it puts in place of whatever has
    // their numbers, in the order of the numbers.
    using StyleSet = std::array<std::vector<Model::Animation>, style_count>;

    SourceId source;
    std::vector<Body> bodies;
    std::vector<StyleSet> style_sets;

    // Body 0 for a number past the end, as the game has it.
    const Body& body(std::size_t number) const;
    // A body's animations with those of a style over them, in the order of their numbers.
    std::vector<Model::Animation> animations(const Body& body, std::optional<std::uint8_t> style) const;

    static BodyTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
