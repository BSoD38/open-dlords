#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// A billboard sprite, which the game draws vertical and facing the camera: the ground cover
// of the overworld, and trees.
struct SpriteKind {
    // A file of the game's sprites folder, in the letter case of the executable.
    std::string file;
    // Width in world units of a sprite of scale 1. The image's aspect ratio gives the height.
    float size = 0;
    // How much of the wind's sway the top of the sprite takes.
    float sway = 0;

    bool operator==(const SpriteKind&) const = default;
};

// The sprite kinds by number, which the importer takes from the game executable.
struct SpriteKindTable {
    static constexpr std::string_view file_name = "sprites.odl";
    static constexpr std::size_t max_kinds = 4096;
    static constexpr std::size_t max_file_length = 79;

    SourceId source;
    std::vector<SpriteKind> kinds;

    const SpriteKind& kind(std::size_t number) const;

    static bool valid_kind(const SpriteKind& kind);
    static SpriteKindTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
