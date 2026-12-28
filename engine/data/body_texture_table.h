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
    // The textures whose names start with this, case-insensitively.
    std::string original;
    // The folder of the substitute in the game's, with the slash it ends in, and the name of
    // its file without the extension.
    std::string folder;
    std::string substitute;

    auto operator<=>(const TextureSwap&) const = default;
};

// The texture swaps that the game's code applies to a body, by what a creature of the body
// wears. The importer takes them from the game executable.
struct BodyTextureTable {
    static constexpr std::string_view file_name = "body_textures.odl";
    // What a piece of armour covers.
    enum ArmourPart : std::uint8_t { Torso, Legs, Hands, Feet, Waist };
    static constexpr std::size_t armour_parts = 5;
    // An item's `body_variant` names a kind of armour from 1 to this.
    static constexpr std::size_t armour_kinds = 18;
    // What a body with variants of its own shows them on.
    enum VariantSlot : std::uint8_t { Head, Chest, Trousers, Boots, Gloves, Belt, Face, Eyes };
    static constexpr std::size_t variant_slots = 8;
    static constexpr std::size_t variants_of_a_slot = 8;
    static constexpr std::size_t max_bodies = 1024;
    static constexpr std::size_t max_armour_sets = 256;
    static constexpr std::size_t max_name = 62;

    // By the kind of armour, from 1, and the part.
    using ArmourSet = std::array<std::array<TextureSwap, armour_parts>, armour_kinds>;

    struct Variants {
        struct Slot {
            std::string original;
            // From variant 1. A variant without a substitute has no name.
            std::array<std::string, variants_of_a_slot> substitutes;

            bool operator==(const Slot&) const = default;
        };

        std::int32_t body = 0;
        std::array<Slot, variant_slots> slots;

        bool operator==(const Variants&) const = default;
    };

    // The textures of a body that a member of the party can have (1.5C `004825a0`).
    struct Member {
        std::int32_t body = 0;
        // By the skin, the kind of armour and the part. Kind 0 is a part that wears nothing.
        std::array<std::array<std::array<TextureSwap, armour_parts>, armour_kinds + 1>, Look::skins> armour;
        // What the head shows by the skin and the colour of the hair, with what else of the
        // body goes by the skin (1.5C `00481390`).
        std::array<std::array<std::vector<TextureSwap>, Look::hair_colours>, Look::skins> head;

        bool operator==(const Member&) const = default;
    };
    static constexpr std::size_t max_head_swaps = 16;

    SourceId source;
    std::vector<ArmourSet> armour_sets;
    // Which of them a body has, by the number of the body.
    std::vector<std::uint16_t> armour_set_of;
    // That of a body past those.
    std::uint16_t armour_set_of_other_bodies = 0;
    // The folder of the substitutes of every body's variants.
    std::string variant_folder;
    std::vector<Variants> variants;
    std::vector<Member> members;

    // Nothing for a body that no member of the party has.
    const Member* member(std::int32_t body) const;
    // Nothing for a kind of armour that the table does not have, or one without a substitute.
    const TextureSwap* armour(std::int32_t body, std::size_t kind, ArmourPart part) const;
    // Nothing for a body without variants, or for a variant that has no substitute.
    std::optional<TextureSwap> variant(std::int32_t body, VariantSlot slot, std::size_t variant) const;

    // The name of a file without its folders, or no name at all.
    static bool valid_name(std::string_view name);
    static bool valid_folder(std::string_view folder);
    static BodyTextureTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
