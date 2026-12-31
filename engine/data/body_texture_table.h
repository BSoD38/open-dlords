#pragma once

#include "engine/data/look.h"
#include "engine/data/source_id.h"

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// A texture that the game substitutes for a texture of a body.
struct TextureSwap {
    // Applies to textures whose names start with this, case-insensitively.
    std::string original;
    // The substitute's folder inside the game folder, with a trailing slash, and its file name without the extension.
    std::string folder;
    std::string substitute;

    auto operator<=>(const TextureSwap&) const = default;
};

// The texture swaps that the game code applies to each body type, depending on what the creature wears. The importer
// takes them from the game executable.
struct BodyTextureTable {
    static constexpr std::string_view file_name = "body_textures.odl";
    enum ArmourPart : std::uint8_t { Torso, Legs, Hands, Feet, Waist };
    static constexpr std::size_t armour_parts = 5;
    // An item's `body_variant` names a kind of armour from 1 to this.
    static constexpr std::size_t armour_kinds = 18;
    // The parts that the variants of a body type change.
    enum VariantSlot : std::uint8_t { Head, Chest, Trousers, Boots, Gloves, Belt, Face, Eyes };
    static constexpr std::size_t variant_slots = 8;
    static constexpr std::size_t variants_of_a_slot = 8;
    static constexpr std::size_t max_body_types = 1024;
    static constexpr std::size_t max_armour_sets = 256;
    static constexpr std::size_t max_name = 62;

    // By the kind of armour, from 1, and the part.
    using ArmourSet = std::array<std::array<TextureSwap, armour_parts>, armour_kinds>;

    struct Variants {
        struct Slot {
            std::string original;
            // From variant 1. Empty for a variant without a substitute.
            std::array<std::string, variants_of_a_slot> substitutes;

            bool operator==(const Slot&) const = default;
        };

        std::int32_t body_type = 0;
        std::array<Slot, variant_slots> slots;

        bool operator==(const Variants&) const = default;
    };

    // The textures of a body type that a player character can have (1.5C `004825a0`).
    struct PlayerBody {
        std::int32_t body_type = 0;
        // Indexed by skin, armour kind and part. Kind 0 is a part without armour.
        std::array<std::array<std::array<TextureSwap, armour_parts>, armour_kinds + 1>, Look::skins> armour;
        // The swaps for the head, and for the other parts of the body that depend on the skin, indexed by skin and
        // hair colour (1.5C `00481390`).
        std::array<std::array<std::vector<TextureSwap>, Look::hair_colours>, Look::skins> head;

        bool operator==(const PlayerBody&) const = default;
    };
    static constexpr std::size_t max_head_swaps = 16;

    SourceId source;
    std::vector<ArmourSet> armour_sets;
    std::vector<std::uint16_t> armour_set_of;
    // The armour set of body types past the end of `armour_set_of`.
    std::uint16_t armour_set_of_other_body_types = 0;
    // The folder of the variant substitutes of all body types.
    std::string variant_folder;
    std::vector<Variants> variants;
    std::vector<PlayerBody> player_bodies;

    // Null for a body type that no player character has.
    const PlayerBody* player_body(std::int32_t body_type) const;
    // Null for an armour kind that the table does not have, or one without a substitute.
    const TextureSwap* armour(std::int32_t body_type, std::size_t kind, ArmourPart part) const;
    // Empty for a body type without variants, or for a variant without a substitute.
    std::optional<TextureSwap> variant(std::int32_t body_type, VariantSlot slot, std::size_t variant) const;

    // A file name without folders, or an empty string.
    static bool valid_name(std::string_view name);
    static bool valid_folder(std::string_view folder);
    static BodyTextureTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
