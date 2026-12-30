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
#include <span>
#include <utility>
#include <vector>

namespace odl::simulation {

// Whether the creature is ever active: awake, or able to be woken.
bool acts(const level::Creature& creature);

// Blood effect kinds, indexed by the number in the creature's record. A party member uses the first (1.5C
// `0041ba50`).
inline constexpr std::array<std::uint8_t, 3> kinds_of_blood{107, 108, 112};

// An active creature and its animations.
class Actor {
public:
    // The table has to outlive it.
    Actor(const level::Creature& creature, const formats::MonsterRecord& kind, std::optional<CharacterScript> script,
          const data::ActionTable& actions);

    // Starts the animation of its current action, once its model is loaded. The animations have to outlive it.
    // `radius` is that of its bounding sphere, in world units.
    void start(const model::AnimationSet& animations, float radius, double now);
    bool is_started() const;
    // Advances it by `seconds`, up to `now`.
    void update(float seconds, double now, const Paths& paths, std::int32_t level, WorldFlags& flags,
                const std::optional<Member>& member, std::span<const Fellow> others = {});
    Fellow as_others_see_it() const;

    // Sets up its combat stats by the rules of a release, and its weapon: null for none. The items must outlive it.
    // `stronger` is what a random encounter adds to the strength of its creature, in tenths.
    // shortcut: a creature with a magic weapon does not attack; have it cast with the spells.
    void arm(const rules::Fights& fights, const formats::MonsterRecord& kind, const data::ItemRecord* weapon,
             const data::ItemTable& items, int stronger = 0);
    // Saving and restoring. Call `resume` after `arm` and before `start`.
    data::CreatureState state() const;
    void resume(const data::CreatureState& was);
    // Its attack hits a member, with what the style of the attack adds to it.
    // `second`: with the weapon of its second hand.
    rules::Blow strike(const rules::Fights& fights, const rules::Fighter& member, const rules::StyleBonus& style,
                       bool second = false);
    // The item that it shoots or throws, 0 for none, and whether that item left its hand in this update: returned
    // once.
    std::uint16_t missile() const { return missile_; }
    bool take_shot() { return life.take_shot(); }
    // Its missile meets a member or another creature, `beyond` world units past the missile's range from it.
    // shortcut: the effects of the missile's item (poison and the like) are left out; add them with the effects that
    // members suffer.
    rules::Blow shoot(const rules::Fights& fights, const rules::Fighter& target, float beyond);
    // A member's blow hits it and provokes it. `at_its_guard`: its shield is raised towards that member. `beyond`:
    // the blow is that of a missile, which met it this far past its range, in world units. Nothing when no blow can
    // hit it.
    std::optional<rules::Blow> be_struck(const rules::Fights& fights, const rules::Fighter& member,
                                         const rules::Weapon& weapon, bool at_its_guard,
                                         const std::optional<float>& beyond = std::nullopt);
    // Takes the damage of a blow that provokes nobody: that of another creature's missile.
    void suffer(const rules::Blow& blow);
    const rules::Fighter& fighter() const { return fighter_; }
    // The kind of the effect that its attacks show on their target.
    std::optional<std::uint8_t> hit_effect(bool second = false) const {
        return second ? second_hit_effect_ : hit_effect_;
    }
    int level() const { return fighter_.level; }
    // The experience for killing it.
    std::int32_t worth() const { return worth_; }
    // The first record of its treasure.
    std::int16_t treasure() const { return treasure_; }
    // Whether it has died since the last call.
    bool take_death() { return std::exchange(died_, false); }
    bool can_be_searched() const { return !holds.empty() && is_seen() && until_searched_ <= 0.0F; }
    // A door crushes it, which damages it at most twice a second.
    void crush(bool heavy);
    // The blood effect for damage taken since the last call. Nothing when it took none, or its kind shows none.
    std::optional<std::uint8_t> take_blood() { return std::exchange(hurt_, false) ? blood_ : std::nullopt; }

    const std::set<std::uint8_t>& animations() const { return numbers_; }
    // Null while it is in the default pose of its model, as creatures that only stand are.
    const model::Playback* playing() const { return playback_ == as_made_ ? nullptr : &playback_; }
    bool is_seen() const { return !life.hidden() && !life.gone(); }
    formats::Vec3 middle() const;
    // Adds it to the obstacles at its position, or removes it from them.
    void stand_in_the_way(Obstacles& obstacles) const;

    level::Creature creature;
    ActingCreature life;
    // The items on its corpse. The corpse stays while it has any.
    std::vector<std::uint16_t> holds;
    // Set when it moves, appears or vanishes, until the caller clears it.
    bool moved = false;

private:
    void lose(std::int32_t hit_points);
    void wear_shield(std::int32_t condition);
    void take_ranged_weapon(const rules::Fights& fights, const formats::MonsterRecord& kind,
                            const data::ItemTable& items, float strength);
    // Draws what it now has in its hands, and nothing else of its weapons (1.5C `00418f80`).
    void hold();
    // Has the attachment of this item drawn or not.
    void show(std::uint16_t item, bool shown);

    const data::ActionTable* actions_;
    const model::AnimationSet* animations_;
    std::set<std::uint8_t> numbers_;
    // Its current or last action, and when that action ends, if it does.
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
    // The seconds until its corpse can be searched.
    float until_searched_ = 0;
    rules::Fights rules_{false};
    rules::Fighter fighter_;
    rules::Weapon weapon_;
    rules::Weapon second_weapon_;
    std::uint16_t missile_ = 0;
    rules::Weapon missile_weapon_;
    // Null when it has no shield, or one that never wears.
    const data::ItemRecord* shield_ = nullptr;
    std::uint16_t shield_item_ = 0;
    std::optional<std::int32_t> shield_condition_;
    std::optional<std::uint8_t> hit_effect_;
    std::optional<std::uint8_t> second_hit_effect_;
    // The seconds until it can be crushed again, and until it has recovered from the last damage.
    float until_crushed_again_ = 0;
    float until_steady_ = 0;
};

} // namespace odl::simulation
