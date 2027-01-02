#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"
#include "engine/formats/data_tables.h"
#include "engine/rules/creature_moves.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>

// Melee combat rules, from the hit roll to the damage dealt (docs/systems/combat/README.md).
namespace odl::rules {

// The combat stats of an attacker or a target. Each release uses its own subset.
struct Fighter {
    bool is_player = false;
    int level = 1;
    // Collector's Edition only. A hit is rolled as `strike` against the target's `parry`, then against its
    // `armour`.
    int strike = 0;
    int parry = 0;
    int armour = 0;
    // The part of `parry` that worn items give, which is all that one who is held or blind has.
    int worn_parry = 0;
    // A damage bonus in percent.
    int damage_bonus_percent = 0;
    // Steam release only. A creature's `agility` is the parry value of its record. `skill` is the skill with
    // the weapon in use, plus the strike bonuses of worn items.
    int strength = 0;
    int dexterity = 0;
    int agility = 0;
    int skill = 0;
    // Steam release, player characters only. `dodge` is the dodge chance added by worn items, in percent.
    // `armour_skill` multiplies the armour. A higher `armour_quality` makes the armour absorb less.
    int dodge = 0;
    double armour_skill = 1.0;
    int armour_quality = 1;
    // `shield` is the armour rating of the worn shield in full condition, and `shield_left` its remaining
    // condition in percent. `guards` is whether the guard is raised towards the attacker.
    int shield = 0;
    float shield_left = 100.0F;
    bool guards = false;
    // For knockback. `kind` is the index of the creature's record, `body_type` its index in the body table.
    int weight = 150;
    bool pushes = true;
    // Player characters only: the skill level that weapons with a strike effect require.
    int magic_weaponry = 0;
    // Player characters only. `parry_skill` is the level in Parry. `weapon_skill` is the level in the skill of the
    // weapon in hand, and for the attacker of a melee hit in that of the weapon that deals it: the Collector's Edition
    // takes the attacker's off the target's armour, and the Steam release adds half the target's to its Parry.
    // `kung_fu` is the level in Kung Fu, for the attacker of a hit that counts it (`counts_kung_fu`).
    int parry_skill = 0;
    int weapon_skill = 0;
    int kung_fu = 0;
    std::size_t kind = 0;
    std::size_t body_type = 0;
    // Steam version only, from the status effects of both (`StatusRules::weigh`). `dodges` is `Half` for one that is
    // afraid. `weakened` lessens the damage and rules out a critical hit. `armour_percent` adds to the armour.
    enum class Dodges : std::uint8_t { None, Half, Full };
    Dodges dodges = Dodges::Full;
    bool never_misses = false;
    bool weakened = false;
    int armour_percent = 0;
};

// The attacker of damage that nobody deals: it pushes as that of a player does (1.5C `00426890`).
inline constexpr Fighter no_attacker{.is_player = true};

// The attacker of a move of this style. The Collector's Edition reads `strike` and the Steam release `skill`.
inline Fighter with_style(Fighter attacker, const StyleBonus& style) {
    attacker.strike += 2 * style.strike;
    attacker.skill += style.strike;
    attacker.damage_bonus_percent += style.damage_bonus_percent;
    return attacker;
}

struct Weapon {
    formats::Dice damage;
    int accuracy = 0;
    // Steam release only. At least 1.
    int quality = 1;
    // Its remaining condition in percent, which limits the roll of `damage`.
    float left = 100.0F;
    // The damage that gets past parry and armour counts twice: `CombatRules::empower`.
    bool doubles_damage = false;
};

struct AttackResult {
    // `Absorbed`: by armour, or the target is invulnerable.
    enum class Outcome : std::uint8_t { Missed, Parried, Dodged, Blocked, Absorbed, Hit };

    Outcome outcome = Outcome::Hit;
    // Hit points lost. Can be 0 even for a `Hit`.
    int damage = 0;
    // The damage before armour, which determines the knockback. For a blocked attack it is the damage that was blocked,
    // and for an attack that a worn shield blocks in part, the damage that got through.
    int force = 0;
    // The damage that hit a raised shield. A worn shield can let part of it through.
    int on_shield = 0;
    // The damage that reached the armour, whether or not the armour stopped it.
    int on_armour = 0;
    // Steam release only: a creature blocked the whole attack and strikes back at once.
    bool countered = false;
    // Steam release only: the game says "Block".
    bool says_block = false;
    // Steam release only: a critical hit of the player.
    bool critical = false;
    // What a divine aura left of `damage`, once the target has lost it.
    int lost = 0;

    bool has_hit_shield() const { return outcome == Outcome::Blocked || on_shield > 0; }
    bool has_sparks() const { return has_hit_shield() || outcome == Outcome::Absorbed; }
    bool has_hit_effect() const { return has_sparks() || outcome == Outcome::Hit; }

    bool operator==(const AttackResult&) const = default;
};

// How a target staggers when hurt, and for how long it can do nothing else.
struct Stagger {
    // `Light` only makes a player character wait. Few body types can get a `Knockdown`.
    enum class Severity : std::uint8_t { Light, Medium, Heavy, Knockdown };

    Severity severity = Severity::Light;
    float seconds = 0;

    bool operator==(const Stagger&) const = default;
};

// Hit points lost, remaining and maximum.
struct DamageTaken {
    std::int32_t lost = 0;
    std::int32_t left = 0;
    std::int32_t max_hit_points = 0;
};

// What damage does to the bearing of its target.
struct HitReaction {
    std::optional<Stagger> stagger{};
    // The damage is too little to stagger a target that was hurt a moment ago, or in the Steam release any target. A
    // creature then steps back from its attacker one time in three.
    bool slight = false;
};

// Where an attack makes sparks: `apart` world units from the target towards the attacker, and `lower` units below the
// height of the attack (1.5C `00426340`, Steam `00429290`).
struct Sparks {
    float apart = 380;
    float lower = 0;
    // Effect kinds: the usual one, and the one shown when the target's guard blocks the attack. They differ only for
    // the three body types with a magic shield.
    std::uint8_t kind = 109;
    std::uint8_t guard_kind = 109;
};
Sparks sparks_of(std::size_t body_type);
// Whether blocking wears the shield of a creature of this body type. A few body types block with magic or with their
// own hide instead (1.5C `00426020`, Steam `00428f40`).
bool has_shield_wear(std::size_t body_type);
// Whether attackers of this body type stagger their target even when a shield or armour absorbs the hit (1.5C
// `00426d60`, Steam `0042b0d0`). The same body types stagger a target that was hurt a moment ago like any other, and do
// not stagger from little damage themselves (1.5C `0041ba50`, Steam `00427eb0`).
bool is_felt_when_stopped(std::size_t body_type);
// The effect shown on the target of an attack with this item: the weapon's own, or that of the claws of a few body
// types. Most have none (1.5C `00426d60` and `00426780`, Steam `0042b0d0` and `00429580`). `strike_effect_of` has that
// of an enchantment too.
std::optional<std::uint8_t> hit_effect_of(const data::ItemRecord& item, const Fighter& attacker);
// Knockback speed in world units per second, 0 for none (1.5C `00426890` and `00543ca0`, Steam `00425d20` and
// `005755b0`). `less`: the hit is one of `Move::has_reduced_push`, which pushes by half its force, and not at all when
// it is blocked or stopped (1.5C `00426d60`).
float push_of(const AttackResult& result, const Fighter& attacker, const Fighter& target, bool less = false);

// Whether the rating of a jewel or a piece of armour counts as armour: belts do, and in the Steam version bracers.
bool is_piece_of_armour(const data::ItemRecord& item, bool steam_version);
// How far a player falls short of the Strength and of the skill level that an item requires, in the Collector's
// Edition. A player that lacks a medium or heavy skill altogether falls short by 5 or 10 more (1.5C `004def50`).
int shortfall(const data::ItemRecord& item, const data::Character& character);

struct HeldShield {
    const data::ItemRecord& item;
    std::int32_t condition = 0;
    // A player character's level in the Shield skill, and the grade of the shield. Without a skill, as for creatures,
    // the grade is not used.
    std::optional<int> skill{};
    int grade = 1;
};

// How blocking works for a player character (1.5C `00443e00`, `00442420` and `00497f80`; Steam `0044bf70`, `0044ab40`
// and `004064b0`).
struct Guard {
    // Movement while the guard is up: `pace` multiplies the player's speed, `speed` is the animation's playback rate.
    struct Step {
        float pace = 1;
        float speed = 1;
    };
    Step forward;
    Step sideways;
    Step back;
    // Whether moving diagonally backwards uses the `back` step rather than the `sideways` one.
    bool back_before_sideways = false;
    // True: the guard stays up while the button is held. Swinging lowers it, and the player can jump.
    // False: a press raises the guard for `seconds` plus a random 0 to `more_seconds`. The player can neither swing nor
    // jump meanwhile. Staggering ends the guard early, and raising it again takes a new press.
    bool is_held_guard = false;
    float seconds = 0;
    float more_seconds = 0;
};

// The numbers of the skills that the combat rules read. A skill has another number in the other release.
struct Skills {
    int kung_fu = 0;
    int magic_weaponry = 0;
    int parry = 0;
    int iron_will = 0;
    int athletics = 0;
};

// The combat rules of one release. `difficulty` is the monster difficulty: 0 easy, 1 normal, 2 hard, 3 the hardest of
// the Steam version.
// shortcut: heraldries are ignored, and so are the skills that only add to a hit what a status would (Sneak, Backstab,
// Critical Strike and the like); add each once fighters can have it. Statuses count once the caller has passed the
// fighters through `StatusRules::weigh`.
class CombatRules {
public:
    explicit CombatRules(bool steam_version, int difficulty = 1);
    bool is_steam_version() const { return steam_version_; }
    // Whether falls and breath go by the rules of Steam. Until this is called they go by the version of the
    // constructor, whose skill numbers the character has in any case.
    void set_survival_rules(bool steam_version) { steam_survival_ = steam_version; }
    // The same for natural healing.
    void set_healing_rules(bool steam_version) { steam_healing_ = steam_version; }
    // What the difficulty multiplies a creature by before anything is drawn or added.
    float difficulty() const { return difficulty_; }
    Skills skills() const { return steam_version_ ? Skills{46, 25, 17, 43, 32} : Skills{1, 34, 11, 22, 18}; }

    // How strong the difficulty makes a new creature: at 1 it is as its record says. `tenths` is what a random
    // encounter adds for its creature, in tenths (1.5C `00603be4`, Steam `0047a790`). The Steam release draws part of
    // it. The functions below take the result as `strength` and leave a creature whose record is `Unscaled` as it is
    // (1.5C `00492b60`, Steam `004a8340`).
    float roll_creature_strength(std::minstd_rand& random, int tenths = 0) const;
    // The stats of a newly created creature. The Steam release rolls its attributes.
    Fighter creature(const formats::MonsterRecord& kind, float strength, std::minstd_rand& random) const;
    // Includes what worn items add, and in the Collector's Edition what an item costs a player that lacks the
    // Strength or the skill for it (1.5C `004defe0` and `004def50`, Steam `004fae80`, `0041e5a0` and `0041e520`).
    // shortcut: bonuses to influence, power and critical hits do not count; add them once something reads them.
    Fighter player_fighter(const data::Character& character, const data::ItemTable& items) const;
    // A player's resistances in percent, by `data::DamageType`: those of its `race`, its gear and its heraldries. The
    // record of a shield adds none (1.5C `004defe0` and `00418900`, Steam `004fae80` and `0041eb50`).
    std::array<int, 6> resistances(const data::Character& character, const data::ItemTable& items,
                                   const data::Race& race) const;
    // The numbers of a player on the pages of the Collector's Edition, with those that the heraldries add (1.5C
    // `004eb090` and `004d8c20`). `speed_percent` is how much quicker than one with an Agility of 12 it attacks.
    struct Sheet {
        int strike = 0;
        int damage_percent = 0;
        int speed_percent = 0;
        int parry = 0;
        int influence = 0;

        bool operator==(const Sheet&) const = default;
    };
    // Without its gear a player keeps what the gear adds to its attributes.
    Sheet sheet(const data::Character& character, const data::ItemTable& items, bool with_gear) const;
    // The numbers in the equipment window of the Steam version, with what the gear and the heraldries add (`004ff950`,
    // `004f4d20`). All are in percent but the damage. The weapons are the melee ones, also with the ranged one in hand.
    struct FightNumbers {
        struct Damage {
            int least = 0;
            int most = 0;

            bool operator==(const Damage&) const = default;
        };
        // The chance to hit a target of the player's own level.
        int strike = 0;
        Damage damage;
        std::optional<Damage> second_damage;
        double critical = 0;
        // How much quicker than one with an Agility of 12 it attacks.
        int speed = 0;
        double parry = 0;
        double dodge = 0;
        // What the armour takes off the damage of an attacker of the player's own level.
        double protection = 0;
    };
    FightNumbers fight_numbers(const data::Character& character, const data::ItemTable& items) const;
    // The player as the attacker of one hit of a melee move (1.5C `00426d60`, Steam `0042b0d0`). `weapon` deals the
    // hit: the empty hand is an item too. `style` is `Move::style`, and `second` is `Hit::second`. It adds the skill
    // of the weapon, or Kung Fu for a style that counts it. The second hit of a move has 10 less strike and half the
    // skill in the Collector's Edition, where a skill of two weapons adds its level; in the Steam release the skill
    // counts no higher than halfway to that of two weapons.
    Fighter attacker(const data::Character& character, const data::ItemTable& items, const data::ItemRecord& weapon,
                     std::uint8_t style, bool second) const;
    // How far the player falls short of what all that it wears requires. 0 in the Steam release (1.5C `004defe0`).
    int shortfall_of_gear(const data::Character& character, const data::ItemTable& items) const;
    std::int32_t max_hit_points(const data::Character& character) const;
    // 0 in the Collector's Edition.
    std::int32_t max_mana(const data::Character& character) const;
    // The hit points that a player gets back by itself in the next `seconds` (1.5C `0043d920`, Steam `00447db0`).
    // `clock` has the seconds that count towards the next point. `interrupted` is whether the player fights or casts,
    // which stops it by the rules of Steam alone. Gear does what it does in its own version by either rules: it gives
    // a point every so many seconds in the Collector's Edition, and multiplies the healing in Steam.
    std::int32_t natural_healing(const data::Character& character, const data::ItemTable& items, float seconds,
                                 bool interrupted, float& clock) const;
    // How long a player can hold its breath, in seconds (1.5C `004d7380`, Steam `004f31a0`).
    std::int32_t max_breath(const data::Character& character) const;
    // The damage a player takes each time it is hurt by drowning (1.5C `00496ac0`, Steam `004ac530`).
    std::int32_t drowning_damage(const data::Character& character, std::minstd_rand& random) const;
    // The damage a player takes from landing `height` below the highest point of its fall, and how it staggers from it
    // (1.5C `0048f860`, Steam `004a6c20`).
    std::int32_t fall_damage(const data::Character& character, float height, std::minstd_rand& random) const;
    Stagger fall_stagger() const { return {Stagger::Severity::Heavy, steam_survival_ ? 1.4F : 1.5F}; }
    Weapon weapon(const data::ItemRecord& item, const std::optional<data::ItemMake>& make = std::nullopt,
                  const std::optional<std::int32_t>& condition = std::nullopt) const;
    // A creature's hit points: `rolled` is from its record's dice.
    std::int32_t hit_points(const formats::MonsterRecord& kind, std::int32_t rolled, float strength) const;
    // What a kill of the creature is worth, and its speed in the unit of its record.
    std::int32_t experience(const formats::MonsterRecord& kind, float strength) const;
    float speed(const formats::MonsterRecord& kind, float strength) const;
    // The delay after a creature's attack, in seconds, and after it shoots or throws.
    float attack_delay(const formats::MonsterRecord& kind, float strength) const;
    float shot_delay(const formats::MonsterRecord& kind, float strength) const;
    // Steam release: the factor that what a player wears puts on its speed, by its weight, the skill in armour and the
    // Strength of the player (`0041e760`). 1 in the Collector's Edition.
    float pace_in_gear(const data::Character& character, const data::ItemTable& items) const;
    // The minimum delay after a player character's attack, in seconds.
    float attack_delay(const data::Character& character, const data::ItemTable& items) const;
    // The same after it shoots a bow, or throws a weapon (1.5C `0042c1e0` and `0042c620`, Steam `00437f40` and
    // `004383c0`).
    float shot_delay(const data::Character& character, const data::ItemTable& items, bool thrown) const;
    // Divides the duration of a player's swings. `stance` is a result of `weapon_stance`.
    float attack_speed(const data::Character& character, std::uint8_t stance) const;
    AttackResult resolve_attack(const Fighter& attacker, const Weapon& weapon, const Fighter& target,
                                std::minstd_rand& random) const;
    // Makes the strike that of a weapon made against the type of its target (`ItemRecord::effective_against`), or of
    // the one item that its target is weak to (`attack_exception`; 1.5C `00426d60`, Steam `0042b0d0`): it strikes as
    // with a better move, and its damage counts twice.
    void empower(Fighter& attacker, Weapon& weapon) const;
    // A shot or thrown item meets `target` (1.5C `00428ba0`, Steam `0042d9b0`). `missile` is the item that flies: the
    // arrow, not the bow. `beyond` is how far the two are apart past that item's range, in world units.
    // An `AttackResult::Outcome::Parried` or `Absorbed` missile flies on.
    AttackResult resolve_missile(Fighter attacker, const Weapon& missile, const Fighter& target, float beyond,
                                 std::minstd_rand& random) const;
    // The damage of a spell that gets through armour (Steam `00427eb0`). Armour absorbs none in the Collector's
    // Edition. Without an `attacker_level` nobody caused it.
    int damage_past_armour(int damage, std::optional<int> attacker_level, const Fighter& target,
                           std::minstd_rand& random) const;
    // The condition of a shield after it was hit (1.5C `00426020`, Steam `00428f40`). At 0 the shield breaks in the
    // Collector's Edition. In the Steam release it stays, but blocks little.
    std::int32_t condition_after(const AttackResult& result, const HeldShield& shield, std::minstd_rand& random) const;
    // Wears the player's shield, and removes it if it breaks.
    void wear_shield(data::Character& character, const data::ItemTable& items, const AttackResult& result,
                     std::minstd_rand& random) const;
    // Wears one random piece of the player's armour, and removes it if it breaks (1.5C `00425a40`, Steam `00425380`).
    // Returns the rating of that piece, which `weapon_after` takes, or 0 when no armour was hit.
    int wear_armour(data::Character& character, const data::ItemTable& items, const AttackResult& result,
                    std::minstd_rand& random) const;
    // The condition of a weapon after this attack with it. It wears in the Steam release only (`004258f0`), and at 0 it
    // stays. `armour` is the rating of the armour that was hit, which counts when no shield of `target` was hit.
    std::int32_t weapon_after(const AttackResult& result, const data::ItemRecord& item, std::int32_t condition,
                              const Fighter& target, int armour, std::minstd_rand& random) const;
    // Wears the weapon that the player struck `target` with: the one in its main hand, or with `second` the one in its
    // second hand.
    void wear_weapon(data::Character& character, const data::ItemTable& items, const AttackResult& result,
                     const Fighter& target, std::minstd_rand& random, bool second = false) const;
    // Rolls whether a creature that avoided this attack lowers its guard and can strike back without waiting.
    bool roll_instant_counter(const AttackResult& result, std::minstd_rand& random) const;
    // How a target of this body type staggers from damage, or nothing if it does not. `recently_hurt` is whether it was
    // already hurt in the last `seconds_recently_hurt` (1.5C `0041ba50` and `0041b760`, Steam `00427eb0` and
    // `00427b00`).
    // `iron_will` is a player character's level in that skill, which lessens the damage that staggers it.
    HitReaction hit_reaction(const DamageTaken& damage, bool recently_hurt, std::size_t body_type,
                             std::minstd_rand& random, int iron_will = 0) const;
    std::optional<Stagger> stagger(const DamageTaken& damage, bool recently_hurt, std::size_t body_type,
                                   std::minstd_rand& random, int iron_will = 0) const {
        return hit_reaction(damage, recently_hurt, body_type, random, iron_will).stagger;
    }
    float seconds_recently_hurt() const { return steam_version_ ? 0.1F : 3.0F; }
    Guard guard() const {
        return steam_version_ ? Guard{{0.75F, 1.675F}, {0.75F, 1.5F}, {0.9F, 1.35F}, true, true}
                              : Guard{{0.45F}, {0.6F}, {1.0F}, false, false, 1.0F, 1.0F};
    }
    // A player takes its fighting stance when an enemy is within this distance, and within this angle to either side of
    // where it faces (1.5C `00494910` as called by `00442700`, Steam `004a9e60` and `0044b450`).
    // In world units, and in units of 1024 to a full turn.
    float combat_range() const { return steam_version_ ? 32768.0F : 24576.0F; }
    float combat_arc() const { return steam_version_ ? 192.0F : 128.0F; }
    // A creature attacks once its weapon would get this far into its target and itself, in world units (1.5C
    // `0053ae90`, Steam `0056dd80`).
    float hit_depth() const { return steam_version_ ? 960.0F : 1024.0F; }

private:
    void set_condition(data::Character& character, std::size_t place, std::int32_t left) const;
    int delay_ms(const data::Character& character, const data::ItemTable& items) const;
    float delay_after(double attack_ms, const formats::MonsterRecord& kind, float strength) const;

    bool steam_version_;
    bool steam_survival_ = steam_version_;
    bool steam_healing_ = steam_version_;
    float difficulty_;
};

} // namespace odl::rules
