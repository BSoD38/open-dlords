#pragma once

#include "engine/data/status_effects.h"
#include "engine/data/item_table.h"
#include "engine/formats/data_tables.h"
#include "engine/rules/combat.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

// The status effects of a creature or a player character, and what they change (docs/systems/statuses.md). All times
// are in seconds.
namespace odl::rules {

// Who a status effect is on, or who deals it.
struct Being {
    bool is_player = false;
    int level = 1;
    std::int32_t hit_points = 1;
    // In percent, by `data::DamageType`, with what gear and heraldries add.
    std::array<int, formats::MonsterRecord::damage_types> resistances{};
    // Nothing ever hurts it, whatever its statuses.
    bool untouchable = false;
    // False for monsters of the types 2, 3, 4 and 15.
    bool bleeds = true;
    // A player's level in Spellfire.
    int spellfire = 0;
    // The index of a creature's record, and its index in the body table.
    std::size_t kind = 0;
    std::size_t body_type = 0;
    // Its collision cylinder, in world units.
    float radius = 0;
    float height = 0;
};

// The actions that a body plays while it is held or ill.
namespace action {
inline constexpr std::uint16_t frozen = 9;
inline constexpr std::uint16_t coughing = 69;
inline constexpr std::uint16_t paralysed = 143;
inline constexpr std::uint16_t rise_from_paralysis = 145;
inline constexpr std::uint16_t stunned = 149;
inline constexpr std::uint16_t rise_from_stun = 152;
inline constexpr std::uint16_t asleep = 157;
} // namespace action

// What a cure ends. The numbers are the game's.
enum class Cure : std::uint8_t {
    Blindness = 1,
    Insanity = 2,
    Poison = 3,
    Illness = 4,
    // And illness, but only for the diseased.
    Disease = 5,
    Silence = 6,
    // And charm.
    Fear = 7,
    Possession = 8,
    Curse = 9,
    // Sleep, paralysis, frost and vines.
    Holds = 10,
};

// What time did to a creature.
struct StatusUpdate {
    // Hit points that fire or a wound takes, after resistance. It wakes, and makes the creature stagger as if it had
    // not been hurt before.
    int damage = 0;
    // Poison takes one hit point. It neither wakes nor makes the creature stagger.
    bool poisoned = false;
    std::vector<data::Status> ended;
    // The hold is over.
    bool freed = false;

    bool operator==(const StatusUpdate&) const = default;
};

// What a weapon, a claw or an enchantment does with each hit, beside the `hit_effects` of the item.
struct StrikeEffect {
    // For `effect_kind_of`. 0 for none.
    std::uint8_t number = 0;
    // The sprite kind of the fire that it sets, 0 for none.
    std::uint8_t burn = 0;
    float chill = 0;

    bool operator==(const StrikeEffect&) const = default;
};
// 1.5C `00426d60`, Steam `0042b0d0`. The claws of a few body types take the place of the enchantment, and the strike
// effect of the item that of both.
StrikeEffect strike_effect_of(const data::ItemRecord& item, const Fighter& attacker,
                              const StrikeEffect& enchantment = {});
// The effect kind that shows on the target of a hit (1.5C `00426780`, Steam `00429580`).
std::optional<std::uint8_t> effect_kind_of(const StrikeEffect& effect);

// A spell on a melee weapon (1.5C table `009694e0`, Steam table `00b53bc0`).
struct WeaponSpell {
    int strike = 0;
    int damage_bonus_percent = 0;
    StrikeEffect effect;
    // Steam version only: how long it lasts. In the Collector's Edition the spell says.
    float seconds = 0;
};

// What Rune Warrior adds to every resistance, in percent.
inline constexpr int rune_warrior_resistance = 30;

// What Freezing Touch, Burning Hands and of Crystal add to a hit, each grown by its `TouchGrowth`.
struct Touch {
    // Seconds.
    float chill = 5;
    // Tenths of a second, of which 50 count at most.
    float burn = 10;
    float strength = 2;
};

struct HitDealt {
    const data::ItemRecord& item;
    StrikeEffect effect;
    // `AttackResult::force`.
    int force = 0;
    bool missile = false;
    Touch touch{};
};

struct HitTaken {
    // Kills outright. The target is to die as from any damage.
    bool kills = false;
    // What `effect_kind_of` shows on the target.
    StrikeEffect shown;
};

// A status of the Steam version that puts a roll of its own in place of the weapon's. The roll grows as `spell` does.
struct TouchWeapon {
    std::uint8_t spell = 0;
    formats::Dice damage;
};

struct ShownEffect {
    // An effect kind.
    std::uint8_t kind = 0;
    // A socket of the body.
    std::uint8_t socket = 0;

    bool operator==(const ShownEffect&) const = default;
};

bool is_helpless(const data::StatusEffects& on);
bool can_act(const data::StatusEffects& on);
bool can_walk(const data::StatusEffects& on);
bool can_cast(const data::StatusEffects& on);
// Whether it has targets and attacks at all: one that is charmed or runs away does not.
bool fights(const data::StatusEffects& on);
// Whether a frightened creature decides on its next step in this frame, or holds back (1.5C `00429b80`, Steam
// `00426570`).
bool dares(const data::StatusEffects& on, std::minstd_rand& random);
// Whether it looks for its target among the creatures this time (1.5C `00494f20`, Steam `004aa800`).
bool roll_betrayal(const data::StatusEffects& on, std::minstd_rand& random);
// Whether the other creatures take it for an enemy this time (1.5C `004957e0`, Steam `004ab0f0`).
bool is_hated(const data::StatusEffects& on, std::minstd_rand& random);
// The action with which a player gets up from a hold of `hold_action`, once only `seconds_left` of it are left (1.5C
// `00496db0`, Steam `004ac850`).
std::optional<std::uint16_t> getting_up(std::uint16_t hold_action, float seconds_left);
// Whether a creature breaks off its combo (1.5C `00497f80`, Steam `004b1470`).
bool roll_combo_break(const data::StatusEffects& on, std::minstd_rand& random);
// Whether a status blocks attacks like a worn shield while the guard is up (1.5C `00418690`, Steam `00426910`). Such a
// shield does not wear.
bool has_magic_shield(const data::StatusEffects& on);

// The rules of one version.
// shortcut: what the skills and heraldries of the attacker add to a hit is left out (Inflict Wounds, Crushing Blow,
// Terror, Cripple and the like); add it with the skills of a fight.
class StatusRules {
public:
    using StatusEffects = data::StatusEffects;
    using Status = data::Status;
    using Condition = data::Condition;
    using DamageType = data::DamageType;

    explicit StatusRules(bool steam_version) : steam_version_(steam_version) {}

    // What is left of `amount` when the points of the Divine Aura are spent on it. For the damage of attacks and falls
    // too: `resisted` does it by itself (Steam `0041ec10`).
    int absorb_with_aura(StatusEffects& on, int amount) const;
    // What is left of an amount of damage (1.5C `00418a10`, Steam `0041ec60`). With `contest` the levels of both count.
    int resisted(int amount, DamageType type, StatusEffects& on, const Being& victim, const Being* by, bool contest,
                 std::minstd_rand& random) const;
    // True as well for one that nothing hurts for a time.
    bool is_untouchable(const StatusEffects& on, const Being& victim, const Being* by) const;

    // Returns whether it did not have the status yet, and so shows its effects (1.5C `00451d60`, Steam `004667c0`).
    bool apply_status(StatusEffects& on, const Being& victim, Status status, float seconds) const;
    // Shortens a status (1.5C `00452110`, Steam `00466cd0`).
    void spend(StatusEffects& on, Status status, float seconds) const;
    // What a spell does. Returns whether it took: the victim is then provoked by the one who did it, and shows the
    // effect of the condition. A player character that turns insane loses its target. `Frozen` is not resisted (1.5C
    // `0041dae0`, Steam `00429c70`).
    bool apply_condition(StatusEffects& on, const Being& victim, Condition condition, float seconds, const Being* by,
                         std::minstd_rand& random) const;
    // Ends a cast and a raised guard too, which is up to the caller (1.5C `0041d8d0`, Steam `00428d80`).
    void hold(StatusEffects& on, const Being& victim, float seconds, std::uint16_t action) const;
    // 1.5C `0041a230`, Steam `00429870`.
    bool freeze(StatusEffects& on, const Being& victim, float seconds, bool resistible, std::minstd_rand& random) const;
    // Sets on fire, or wounds with a `sprite` of 0. `fire.left` is how long it lasts at most, and nothing lessens it
    // without a type (1.5C `0041a580`, Steam `00427480`).
    bool burn(StatusEffects& on, const Being& victim, StatusEffects::Burn fire, std::optional<DamageType> type,
              std::minstd_rand& random) const;
    // Returns whether the poison is stronger now (1.5C `00425170`, Steam `004252b0`).
    bool poison(StatusEffects& on, const Being& victim, int level, const Being* by, bool is_from_hit,
                std::minstd_rand& random) const;
    // The same for the level that the resistance has left of a poison.
    bool take_poison(StatusEffects& on, int level, std::minstd_rand& random) const;
    // 1.5C `0042b900`, Steam `00437640`.
    bool turn_to_stone(StatusEffects& on, const Being& victim, const Being* by, std::minstd_rand& random) const;
    // Steam version only: a creature fights for the player character `owner` for a time (`00437400`).
    bool possess(StatusEffects& on, const Being& victim, std::size_t owner, float seconds, const Being& by,
                 std::minstd_rand& random) const;

    // Returns whether there was something to cure (1.5C `00419c70`, Steam `004271f0`).
    bool cure(StatusEffects& on, const Being& victim, Cure what) const;
    // Shortens the hold, and ends it when nothing is left of it (spell 85).
    void loosen(StatusEffects& on, const Being& victim, float seconds) const;
    // Ends the hold at once (spell 97).
    void release(StatusEffects& on, const Being& victim) const;
    // What healing of an amount gives (1.5C `00419f20`, Steam `0041f950`).
    int healed(const StatusEffects& on, int amount, std::minstd_rand& random) const;

    // Damage ends sleep and charm (1.5C `0041ba50`, Steam `00427eb0`).
    void wake(StatusEffects& on) const;
    void die(StatusEffects& on) const;
    // 1.5C `00419890`, Steam `00426de0`.
    void come_back(StatusEffects& on) const;
    // Call it once a frame. A fire and a poison do damage once a call at most. While `only_statuses`, the holds, the
    // conditions and the poison stand still, as those of a creature behind a page (1.5C `00498852`, Steam `004b1ef3`).
    StatusUpdate update(StatusEffects& on, const Being& victim, float seconds, std::minstd_rand& random,
                        bool only_statuses = false) const;

    // What a hit that did damage adds, with `victim` as it is after that damage (1.5C `00425250` and `00426d60`, Steam
    // `0042a2a0` and `0042b0d0`). Takes time off the touches of the attacker.
    HitTaken hit(StatusEffects& on, const Being& victim, StatusEffects& attacker_statuses, const Being& attacker,
                 const HitDealt& dealt, std::minstd_rand& random) const;
    WeaponSpell weapon_spell(std::uint8_t spell) const;
    // Changes both as their status effects do, before `CombatRules::resolve_attack` or `resolve_missile`. Call it last,
    // after `with_style`.
    // shortcut: an attack from hiding adds nothing in the Steam version; add it with the skill Sneak.
    void weigh(Fighter& attacker, const StatusEffects& attacker_statuses, Fighter& target,
               const StatusEffects& target_statuses, bool missile, std::minstd_rand& random) const;
    // Steam version only: `Fighter::armour_percent` of one under these.
    int armour_percent(const StatusEffects& on) const;
    std::optional<TouchWeapon> touch_weapon(const StatusEffects& attacker_statuses) const;
    // The damage that the Spitting Shield does to an attacker whose attack it blocks. In the Steam version it grows as
    // spell level 5 does.
    formats::Dice spitting_shield_damage() const;
    // The damage that Vengeance reflects to whoever did the damage. It is not reflected again (Steam `00427eb0`).
    int vengeance_damage(int damage, std::minstd_rand& random) const;
    // Steam version only: the hit points that a player under Bloodlust gets from the damage of its attack (`004214e0`).
    int healing_of_bloodlust(int damage, std::minstd_rand& random) const;

    // The wait after an attack. `melee` is not a shot or a throw (1.5C `0042bb10`, Steam `00437860`).
    float wait_after_attack(const StatusEffects& on, float seconds, bool melee) const;
    // The time that a player takes for a cast (1.5C `00422e30`, Steam `00433a50`).
    float effective_cast_time(const StatusEffects& on, float seconds) const;
    // Multiplies the speed of a walk (Steam `004af370`, `004b1470`).
    float pace(const StatusEffects& on, bool is_player) const;
    // Of 255, which it takes on within half a second.
    int transparency(const StatusEffects& on) const;

    // What shows when a status is new. `shield` is `data::AttachmentTable::BodyTypeRules::shield`.
    std::vector<ShownEffect> effects_of(Status status, std::optional<std::uint8_t> shield) const;
    std::optional<ShownEffect> effect_of(Condition condition) const;
    // The emitter that a hand, socket 0, keeps for as long as it has the status.
    std::optional<std::uint8_t> emitter_of(Status status) const;

private:
    float resisted_time(float seconds, DamageType type, StatusEffects& on, const Being& victim, const Being* by,
                        bool contest, std::minstd_rand& random) const;
    // Rune Warrior and Vengeance show flames that do no damage, and keep fire and frost off.
    bool is_in_flames(const StatusEffects& on) const;
    // The time of a hold on a player character, or 0.
    float repeated(StatusEffects::Repeated& earlier, const Being& victim, float seconds) const;

    bool steam_version_;
};

} // namespace odl::rules
