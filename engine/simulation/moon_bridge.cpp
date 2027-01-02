#include "engine/simulation/collision.h"
#include "engine/simulation/simulation.h"

#include <algorithm>

// The prop of a Moon Bridge (docs/systems/moon-bridge.md).
namespace odl::simulation {

using formats::Vec3;

// 1.5C `00443640` and `004ad0b0`, Steam `00453920` and `004c7110`.
bool Simulation::use_moon_bridge(std::uint32_t object) {
    constexpr std::int32_t moonstone = 118;
    constexpr float reach = 3584.0F;
    const auto* prop = standing_prop(id_of(object));
    const auto* character = player_character();
    if (prop == nullptr || (prop->flags & formats::PropRecord::MoonBridge) == 0 || character == nullptr ||
        scene_rules_ == nullptr) {
        return false;
    }
    if (!character->carries(moonstone)) {
        notices_.push_back({.kind = Notice::Kind::KeyMissing, .item = {.item = moonstone}});
        return true;
    }
    const auto& bridges = scene_rules_->moon_bridges;
    const auto found = std::ranges::find_if(bridges, [&](const data::MoonBridge& bridge) {
        return bridge.segment == segment_ && bridge.prop == id_of(object);
    });
    if (found != bridges.end() && length(prop->position - player_->movement.feet()) <= reach) {
        moon_bridge_ = static_cast<std::size_t>(found - bridges.begin());
    }
    return true;
}

// 1.5C `004ea740`, Steam `0050c740`. The game takes the place as the table has it, without the origin of the level, so
// in a level the effect and its sounds are too far away to be seen or heard.
std::optional<Vec3> Simulation::launch_moon_bridge_effect(std::size_t bridge) {
    constexpr std::uint8_t effect = 121;
    constexpr std::int32_t sound = 63;
    constexpr float ground_reach = 4096.0F;
    constexpr float above_ground = 512.0F;
    constexpr float rise = 1024.0F;
    if (level_ != overworld_level || !player_ || scene_rules_ == nullptr) {
        return std::nullopt;
    }
    auto from = scene_rules_->moon_bridges.at(bridge).arrival;
    // shortcut: the ground is looked for from the height of the player and may be the top of the prop, where the game
    // sets the place down from far below; take the terrain alone if the effect turns out too high.
    from.y = player_->movement.feet().y;
    const auto ground = floor_near(paths_, from, ground_reach, ground_reach);
    from.y = (ground ? ground->height : from.y) + above_ground;
    const Vec3 to{from.x, from.y + rise, from.z};
    pending_effects_.push_back({effect, from, to});
    start_sound(sound, to);
    return to;
}

} // namespace odl::simulation
