#pragma once

#include "engine/data/look.h"
#include "engine/data/source_id.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// Data from the game code on what creatures wear and hold, per body type: the bones that items are attached to, the
// models that replace an item's own model, and which body types are drawn mirrored. The importer takes it from the
// game executable.
struct AttachmentTable {
    static constexpr std::string_view file_name = "attachments.odl";
    static constexpr std::size_t max_sockets = 64;
    static constexpr std::size_t max_body_types = 1024;
    static constexpr std::size_t max_replacements = 1024;
    static constexpr std::size_t max_socket_name = 63;
    // How a helm affects the hair: a value below this, held by the helm's item.
    static constexpr std::size_t helm_kinds = 6;
    // The number of races that a row of the game's tables of player models has room for.
    static constexpr std::size_t peoples = 16;

    // Indexed by helm kind.
    using Hair = std::array<std::uint16_t, helm_kinds>;

    struct BodyTypeRules {
        // Creatures of this body type with an odd number are drawn mirrored.
        bool is_odd_mirrored = true;
        // Socket numbers. The code has no shield socket for some body types.
        std::optional<std::uint8_t> shield;
        std::uint8_t left_shoulder = 0;
        std::uint8_t right_shoulder = 0;
        // The hair item of a creature that has not picked its hair, by the kind of helm it wears; 0 for none. The
        // first is for a bare head.
        Hair hair{};

        bool operator==(const BodyTypeRules&) const = default;
    };

    // The hair items of a body type whose creature picked its looks. Only for body types where some look changes the
    // hair from that of a creature which picked none.
    struct PickedHair {
        std::int32_t body_type = 0;
        // Indexed by `Look::number`.
        std::array<Hair, Look::count> hair_by_look{};

        bool operator==(const PickedHair&) const = default;
    };

    // A creature of this body type shows the model `shown_model` in place of an item's `model`.
    struct Replacement {
        std::int32_t body_type = 0;
        std::int32_t model = 0;
        std::int32_t shown_model = 0;

        bool operator==(const Replacement&) const = default;
    };

    // Separate right and left models that replace the one model of an item that is a pair of shoulder pieces.
    struct ShoulderPair {
        std::int32_t body_type = 0;
        std::int32_t model = 0;
        std::int32_t right = 0;
        std::int32_t left = 0;

        bool operator==(const ShoulderPair&) const = default;
    };

    // The models that a player character shows in place of an item's model, by race and by whether the player is
    // female.
    struct PlayerItemModel {
        std::int32_t model = 0;
        std::array<std::array<std::int32_t, 2>, peoples> shown_model{};

        bool operator==(const PlayerItemModel&) const = default;
    };

    SourceId source;
    // The bone name of each socket, indexed by socket number.
    std::vector<std::string> sockets;
    // Indexed by body type.
    std::vector<BodyTypeRules> body_types;
    // The rules for body types past the end of `body_types`.
    BodyTypeRules other_body_types;
    std::vector<Replacement> replacements;
    std::vector<ShoulderPair> shoulder_pairs;
    std::vector<PickedHair> picked_hair;
    // For helms, and for the right and left shoulder pieces of a pair.
    std::vector<PlayerItemModel> player_helms;
    std::vector<PlayerItemModel> player_right_shoulders;
    std::vector<PlayerItemModel> player_left_shoulders;

    const BodyTypeRules& rules(std::int32_t body_type) const;
    // The hair item of a player character, by the kind of its helm: 0 for none.
    const Hair& hair(std::int32_t body_type, Look look) const;
    // Returns `model` itself if there is no replacement. The first match wins.
    std::int32_t shown_model(std::int32_t body_type, std::int32_t model) const;
    const ShoulderPair* shoulder_pair(std::int32_t body_type, std::int32_t model) const;
    // Returns `model` itself if `models` has no replacement. The first match wins.
    static std::int32_t player_item_model(std::span<const PlayerItemModel> models, std::int32_t model,
                                          std::size_t people, bool is_female);

    static bool valid_socket(std::string_view name);
    static AttachmentTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
