#pragma once

#include "engine/data/action_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/npc_pak.h"
#include "engine/level/acting_creature.h"
#include "engine/level/character_script.h"
#include "engine/level/creatures.h"
#include "engine/level/walking.h"
#include "engine/model/playback.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <set>

// What the game has on what its creatures do by themselves.
struct CreatureTables {
    const odl::formats::RecordTable& monsters;
    // None for a game without the file.
    const std::optional<odl::formats::NpcPak>& scripts;
    const odl::data::ActionTable& actions;
};

// Whether a creature does more than stand in the pose of its body's model.
bool acts(const odl::level::Creature& creature);

// Reads the script of a creature that has one, and adds the animations it may play to `played`.
std::optional<odl::level::CharacterScript> script_of(const odl::level::Creature& creature,
                                                     const CreatureTables& tables, std::set<std::uint8_t>& played);

// A creature that acts, and what it plays.
struct Actor {
    odl::level::Creature creature;
    // None for one that keeps to its first action.
    std::optional<odl::level::ActingCreature> life;
    // The action that it does or did last.
    std::size_t action = 0;
    odl::model::Playback playback;
    // While it plays the same it is in its model's pose, as those that only stand are.
    odl::model::Playback as_made;

    // `radius` is that of its bounding sphere, in world units.
    Actor(const odl::level::Creature& creature, const CreatureTables& tables, float radius,
          std::optional<odl::level::CharacterScript> script);

    // Has it play its action by the animations of its model.
    void start(const odl::model::AnimationSet& animations, const odl::data::ActionTable& actions, double now);
    // Has it go on for the last `seconds` before `now`, in the level of that number or in
    // `odl::level::the_open`. False when it is still where it was.
    bool update(float seconds, double now, const odl::level::Paths& paths, std::int32_t level,
                const odl::model::AnimationSet& animations, const odl::data::ActionTable& actions,
                std::minstd_rand& random);
};
