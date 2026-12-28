#pragma once

#include "engine/data/action_table.h"
#include "engine/formats/data_tables.h"
#include "engine/level/creatures.h"
#include "engine/model/playback.h"
#include "engine/rules/fight.h"
#include "engine/simulation/acting_creature.h"
#include "engine/simulation/character_script.h"
#include "engine/simulation/obstacles.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <set>

namespace odl::simulation {

// Whether a creature is ever more than a body: awake, or to be woken.
bool acts(const level::Creature& creature);

// A creature that acts, and what it plays.
class Actor {
public:
    // The table has to outlive it.
    Actor(const level::Creature& creature, const formats::MonsterRecord& kind, std::optional<CharacterScript> script,
          const data::ActionTable& actions);

    // Has it play what it is doing, once its model is there. The animations have to outlive it.
    // `radius` is that of its bounding sphere, in world units.
    void start(const model::AnimationSet& animations, float radius, double now);
    // Has it go on for the last `seconds` before `now`.
    void update(float seconds, double now, const Paths& paths, std::int32_t level, WorldFlags& flags,
                const std::optional<Member>& member);

    // Has it fight by the rules of a release, with the item that it fights with: null for none.
    // shortcut: only one with a weapon for blows strikes; have the others shoot and throw.
    void arm(const rules::Fights& fights, const formats::MonsterRecord& kind, const data::ItemRecord* weapon);
    // What a blow of its does to a member.
    rules::Blow strike(const rules::Fights& fights, const rules::Fighter& member) {
        return fights.blow(fighter_, weapon_, member, random_);
    }
    // A blow of a member's meets it, and provokes it. Whether it dies of it.
    bool be_struck(const rules::Fights& fights, const rules::Fighter& member, const rules::Weapon& weapon);
    // What its death is worth to those who brought it about.
    std::int32_t worth() const { return worth_; }
    // A door crushes it, which costs it hit points at most twice a second.
    void crush(bool heavy);

    // The numbers of the animations that it may play.
    const std::set<std::uint8_t>& animations() const { return numbers_; }
    // Null while it is in its model's pose, as creatures that only stand are.
    const model::Playback* playing() const { return playback_ == as_made_ ? nullptr : &playback_; }
    bool is_seen() const { return !life.hidden() && !life.gone(); }
    formats::Vec3 middle() const;
    // Puts it among the obstacles where it is, or takes it from them.
    void stand_in_the_way(Obstacles& obstacles) const;

    level::Creature creature;
    ActingCreature life;
    // Whether it has moved, appeared or vanished since somebody last cleared this.
    bool moved = false;

private:
    void lose(std::int32_t hit_points);

    const data::ActionTable* actions_;
    const model::AnimationSet* animations_;
    std::set<std::uint8_t> numbers_;
    // The action that it does or did last, and when that comes to its end, for one that does.
    std::size_t action_ = 0;
    std::optional<double> done_at_;
    model::Playback playback_;
    model::Playback as_made_;
    std::minstd_rand random_;
    std::int32_t hit_points_ = 1;
    std::int32_t worth_ = 0;
    rules::Fighter fighter_;
    rules::Weapon weapon_;
    // The seconds until it can be crushed again, and since when it has not flinched.
    float until_crushed_again_ = 0;
    float until_flinches_readily_ = 0;
};

} // namespace odl::simulation
