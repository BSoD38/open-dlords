#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

// The animation that the game plays for each action it asks a creature for, a step, a blow or a
// death, by the action's number. The importer takes it from the game executable.
struct ActionTable {
    static constexpr std::string_view file_name = "actions.odl";
    static constexpr std::size_t max_actions = 256;

    enum class Way : std::uint8_t {
        // The whole body, looping until something else is played.
        Loop,
        // The whole body, once, and then the animation that follows, looping.
        Once,
        // Once over the animation the body is in, on the bones that it has curves for.
        Over,
        // The same, looping until something ends it.
        Held,
    };

    struct Play {
        Way way = Way::Loop;
        // Nothing for the animation that the creature stands in.
        std::optional<std::uint8_t> animation;
        // What a mirrored creature plays instead, the same for most actions.
        std::optional<std::uint8_t> mirrored;
        // After `Once`: nothing for the animation that the creature stands in.
        std::optional<std::uint8_t> next;
        // The seconds over which the animation is eased in, and the one after it.
        float ease = 0;
        float next_ease = 0;

        bool operator==(const Play&) const = default;
    };
    // The game picks one of them at random.
    using Plays = std::vector<Play>;

    struct Action {
        // What bodies of these numbers play instead.
        struct Exception {
            std::vector<std::uint16_t> bodies;
            Plays plays;

            bool operator==(const Exception&) const = default;
        };

        // Empty for a number that is no action of a creature.
        Plays plays;
        std::vector<Exception> exceptions;

        bool operator==(const Action&) const = default;
    };

    SourceId source;
    std::vector<Action> actions;

    // Empty for a number that is no action of a creature.
    const Plays& plays(std::size_t action, std::size_t body) const;

    static ActionTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
