#pragma once

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/scene_logic.h"
#include "engine/assets/tables.h"
#include "engine/effects/effect_lives.h"
#include "engine/level/creatures.h"
#include "engine/level/obstacles.h"
#include "engine/level/party_member.h"
#include "engine/level/scene_events.h"
#include "engine/level/simulation.h"
#include "engine/level/world_flags.h"
#include "engine/model/animation.h"
#include "engine/model/playback.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>

namespace odl::scene {

// What has happened in a segment, and what makes things happen there.
class SegmentLogic {
public:
    // Nothing ever happens in a level that no segment has.
    SegmentLogic(const assets::Install& install, std::optional<std::size_t> segment);
    // The events read the rest of it.
    SegmentLogic(const SegmentLogic&) = delete;
    SegmentLogic& operator=(const SegmentLogic&) = delete;

    level::WorldFlags& flags() { return flags_; }
    // Null where nothing happens.
    level::SceneEvents* events() { return events_ ? &*events_ : nullptr; }

private:
    level::WorldFlags flags_;
    std::optional<assets::SceneLogic> logic_;
    std::optional<level::SceneEvents> events_;
};

// What is met first of an obstacle and of the props among `obstacles`, which have to outlive it.
effects::Obstacle nearest_of(effects::Obstacle obstacle, const level::Obstacles& obstacles);

// The creatures that act, as the game's files have them. All it is made from has to outlive it.
class Cast {
public:
    Cast(const assets::Install& install, const assets::Tables& tables, const assets::ModelLibrary& models)
        : install_(&install), tables_(&tables), models_(&models) {}

    // Gives the index among the actors of the simulation of one that acts.
    std::optional<std::size_t> add(level::Simulation& simulation, const level::Creature& creature);
    void add(const level::PartyMember& member);
    // What those of a body that were added play, bound to a model on the body's skeleton.
    model::AnimationSet animations(std::size_t body, const model::Model& model) const;

private:
    const assets::Install* install_;
    const assets::Tables* tables_;
    const assets::ModelLibrary* models_;
    // By the body.
    std::map<std::size_t, std::set<std::uint8_t>> played_;
};

} // namespace odl::scene
