#pragma once

#include "engine/data/action_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/npc_pak.h"
#include "engine/level/acting_creature.h"
#include "engine/level/character_script.h"
#include "engine/level/creatures.h"
#include "engine/level/obstacles.h"
#include "engine/level/scene_events.h"
#include "engine/model/playback.h"

#include <algorithm>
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

// Whether a creature is ever more than a body: awake, or to be woken.
bool acts(const odl::level::Creature& creature);

// Reads the script of a creature that has one, and adds the animations it may play to `played`.
std::optional<odl::level::CharacterScript> script_of(const odl::level::Creature& creature,
                                                     const CreatureTables& tables, std::set<std::uint8_t>& played);

// Someone of an ordinary size who stands at `feet`, as a member of the party.
odl::level::Member member_at(const odl::formats::Vec3& feet);

// Has `step` go on for the last `seconds` before `now`, in steps short enough for creatures: it
// is given how long each takes and when it ends.
template <typename Step>
void in_steps(float seconds, double now, const Step& step) {
    constexpr float longest_step = 1.0F / 30.0F;
    for (float left = seconds; left > 0.0F;) {
        const float taken = std::min(left, longest_step);
        left -= taken;
        step(taken, now - left);
    }
}

// A creature that acts, and what it plays.
struct Actor {
    odl::level::Creature creature;
    odl::level::ActingCreature life;
    // The action that it does or did last.
    std::size_t action = 0;
    // When that comes to its end, for one that does.
    std::optional<double> done_at;
    odl::model::Playback playback;
    // While it plays the same it is in its model's pose, as those that only stand are.
    odl::model::Playback as_made;
    // What it does by chance.
    std::minstd_rand random;

    // `radius` is that of its bounding sphere, in world units.
    Actor(const odl::level::Creature& creature, const CreatureTables& tables, float radius,
          std::optional<odl::level::CharacterScript> script);

    // Has it play its action by the animations of its model.
    void start(const odl::model::AnimationSet& animations, const odl::data::ActionTable& actions, double now);
    // Has it go on for the last `seconds` before `now`. False when it is still where it was.
    bool update(float seconds, double now, const odl::level::Surroundings& around,
                const odl::model::AnimationSet& animations, const odl::data::ActionTable& actions);

    bool is_seen() const { return !life.hidden() && !life.gone(); }
    // Puts it among the obstacles where it is, or takes it from them.
    void stand_in_the_way(odl::level::Obstacles& obstacles) const;
    // As the scene logic knows it, by the number of its level in the segment and 0 on the overworld.
    odl::formats::SceneObjectId id(std::uint32_t level) const;
    odl::level::SceneEvents::Occupant occupant(std::uint32_t level) const;
    // How far along a line of sight it is, for one who sees it there.
    std::optional<float> seen_along(const odl::formats::Vec3& eye, const odl::formats::Vec3& ahead) const;
};
