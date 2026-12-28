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

// What the game's code has about what a creature wears and holds, by the creature's body: the
// bones an item is attached to, the models that take the place of an item's own, and which
// bodies are drawn mirrored. The importer takes it from the game executable.
struct AttachmentTable {
    static constexpr std::string_view file_name = "attachments.odl";
    static constexpr std::size_t max_sockets = 64;
    static constexpr std::size_t max_bodies = 1024;
    static constexpr std::size_t max_replacements = 1024;
    static constexpr std::size_t max_socket_name = 63;
    // What a helm leaves of the hair: a number that the helm's item holds, below this.
    static constexpr std::size_t helm_kinds = 6;
    // The peoples that a row of the game's tables of a member's models has room for.
    static constexpr std::size_t peoples = 16;

    // By the kind of helm.
    using Hair = std::array<std::uint16_t, helm_kinds>;

    struct BodyRules {
        // Every creature of the body whose number is odd is drawn mirrored.
        bool mirrored_when_odd = true;
        // Sockets, by their numbers. The code has none for the shield of some bodies.
        std::optional<std::uint8_t> shield;
        std::uint8_t left_shoulder = 0;
        std::uint8_t right_shoulder = 0;
        // The item that is the hair of a creature which has not picked its hair, by the kind of
        // the helm it wears: 0 for none. The first is for a bare head.
        Hair hair{};

        bool operator==(const BodyRules&) const = default;
    };

    // The hair of a body whose creature picked its looks, where any look gives it other hair
    // than a creature has that picked none.
    struct PickedHair {
        std::int32_t body = 0;
        // By `Look::number`.
        std::array<Hair, Look::count> of_a_look{};

        bool operator==(const PickedHair&) const = default;
    };

    // The model a creature of a body shows in place of the one that an item names.
    struct Replacement {
        std::int32_t body = 0;
        std::int32_t model = 0;
        std::int32_t shown_as = 0;

        bool operator==(const Replacement&) const = default;
    };

    // The models of the two sides of a pair of shoulder pieces, in place of the one model that
    // the item names.
    struct ShoulderPair {
        std::int32_t body = 0;
        std::int32_t model = 0;
        std::int32_t right = 0;
        std::int32_t left = 0;

        bool operator==(const ShoulderPair&) const = default;
    };

    // The models that a member of the party shows in place of the one that an item names, by its
    // people and by whether it is a woman.
    struct MembersModel {
        std::int32_t model = 0;
        std::array<std::array<std::int32_t, 2>, peoples> shown_as{};

        bool operator==(const MembersModel&) const = default;
    };

    SourceId source;
    // The name of the bone that each socket is, by the socket's number.
    std::vector<std::string> sockets;
    // By the number of the body.
    std::vector<BodyRules> bodies;
    // What the code has for a body past those.
    BodyRules other_bodies;
    std::vector<Replacement> replacements;
    std::vector<ShoulderPair> shoulder_pairs;
    std::vector<PickedHair> picked_hair;
    // Of a helm, and of the right and the left piece of a pair of shoulder pieces.
    std::vector<MembersModel> members_helms;
    std::vector<MembersModel> members_right_shoulders;
    std::vector<MembersModel> members_left_shoulders;

    const BodyRules& rules(std::int32_t body) const;
    // The item that is the hair of a member of the party, by the kind of its helm: 0 for none.
    const Hair& hair(std::int32_t body, Look look) const;
    // The model itself where the code has none in its place. The first that fits counts.
    std::int32_t shown_as(std::int32_t body, std::int32_t model) const;
    const ShoulderPair* shoulder_pair(std::int32_t body, std::int32_t model) const;
    // The model itself where `models` has none in its place. The first that fits counts.
    static std::int32_t shown_on_a_member(std::span<const MembersModel> models, std::int32_t model,
                                          std::size_t people, bool woman);

    static bool valid_socket(std::string_view name);
    static AttachmentTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
