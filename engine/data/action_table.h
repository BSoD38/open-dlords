#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

// The animations for each creature action (a step, an attack, a death), indexed by action number. The importer takes
// them from the game executable.
struct ActionTable {
    static constexpr std::string_view file_name = "actions.odl";
    static constexpr std::size_t max_actions = 256;

    enum class PlaybackMode : std::uint8_t {
        // The whole body, looping until something else is played.
        Loop,
        // The whole body, once, and then the `next` animation, looping.
        Once,
        // Plays once, layered over the current animation, on the bones that it has curves for.
        Overlay,
        // Like `Overlay`, but loops until something ends it.
        OverlayLoop,
    };

    struct Play {
        PlaybackMode mode = PlaybackMode::Loop;
        // Empty for the creature's stance animation.
        std::optional<std::uint8_t> animation;
        // The animation for a mirrored creature. The same as `animation` for most actions.
        std::optional<std::uint8_t> mirrored;
        // Follows `Once`. Empty for the creature's stance animation.
        std::optional<std::uint8_t> next;
        // Blend-in times in seconds, for the animation and for `next`.
        float ease = 0;
        float next_ease = 0;

        bool operator==(const Play&) const = default;
    };
    // The game picks one at random.
    using Plays = std::vector<Play>;

    struct Action {
        // Used instead for these body types.
        struct Exception {
            std::vector<std::uint16_t> body_types;
            Plays plays;

            bool operator==(const Exception&) const = default;
        };

        // Empty for a number that is not a creature action.
        Plays plays;
        std::vector<Exception> exceptions;

        bool operator==(const Action&) const = default;
    };

    SourceId source;
    std::vector<Action> actions;

    // Empty for a number that is not a creature action.
    const Plays& plays(std::size_t action, std::size_t body_type) const;

    static ActionTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
