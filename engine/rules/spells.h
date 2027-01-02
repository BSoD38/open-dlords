#pragma once

#include "engine/data/status_effects.h"
#include "engine/data/spell_table.h"
#include "engine/formats/data_tables.h"
#include "engine/rules/combat.h"
#include "engine/rules/spell_power.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>

// What a spell does to whom it meets (docs/systems/spells.md). Distances are in world units.
namespace odl::rules {

// How damage can be resisted, and what it does besides.
struct DamageTraits {
    // Damage of no type is not resisted.
    std::optional<data::DamageType> type{};
    bool stopped_by_shields = true;
    bool pushes = true;
    bool draws_blood = true;
};

// `base` at the level of the spell, and `step` more for ten levels of skill above it. 0 for `max` is no limit.
struct ScalingValue {
    float base = 0;
    float step = 0;
    float max = 0;
};

// A value of `Touch` grows as a spell of `level` does.
struct TouchGrowth {
    ScalingValue value;
    int level = 0;
};
inline constexpr TouchGrowth touch_chill{{5, 2}, 1};
inline constexpr TouchGrowth touch_burn{{10, 10, 50}, 2};
inline constexpr TouchGrowth touch_strength{{2, 10}, 2};

// What a spell does (1.5C `0041f7a0`, Steam `00430270`). What a `Work` does not name stays at its default.
struct SpellEffect {
    enum class Work : std::uint8_t {
        Nothing,
        // `Spells::damage`.
        Damage,
        // `condition`, or without one `statuses[0]`, for a roll of seconds: `Spells::seconds_of_condition`.
        Condition,
        // `statuses`: `Spells::seconds_of_status`.
        Status,
        // `Spells::cure`.
        Heal,
        // `Spells::poison`.
        Poison,
        // `StatusRules::possess`, for `seconds`.
        Possession,
        // `Spells::enchantment`.
        EnchantWeapon,
        // The clock of the game goes on by `seconds`.
        AdvanceClock,
        Revive,
        // Steam: the caster runs at the target.
        Charge,
        Summon,
        // `Spells::stream_damage_in_frame`.
        Stream,
    };
    // Where `radius` is measured from.
    enum class Centre : std::uint8_t { Target, Point, Caster, TargetOrCaster };
    enum class Whom : std::uint8_t {
        Anybody,
        // Everybody but the caster and, when a player casts, the other players.
        Foes,
        // The other side, or the caster's own when the caster is possessed or insane.
        ByMind,
        // The same, but for a creature the mind of the target counts too (Steam `00421910`).
        ByMindOfBoth,
        // The caster's side and the caster.
        OwnSide,
    };
    enum class StreamDamageMode : std::uint8_t {
        // For each second of touch.
        PerSecond,
        // For each second and by the distance, shared by the parts of the effect.
        PerSecondByDistance,
        // For all the parts of the effect together.
        Total,
    };

    std::uint16_t spell = 0;
    int level = 0;
    Work work = Work::Nothing;
    Centre centre = Centre::Target;
    Whom whom = Whom::Anybody;
    // Reaches a single target only, whoever else is near.
    bool one_target = true;
    // By the power of the caster. A stream can grow by the caster's level instead.
    bool scales = false;
    bool scales_by_level = false;
    // The number of the skill that gives the power, 0 for that of the spell's school.
    int skill = 0;
    formats::Dice dice{};
    // For a player, when `count` is above 0.
    formats::Dice player_dice{};
    // Full within `full_within` of the radius, then down to 0 at its edge. A radius of 0 means that distance does not
    // count.
    ScalingValue radius{};
    float full_within = 1;
    // Bit n for creatures of `MonsterRecord::type` n, 0 for everybody. Players count only `with_players`. The others
    // are spared, or with `weaker_on_others` take a quarter of the damage and a random part of a half.
    std::uint16_t types = 0;
    bool with_players = false;
    bool weaker_on_others = false;

    DamageTraits damage_traits{};
    bool burns = false;
    bool freezes = false;
    // The next two last 6 and 2 seconds, and nothing resists them.
    bool slows = false;
    bool paralyses = false;
    // A shield has to face the caster, not the centre.
    bool shield_faces_caster = false;
    // Steam: a player who casts gets a fifth of the damage or more back.
    bool has_life_leech = false;

    std::optional<data::Condition> condition{};
    // Steam: lasts shorter on a player that was held before (`SpellTarget::recent_holds`).
    bool holds = false;
    std::array<std::optional<data::Status>, 2> statuses{};
    ScalingValue seconds{};
    // In place of `seconds`. 0 for the same as on a player.
    float creature_seconds = 0;
    // Steam: the points of `Status::DivineAura`. A target keeps the higher number.
    ScalingValue aura{};
    // Steam: the caster attacks once at once.
    bool strikes = false;

    StreamDamageMode stream_damage_mode = StreamDamageMode::PerSecond;
    float stream_damage = 0;
    bool ills = false;
    bool poisons = false;
    bool paralyses_by_touch = false;
    bool pushes_by_touch = false;

    // The kind of the effect shown on each one that this works on, 0 for none.
    std::uint8_t shown = 0;
};

// Who casts.
struct SpellCaster {
    SpellPower power{};
    // No character: a trap, for example. The rest is then not read.
    bool nobody = false;
    // `Condition::Possessed`, which a summoned creature has as well.
    bool possessed = false;
    // Possessed or summoned by a player character. Counts in the Steam release.
    bool is_player_servant = false;
    bool insane = false;
    std::size_t kind = 0;
    std::size_t body_type = 0;
};

struct SpellTarget {
    // `guards` is whether the guard is raised, with `Spells::shield_arc` to either side of where it faces, towards
    // the centre of the spell, or its caster by `SpellEffect::shield_faces_caster`.
    Fighter fighter;
    // Of its collision cylinder.
    float radius = 0;
    // In percent, by `data::DamageType`. `CombatRules::resistances` has those of a player.
    std::array<int, 6> resistances{};
    // `MonsterRecord::type`, empty for a player.
    std::optional<int> type{};
    // Bit n for `data::Status` n and `data::Condition` n.
    std::uint32_t statuses = 0;
    std::uint32_t conditions = 0;
    // Nothing damages it, besides `Status::Untouchable`.
    bool invulnerable = false;
    // Steam: the points that its aura still absorbs. The functions of `Spells` take off what they use.
    int divine_aura = 0;
    // Steam, players only: how often it was frozen, and otherwise held, with less than 20 seconds in between. The
    // functions of `Spells` count them; the caller sets them to 0 once 20 seconds have gone by without another.
    int recent_frosts = 0;
    int recent_holds = 0;

    bool has(data::Status status) const { return (statuses >> static_cast<unsigned>(status) & 1U) != 0; }
    bool has(data::Condition condition) const { return (conditions >> static_cast<unsigned>(condition) & 1U) != 0; }
};

struct Burning {
    int strength = 0;
    float seconds = 0;

    bool operator==(const Burning&) const = default;
};

struct SpellDamage {
    // `Missed` when nothing reached the target, `Blocked` when its shield stopped all. `push_of` and the functions that
    // wear a shield and armour take it.
    AttackResult attack{AttackResult::Outcome::Missed};
    // Away from the caster, or without one from the centre.
    bool pushes = false;
    std::optional<Burning> burning{};
    float seconds_frozen = 0;
    float seconds_slowed = 0;
    float seconds_paralysed = 0;
    // Hit points that a player who cast it gets back.
    int leeched_hit_points = 0;
    // The resistance of the target stopped all of it.
    bool resisted = false;
};

// What a healing spell does to one target.
struct SpellCure {
    // For `StatusRules::healed`.
    int points = 0;
    // Off sleep, paralysis, frost and vines. When it ends one that has a time of its own, all four end.
    float hold_seconds_reduction = 0;
    int poison_level_reduction = 0;
    float illness_seconds_reduction = 0;
    // Bit n for the end of `data::Condition` n.
    std::uint32_t ends = 0;
    bool ends_statuses = false;

    bool operator==(const SpellCure&) const = default;
};

// On the melee weapon in the main hand of a player.
struct WeaponEnchantment {
    float seconds = 0;
    // As in `StyleBonus`.
    int strike = 0;
    int damage_bonus_percent = 0;
    // The strike effect in the numbers of 1.5C `00426780`, and the kind of the effect shown on who is struck.
    std::uint8_t strike_effect = 0;
    std::uint8_t shown = 0;

    bool operator==(const WeaponEnchantment&) const = default;
};

// Adds up the damage of one stream spell of a caster on one target, and deals it in ticks (1.5C `0041e8c0`, Steam
// `0042f9d0`).
class StreamDamageTicker {
public:
    explicit StreamDamageTicker(bool steam_version) : steam_version_(steam_version) {}

    void add(float damage);

    struct Tick {
        // For `Spells::stream_tick_damage`, when damage is due.
        std::optional<int> points{};
        // `Spells::stream_statuses` are due.
        bool applies_statuses = false;
        // The stream has left the target, and this ticker is done.
        bool over = false;

        bool operator==(const Tick&) const = default;
    };
    // Called once a frame, after the calls of `add` for the frame.
    Tick advance(int ms);

private:
    bool steam_version_;
    float left_ = 0;
    bool touched_ = false;
    bool does_damage_ = false;
    int ms_ = 500;
    int ms_since_hit_ = 0;
};

// What the streams of one frame hand on: the fire or frost of one is also that of each that comes after it.
struct StreamFlags {
    bool burns = false;
    bool freezes = false;
    bool has_no_push = false;
};

struct StreamStatuses {
    float seconds_ill = 0;
    float seconds_paralysed = 0;
    int poison = 0;
    // The damage that determines its push, 0 for no push.
    int push = 0;
};

// The rules of one version. `SpellEffect::whom` and the distance decide who is met (`meets`, `reaches`); the caller
// leaves out the dead. The functions with a `target` take what it resists and what its aura absorbs into account.
class Spells {
public:
    // In units of 1024 to a full turn.
    static constexpr float shield_arc = 160;
    // How long the damage of a spell burns at most, slows and paralyses, and in Steam freezes.
    static constexpr float max_seconds_burning = 5;
    static constexpr float seconds_slowed = 6;
    static constexpr float seconds_paralysed = 2;
    static constexpr float steam_seconds_frozen = 8;

    Spells(const CombatRules& combat_rules, const data::SpellTable& spells);

    // `Work::Nothing` for a spell without an effect, and for a number that is no spell.
    const SpellEffect& effect(std::size_t spell) const;
    // What the same cast does besides: in the Steam release Dispel Undead bursts round its target.
    std::optional<SpellEffect> also(const SpellEffect& effect) const;

    // How far the skill is above the level of the spell, and the multiplier of the caster's school.
    int surplus(const SpellEffect& effect, const SpellCaster& caster) const;
    static float multiplier(const SpellCaster& caster);
    float scaled(const ScalingValue& value, const SpellEffect& effect, const SpellCaster& caster) const;
    formats::Dice scaled(const formats::Dice& dice, const SpellEffect& effect, const SpellCaster& caster) const;
    // A single number that grows as a roll does (Steam `00420e60`).
    int grown(int value, const SpellEffect& effect, const SpellCaster& caster) const;
    float radius(const SpellEffect& effect, const SpellCaster& caster) const;
    struct Range {
        int least = 0;
        int most = 0;
    };
    // Of the roll of `SpellEffect::dice`, before anything lessens it, with what a Healer adds to healing.
    Range range(const SpellEffect& effect, const SpellCaster& caster) const;
    // `apart` is the distance between the centre of the spell and the target's.
    bool reaches(const SpellEffect& effect, const SpellCaster& caster, const SpellTarget& target, float apart) const;
    bool meets(const SpellEffect& effect, const SpellCaster& caster, const SpellTarget& target,
               bool is_caster) const;

    // One roll for each target (1.5C `0041cf30` and `0041d300`, Steam `0042ee40` and `0042f340`).
    SpellDamage damage(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target, float apart,
                       std::minstd_rand& random) const;
    // Pain Sting: how long it paralyses a target that `lost` hit points to it.
    float pain_sting_seconds(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target, int lost,
                             std::minstd_rand& random) const;
    // 0 when nothing comes of it (1.5C `0041ddc0`, `0041ded0` and `0041e1f0`, Steam `00429f40`, `0042a050` and
    // `00421910`).
    float seconds_of_condition(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target, float apart,
                               std::minstd_rand& random) const;
    // Empty when nothing comes of it. A status of 0 seconds has no end of its own.
    std::optional<float> seconds_of_status(const SpellEffect& effect, const SpellCaster& caster,
                                           const SpellTarget& target) const;
    int aura(const SpellEffect& effect, const SpellCaster& caster) const;
    // Radiant Heal rolls once for all that it heals.
    SpellCure cure(const SpellEffect& effect, const SpellCaster& caster, int max_hit_points,
                   std::minstd_rand& random) const;
    // The level of the poison, 0 for none. A stronger one stays.
    int poison(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target,
               std::minstd_rand& random) const;

    WeaponEnchantment enchantment(const SpellEffect& effect, const SpellCaster& caster) const;

    // The damage of a stream to a target that it touched for a frame of `seconds`, empty for nothing (1.5C `0041f1d0`,
    // Steam `00421ed0`). `parts` and, with `StreamDamageMode::Total`, `measure` come from the record of the effect;
    // with `StreamDamageMode::PerSecondByDistance` `measure` is the distance to the target.
    std::optional<float> stream_damage_in_frame(const SpellEffect& effect, const SpellCaster& caster, float seconds,
                                                float measure = 0, float parts = 1) const;
    formats::Dice stream_tick_dice(int points) const;
    // `flags` starts anew in each frame.
    SpellDamage stream_tick_damage(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target,
                                   int points, StreamFlags& flags, std::minstd_rand& random) const;
    StreamStatuses stream_statuses(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target,
                                   std::minstd_rand& random) const;
    // The hit points that the caster of a stream gets of those that it took.
    static int given_back(const SpellEffect& effect, int lost, std::minstd_rand& random);

    // What is left of damage, or of a time in milliseconds (1.5C `00418a10`, Steam `0041ec60`). `by_level` sets the
    // levels of the two against each other.
    int left_after_resistance(int amount, std::optional<data::DamageType> type, const SpellCaster& caster,
                              SpellTarget& target, bool by_level, std::minstd_rand& random) const;

private:
    int amount_at_distance(const SpellEffect& effect, const SpellCaster& caster, const SpellTarget& target, float apart,
                           int amount) const;
    SpellDamage strike(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target, int damage,
                       std::minstd_rand& random) const;
    int scale_by_difficulty(int damage, const SpellCaster& caster, const SpellTarget& target,
                            std::minstd_rand& random) const;
    int poison_of_level(int level, data::DamageType type, const SpellCaster& caster, SpellTarget& target,
                        std::minstd_rand& random) const;
    std::optional<Burning> burning(int damage, SpellTarget& target, std::minstd_rand& random) const;
    float seconds_frozen(int damage, bool one_target, SpellTarget& target, std::minstd_rand& random) const;

    CombatRules combat_rules_;
    bool steam_version_;
    std::array<SpellEffect, data::SpellTable::max_spells> effects_;
};

} // namespace odl::rules
