#pragma once

#include "engine/formats/data_tables.h"
#include "engine/level/character_script.h"
#include "engine/level/creatures.h"
#include "engine/level/walking.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <utility>

namespace odl::level {

// The number that the scripts have for the overworld, in place of a level's.
inline constexpr std::int32_t the_open = -1;

// A creature that is awake, and what it does with nobody near: it strolls about by the waypoints
// of its level, or does what its script has it do.
class ActingCreature {
public:
    // `radius` is that of its bounding sphere, in world units.
    ActingCreature(const Creature& creature, const formats::MonsterRecord& kind, float radius,
                   std::optional<CharacterScript> script = std::nullopt);

    // `level` is the number that the scripts have for the level it is in, or `the_open`.
    void update(float seconds, const Paths& paths, std::int32_t level, std::minstd_rand& random);

    formats::Vec3 position() const { return {walk_.position.x, height_, walk_.position.z}; }
    float heading() const { return walk_.heading; }
    const Body& body() const { return walk_.body; }
    // Whether its script has taken it away.
    bool gone() const { return script_ && script_->orders().gone; }
    // The action that it starts with this update, once.
    std::optional<std::size_t> take_action() { return std::exchange(action_, std::nullopt); }

private:
    // Where its script sends it, when that is in this level.
    std::optional<formats::Vec3> destination(const Paths& paths, std::int32_t level) const;
    void choose_way(const Paths& paths, const std::optional<formats::Vec3>& destination, std::minstd_rand& random);

    Walk walk_;
    // Follows that of the floor under it, which has steps.
    float height_ = 0;
    std::optional<CharacterScript> script_;
    // Where it was sent with the last update.
    std::optional<formats::Vec3> sent_to_;
    bool can_run_ = false;
    // The seconds until it looks again for where to go, and until it stands after a walk.
    float until_choice_ = 0;
    float until_standing_ = 0;
    // The action that it goes by, while it does.
    std::optional<std::size_t> gait_;
    std::optional<std::size_t> action_;
};

} // namespace odl::level
