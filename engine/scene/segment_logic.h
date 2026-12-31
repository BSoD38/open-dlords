#pragma once

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/scene_logic.h"
#include "engine/assets/tables.h"
#include "engine/data/segment_state.h"
#include "engine/effects/active_effects.h"
#include "engine/level/creatures.h"
#include "engine/model/animation.h"
#include "engine/model/playback.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/player_character.h"
#include "engine/simulation/scene_events.h"
#include "engine/simulation/simulation.h"
#include "engine/simulation/world_flags.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace odl::scene {

// What has happened in a segment, and what makes things happen there.
class SegmentLogic {
public:
    // Nothing ever happens in a level that belongs to no segment. With `flags`, which have to outlive this object, it
    // uses what has happened in the world so far instead of flags of its own. With `state` it resumes from it.
    SegmentLogic(const assets::Install& install, std::optional<std::size_t> segment,
                 simulation::WorldFlags* flags = nullptr, const data::SegmentState* state = nullptr);
    // The events refer to the other players.
    SegmentLogic(const SegmentLogic&) = delete;
    SegmentLogic& operator=(const SegmentLogic&) = delete;

    simulation::WorldFlags& flags() { return *flags_; }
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

// What a creature that appears in mid-play still lacks to be drawn. The scene says what it wants, and `Cast::bring`
// loads it on another thread, so that play does not pause.
struct SpawnedCreatureModels {
    // A model that the creature's animations pose: its body, or something that it wears.
    struct Animated {
        // Whether to load the drawable. Without that, `model` is the first model of the drawable that the scene has.
        bool wanted = false;
        std::optional<model::Model> model;
        // The animations to bind, by their numbers.
        std::set<std::uint8_t> numbers;

        std::optional<model::Drawable> drawable;
        model::AnimationSet animations;
    };

    std::size_t body_type = 0;
    Animated body;
    // What it wears with a skeleton of its own, and what it holds, by the numbers of the item models.
    std::map<std::size_t, Animated> worn;
    std::map<std::size_t, std::optional<model::Drawable>> held;
    // Set to load its body with these textures.
    std::optional<std::vector<data::TextureSwap>> swaps;
    std::optional<model::Drawable> dressed;

    bool empty() const {
        return !body.wanted && body.numbers.empty() && worn.empty() && held.empty() && !swaps;
    }
};

// The acting creatures, as the game's files define them. All arguments have to outlive this object.
class Cast {
public:
    Cast(const assets::Install& install, const assets::Tables& tables, const assets::ModelLibrary& models)
        : install_(&install), tables_(&tables), models_(&models) {}

    // Returns the actor index of an acting creature in the simulation.
    std::optional<std::size_t> add(simulation::Simulation& simulation, const level::Creature& creature);
    void add(const simulation::PlayerCharacter& player);
    // The animations played by the added creatures and players of this body type, bound to a model on the body type's
    // skeleton.
    model::AnimationSet animations(std::size_t body_type, const model::Model& model) const;
    // The numbers of the animations that the added creatures of this body type play.
    std::set<std::uint8_t> played(std::size_t body_type) const;
    // Those of them that `set` lacks. Each is returned once for a set, which has to stay where it is.
    std::set<std::uint8_t> missing_from(const model::AnimationSet& set, std::size_t body_type);
    // Loads what is wanted. Safe to call on another thread, for a copy of the cast.
    SpawnedCreatureModels bring(SpawnedCreatureModels wanted) const;

private:
    model::AnimationSet bound(std::size_t body_type, const model::Model& model,
                              const std::set<std::uint8_t>& numbers) const;

    const assets::Install* install_;
    const assets::Tables* tables_;
    const assets::ModelLibrary* models_;
    // Keyed by body type.
    std::map<std::size_t, std::set<std::uint8_t>> played_;
    // The weapon stance of the player character of each body type, which the body table does not say for these body
    // types.
    std::map<std::size_t, std::uint8_t> styles_;
    // The numbers that `missing_from` has returned, by the set.
    std::map<const model::AnimationSet*, std::set<std::uint8_t>> completed_;
};

} // namespace odl::scene
