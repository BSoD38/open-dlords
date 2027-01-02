#include "engine/rules/liquid_sounds.h"

#include <utility>

namespace odl::rules {

LiquidSounds::Heard LiquidSounds::advance(const Player& player) {
    Heard heard;
    switch (player.within) {
    case Within::Nothing: break;
    case Within::Water: heard.loop = player.is_in_level ? 49 : 683; break;
    case Within::DeepWater: heard.loop = 684; break;
    case Within::Lava: heard.loop = 685; break;
    }
    const auto was_within = std::exchange(was_within_, player.within);
    if (was_within == Within::DeepWater && player.within == Within::Water) {
        heard.gasp = player.is_female ? 665 : 662;
    }
    if (player.fell_in) {
        heard.splash = 50;
    }
    return heard;
}

} // namespace odl::rules
