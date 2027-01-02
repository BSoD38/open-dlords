#pragma once

#include <cstdint>
#include <optional>

namespace odl::rules {

// The sounds of a player character in a liquid, by numbers of MONSOUND.DAT (1.5C `00490760`, Steam `004af370`).
class LiquidSounds {
public:
    enum class Within : std::uint8_t { Nothing, Water, DeepWater, Lava };

    struct Player {
        // `DeepWater` when the head is under water.
        Within within = Within::Nothing;
        bool is_in_level = false;
        bool is_female = false;
        // A fall has just ended in a liquid.
        bool fell_in = false;
    };
    struct Heard {
        // Goes on for as long as it is given.
        std::optional<std::int32_t> loop{};
        std::optional<std::int32_t> splash{};
        std::optional<std::int32_t> gasp{};
    };

    // To be called once a frame.
    Heard advance(const Player& player);

private:
    Within was_within_ = Within::Nothing;
};

} // namespace odl::rules
