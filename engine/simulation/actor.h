#pragma once

#include "engine/data/action_table.h"
#include "engine/data/spell_table.h"
#include "engine/formats/data_tables.h"
#include "engine/level/creatures.h"
#include "engine/model/playback.h"
#include "engine/rules/casting.h"
#include "engine/rules/combat.h"
#include "engine/simulation/acting_creature.h"
#include "engine/simulation/npc_script.h"
#include "engine/simulation/crushing.h"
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

// Blood effect kinds, indexed by the number in the creature's record. A player character uses the first (1.5C
// `0041ba50`).
inline constexpr std::array<std::uint8_t, 3> kinds_of_blood{107, 108, 112};

// An active creature and its animations.
class Actor {
public:
    // The table has to outlive it.
    Actor(const level::Creature& creature, const formats::MonsterRecord& kind, std::optional<NpcScript> script,
          const data::ActionTable& actions);

    // Starts the animation of its current action, once its model is loaded. The animations have to outlive it.
    // `radius` is that of its bounding sphere, in world units.
    void start(const model::AnimationSet& animations, float radius, double now);
    bool is_started() const;
    // Advances it by `seconds`, up to `now`. The rest from `target` on: see `Surroundings`.
    void update(float seconds, double now, const Paths& paths, std::int32_t level, WorldFlags& flags,
                const std::optional<Target>& target, std::span<const Fellow> others = {},
                const std::optional<Target>& untargeted_player = std::nullopt, bool held = false);
    Fellow to_fellow() const;
    // As the target of another creature.
    Target to_target() const;

    // Sets up its combat stats by the rules of a release, and its weapon: null for none. The items must outlive it.
    // `stronger` is what a random encounter adds to the strength of its creature, in tenths. `spells`: null for a
    // game where nobody casts.
    void arm(const rules::CombatRules& combat_rules, const formats::MonsterRecord& kind, const data::ItemRecord* weapon,
             const data::ItemTable& items, int stronger = 0, const data::SpellTable* spells = nullptr);
    // Has what it leaves when it dies go by the rules of the Steam version or of the Collector's Edition, in place of
    // those that `arm` took.
    void set_steam_loot(bool steam_version) { steam_loot_ = steam_version; }
    // Saving and restoring. Call `resume` after `arm` and before `start`.
    data::CreatureState state() const;
    void resume(const data::CreatureState& was);
    std::minstd_rand& random() { return random_; }
    // The item that it shoots or throws, 0 for none, and whether that item left its hand in this update: returned
    // once.
    std::uint16_t missile() const { return missile_; }
    bool take_shot() { return life.take_shot(); }
    // An attack hits it: that of a player, which provokes it, or of the creature with the number `by`. `defender`: its
    // `fighter()` with its guard and what its status effects change. `beyond`: the attack is a missile, which met it
    // this far past its range, in world units. Nothing when it cannot be hit. `hurts_protected`: as for
    // `ActingCreature::be_struck`.
    std::optional<rules::AttackResult> be_struck(const rules::CombatRules& combat_rules, const rules::Fighter& attacker,
                                                 const rules::Weapon& weapon, const rules::Fighter& defender,
                                                 const std::optional<float>& beyond = std::nullopt,
                                                 std::uint32_t by = level::player_number, bool hurts_protected = false);
    // Takes damage that a guard cannot block, as from a spell or a fire. Returns the hit points lost. `felt`: it
    // staggers as if nothing had hurt it a moment ago.
    int be_hurt(std::int32_t damage, bool is_by_player, bool felt = false, bool bleeds = true);
    // Wears its shield, if it has one that wears.
    void wear_shield(const rules::AttackResult& result);
    // Wears the weapon of this attack, by the rule of `rules::CombatRules::weapon_after`.
    void wear_weapon(const rules::AttackResult& result, const rules::Fighter& target, int armour, bool second);
    // Has it wear exactly these of the items that its script can put on it, which `equipitem` has put on (1.5C
    // `0047ee90`, `0047ef60`). The last weapon among them is in its hand, else the weapon of its record.
    void wear(std::span<const std::uint16_t> equipped, const data::ItemTable& items);
    // Poison takes one hit point, which neither wakes nor staggers it.
    void take_poison_damage();
    void heal(std::int32_t hit_points);
    // Its script kills it: it dies as by damage that nobody has done (1.5C `0041c600`, Steam `00428bb0`).
    void kill();
    std::int32_t hit_points() const { return hit_points_; }
    std::int32_t max_hit_points() const { return max_hit_points_; }
    const rules::Fighter& fighter() const { return fighter_; }
    const formats::MonsterRecord& kind() const { return kind_; }
    // Seconds that its record and its strength add to the time of a cast.
    float cast_delay() const { return cast_delay_; }
    // What it shoots magic with, 4 to 12 (`rules::weapon_cast`), or 0.
    int magic_weapon() const { return magic_weapon_; }
    // What it strikes with, null for nothing. `second`: the weapon of its second hand.
    const data::ItemRecord* weapon_item(bool second = false) const {
        return second ? second_weapon_item_ : weapon_item_;
    }
    const rules::Weapon& weapon(bool second = false) const { return second ? second_weapon_ : weapon_; }
    // What it shoots or throws.
    const rules::Weapon& missile_weapon() const { return missile_weapon_; }
    int level() const { return fighter_.level; }
    // The experience that a player gains by its death, whoever kills it. Returned once, and 0 when no player has hurt
    // it (1.5C `0041ba50`, Steam `00427eb0`).
    // shortcut: whether a player has hurt it is not saved; save it once allies finish off what a player has struck
    // before it saved the game.
    std::int32_t take_worth() { return life.dead() && was_hurt_by_player_ ? std::exchange(worth_, 0) : 0; }
    // Whether no creature takes it for its target.
    bool is_bystander() const { return bystander_; }
    // The first record of its treasure.
    std::int16_t treasure() const { return treasure_; }
    // Whether it has died since the last call.
    bool take_death() { return std::exchange(died_, false); }
    bool can_be_searched() const {
        return life.dead() && !holds.empty() && is_seen() && search_timer_ <= 0.0F;
    }
    // A door crushes it.
    int crush(bool heavy);
    // The blood effect for damage taken since the last call. Nothing when it took none, or its kind shows none.
    std::optional<std::uint8_t> take_blood() { return std::exchange(hurt_, false) ? blood_ : std::nullopt; }
    // Whether damage has hurt it since the last call, or an attack that did none has staggered it.
    bool take_pain() { return std::exchange(is_in_pain_, false); }

    const std::set<std::uint8_t>& animations() const { return numbers_; }
    // Null while it is in the default pose of its model, as creatures that only stand are.
    const model::Playback* playing() const { return playback_ == initial_playback_ ? nullptr : &playback_; }
    const model::AnimationSet& animation_set() const { return *animations_; }
    bool is_seen() const { return !life.hidden() && !life.gone(); }
    formats::Vec3 middle() const;
    // Adds it to the obstacles at its position, or removes it from them.
    void add_to_obstacles(Obstacles& obstacles) const;

    level::Creature creature;
    ActingCreature life;
    // While it lives, the gold of its thefts. Once it is dead, the items on its corpse, with 0 in the place of one that
    // is taken, and empty once all are: the corpse stays until then.
    std::vector<std::uint16_t> holds;
    // What it has left to cast with.
    rules::SpellPool pool{};
    // Whom its last cast is on, if that is somebody on its side.
    std::optional<std::uint32_t> casts_on;
    // The seconds until it may cast one of `rules::has_shared_cooldown` again.
    float shared_cooldown_timer = 0;
    // Set when it moves, appears or vanishes, until the caller clears it.
    bool moved = false;

private:
    // `is_from_big_body`: see `PlayerCharacter::lose`. Returns what it lost.
    int lose(std::int32_t hit_points, bool is_from_big_body = false);
    void die();
    void learn_to_cast(const rules::CombatRules& combat_rules, const data::SpellTable& spells, float strength);
    void wear_shield(std::int32_t condition);
    void set_weapon_condition(std::int32_t condition, bool second);
    void take_ranged_weapon(const rules::CombatRules& combat_rules, const formats::MonsterRecord& kind,
                            const data::ItemTable& items, float strength);
    void take_magic_weapon(const data::ItemRecord& weapon);
    void take_in_hand(std::uint16_t weapon, const data::ItemTable& items);
    // Draws what it now has in its hands, and nothing else of its weapons (1.5C `00418f80`).
    void hold();
    // Has the attachment of this item drawn or not.
    void show(std::uint16_t item, bool shown);

    const data::ActionTable* actions_;
    const model::AnimationSet* animations_;
    formats::MonsterRecord kind_;
    // Whether anybody casts in this game.
    bool casts_ = false;
    float cast_delay_ = 0;
    int magic_weapon_ = 0;
    const data::ItemRecord* weapon_item_ = nullptr;
    // What its script has put on it, and the weapon of its record.
    std::vector<std::uint16_t> put_on_;
    std::uint16_t own_weapon_ = 0;
    std::set<std::uint8_t> numbers_;
    // Its current or last action, and when that action ends, if it does.
    std::size_t action_ = 0;
    std::optional<double> done_at_;
    model::Playback playback_;
    model::Playback initial_playback_;
    std::minstd_rand random_;
    std::int32_t hit_points_ = 1;
    std::int32_t max_hit_points_ = 1;
    std::optional<std::uint8_t> blood_;
    bool hurt_ = false;
    bool is_in_pain_ = false;
    std::int32_t worth_ = 0;
    bool was_hurt_by_player_ = false;
    bool bystander_ = false;
    std::int16_t treasure_ = 0;
    bool died_ = false;
    bool steam_loot_ = false;
    // The seconds until its corpse can be searched.
    float search_timer_ = 0;
    rules::CombatRules rules_{false};
    rules::StatusRules status_rules_{false};
    rules::Fighter fighter_;
    rules::Weapon weapon_;
    const data::ItemRecord* second_weapon_item_ = nullptr;
    rules::Weapon second_weapon_;
    std::uint16_t missile_ = 0;
    rules::Weapon missile_weapon_;
    // Null when it has no shield, or one that never wears.
    const data::ItemRecord* shield_ = nullptr;
    std::uint16_t shield_item_ = 0;
    std::optional<std::int32_t> shield_condition_;
    std::optional<std::int32_t> weapon_condition_;
    std::optional<std::int32_t> second_weapon_condition_;
    Crushing crushing_;
    // The seconds until it has recovered from the last damage.
    float steady_timer_ = 0;
};

} // namespace odl::simulation
