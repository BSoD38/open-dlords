#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// How the game draws the triangles of a model that carry a texture.
struct TextureTraits {
    enum Flag : std::uint8_t {
        Masked = 0x01,   // pixels of little alpha are left out
        Blended = 0x02,  // blended by alpha in a later pass, the farthest first
        TwoSided = 0x04, // seen from behind as well
        Unlit = 0x08,    // at its own brightness, whatever the lights are
        Sorted = 0x10,   // marks the mesh; the game is not known to read the mark
        Foliage = 0x20,  // the game notes it while it draws and does nothing with it
    };

    // A texture coordinate grows by this much a second for each unit of scroll.
    static constexpr float scroll_rate = 0.2F;

    std::uint8_t flags = 0;
    // Only the meshes without bones move their textures.
    int scroll_u = 0;
    int scroll_v = 0;

    bool has(Flag flag) const { return (flags & flag) != 0; }
    // The game keeps the alpha of these textures and drops that of the others.
    bool keeps_alpha() const { return (flags & (Masked | Blended)) != 0; }
    bool operator==(const TextureTraits&) const = default;
};

// The rules by which the game reads a texture's traits from its file name: tags at the
// start of a name, the same in every release, and the names that the executable lists,
// which the importer takes from it.
struct TextureRules {
    struct Named {
        // Without an extension, in the letter case of the executable.
        std::string name;
        // Masked or Blended, TwoSided and Foliage: what the executable gives a listed name.
        std::uint8_t flags = 0;

        bool operator==(const Named&) const = default;
    };

    static constexpr std::string_view file_name = "textures.odl";
    static constexpr std::size_t max_names = 4096;
    static constexpr std::size_t max_name_length = 62;

    SourceId source;
    std::vector<Named> names;

    // `file` is a texture's file name without its folders. Letter case does not count.
    TextureTraits traits_of(std::string_view file) const;

    // Every tag that traits_of looks for at the start of a name.
    static std::span<const std::string_view> tags();
    static bool valid_name(const Named& named);
    static TextureRules parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
