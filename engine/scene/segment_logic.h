#pragma once

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/scene_logic.h"
#include "engine/assets/tables.h"
#include "engine/data/segment_state.h"
#include "engine/effects/effect_lives.h"
#include "engine/level/creatures.h"
#include "engine/model/animation.h"
#include "engine/model/playback.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/party_member.h"
#include "engine/simulation/scene_events.h"
#include "engine/simulation/simulation.h"
#include "engine/simulation/world_flags.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>

namespace odl::scene {

// What has happened in a segment, and what makes things happen there.
class SegmentLogic {
public:
    // Nothing ever happens in a level that belongs to no segment. With `flags`, which have to outlive this object, it
    // uses what has happened in the world so far instead of flags of its own. With `state` it resumes from it.
    SegmentLogic(const assets::Install& install, std::optional<std::size_t> segment,
                 simulation::WorldFlags* flags = nullptr, const data::SegmentState* state = nullptr);
    // The events refer to the other members.
    SegmentLogic(const SegmentLogic&) = delete;
    SegmentLogic& operator=(const SegmentLogic&) = delete;

    simulation::WorldFlags& flags() { return *flags_; }
    // Null when there are no events.
    simulation::SceneEvents* events() { return events_ ? &*events_ : nullptr; }
    const simulation::SceneEvents* events() const { return events_ ? &*events_ : nullptr; }

private:
    simulation::WorldFlags own_flags_;
    simulation::WorldFlags* flags_;
    std::optional<assets::SceneLogic> logic_;
    std::optional<simulation::SceneEvents> events_;
};

// Returns an obstacle that stops at the first hit of `obstacle` or of the props among `obstacles`, which have to
// outlive it.
effects::Obstacle nearest_of(effects::Obstacle obstacle, const simulation::Obstacles& obstacles);

// The acting creatures, as the game's files define them. All arguments have to outlive this object.
class Cast {
public:
    Cast(const assets::Install& install, const assets::Tables& tables, const assets::ModelLibrary& models)
        : install_(&install), tables_(&tables), models_(&models) {}

    // Returns the actor index of an acting creature in the simulation.
    std::optional<std::size_t> add(simulation::Simulation& simulation, const level::Creature& creature);
    void add(const simulation::PartyMember& member);
    // The animations played by the added creatures and members with this body, bound to a model on the body's
    // skeleton.
    model::AnimationSet animations(std::size_t body, const model::Model& model) const;

private:
    const assets::Install* install_;
    const assets::Tables* tables_;
    const assets::ModelLibrary* models_;
    // Keyed by body.
    std::map<std::size_t, std::set<std::uint8_t>> played_;
    // How the party member with each body holds its weapon, which the body table does not say for these bodies.
    std::map<std::size_t, std::uint8_t> styles_;
};

} // namespace odl::scene
