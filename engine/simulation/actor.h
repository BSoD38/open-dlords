#pragma once

#include "engine/data/action_table.h"
#include "engine/formats/data_tables.h"
#include "engine/level/creatures.h"
#include "engine/model/playback.h"
#include "engine/rules/fight.h"
#include "engine/simulation/acting_creature.h"
#include "engine/simulation/character_script.h"
#include "engine/simulation/obstacles.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <utility>
#include <vector>

namespace odl::simulation {

// Whether a creature is ever more than a body: awake, or to be woken.
bool acts(const level::Creature& creature);

// The kinds of the effect that one who is hurt shows, by the number in the record of its kind; a member
// shows the first (1.5C `0041ba50`).
inline constexpr std::array<std::uint8_t, 3> kinds_of_blood{107, 108, 112};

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

    // Has it fight by the rules of a release, with the item that it fights with: null for none. The items
    // have to outlive it.
    // shortcut: only one with a weapon for blows strikes; have the others shoot and throw.
    void arm(const rules::Fights& fights, const formats::MonsterRecord& kind, const data::ItemRecord* weapon,
             const data::ItemTable& items);
    // What a saved game has of it, and how it goes on from there: once it is armed, and before it starts.
    data::CreatureState state() const;
    void resume(const data::CreatureState& was);
    // What a blow of its does to a member.
    rules::Blow strike(const rules::Fights& fights, const rules::Fighter& member) {
        return fights.blow(fighter_, weapon_, member, random_);
    }
    // A blow of a member's meets it, and provokes it: `at_its_guard` when it holds its shield up towards that
    // member. Nothing for one that no blow strikes.
    std::optional<rules::Blow> be_struck(const rules::Fights& fights, const rules::Fighter& member,
                                         const rules::Weapon& weapon, bool at_its_guard);
    const rules::Fighter& fighter() const { return fighter_; }
    // The kind of the effect that its blows show on whom they meet.
    std::optional<std::uint8_t> hit_effect() const { return hit_effect_; }
    int level() const { return fighter_.level; }
    // What its death is worth to those who brought it about.
    std::int32_t worth() const { return worth_; }
    // The first record of its treasure.
    std::int16_t treasure() const { return treasure_; }
    // Whether it has died since this was last asked.
    bool take_death() { return std::exchange(died_, false); }
    // Whether a member can take what is on its body.
    bool can_be_searched() const { return !holds.empty() && is_seen() && until_searched_ <= 0.0F; }
    // A door crushes it, which costs it hit points at most twice a second.
    void crush(bool heavy);
    // The kind of the effect that it shows of the harm done to it since this was last asked. Nothing for
    // none, and for a kind that shows none.
    std::optional<std::uint8_t> take_blood() { return std::exchange(hurt_, false) ? blood_ : std::nullopt; }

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
    // The items on its body once it is dead, which lies there for as long as it has any.
    std::vector<std::uint16_t> holds;
    // Whether it has moved, appeared or vanished since somebody last cleared this.
    bool moved = false;

private:
    void lose(std::int32_t hit_points);
    void wear_shield(std::int32_t condition);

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
    std::int32_t most_hit_points_ = 1;
    std::optional<std::uint8_t> blood_;
    bool hurt_ = false;
    std::int32_t worth_ = 0;
    std::int16_t treasure_ = 0;
    bool died_ = false;
    // The seconds until its body can be searched, once it is dead.
    float until_searched_ = 0;
    rules::Fights rules_{false};
    rules::Fighter fighter_;
    rules::Weapon weapon_;
    // Null without one, and for one that never wears.
    const data::ItemRecord* shield_ = nullptr;
    std::uint16_t shield_item_ = 0;
    std::optional<std::int32_t> shield_condition_;
    std::optional<std::uint8_t> hit_effect_;
    // The seconds until it can be crushed again, and until it is over the harm done to it last.
    float until_crushed_again_ = 0;
    float until_steady_ = 0;
};

} // namespace odl::simulation
