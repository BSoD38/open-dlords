#pragma once

#include "engine/data/spell_table.h"
#include "engine/formats/data_tables.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <vector>

// How a spell is cast, from the choice of a creature until its missiles leave (docs/systems/spells.md and
// docs/systems/effects/launching.md, "Spells"). Times are in seconds from the start of the cast.
namespace odl::rules {

// A missile that leaves the caster, or the spell itself when it works without a missile. Without a spell it is its
// sound alone.
struct Launch {
    enum class At : std::uint8_t {
        Target,
        Caster,
        // The target if it is on the caster's side, else the caster.
        Friend,
        // The target, or for a player character without one the nearest enemy ahead of it.
        Enemy,
    };

    // The effect kind of the missile. 0: the spell works without a missile.
    int effect = 0;
    // The spell that the missile carries. It is not always the spell that is cast.
    std::uint16_t spell = 0;
    float after = 0;
    At at = At::Target;
    // The socket of the caster's body that the missile starts at. Nothing: at the caster, or at its weapon for
    // `cast_of_a_weapon`.
    std::optional<int> socket{};
    // Added to the yaw of the aim, in units of angle (1024 to a turn).
    float turn = 0;
    // The launch waits until `Cast::held_for` is over, however often damage has delayed that.
    bool held = false;
    // What is heard at the caster as it leaves, a number of MONSOUND.DAT. 0 for nothing.
    int sound = 0;

    bool operator==(const Launch&) const = default;
};

// An emitter on a hand of the caster.
struct HandEmitter {
    int kind = 0;
    // The effect textures that replace those of the kind. -1 keeps the kind's.
    std::array<int, 2> textures{-1, -1};
    int socket = 0;
    float until = 0;
    // The second hand of a cast makes no sound.
    bool silent = false;

    bool operator==(const HandEmitter&) const = default;
};

struct Cast {
    std::vector<Launch> launches{};
    std::vector<HandEmitter> emitters{};
    // The action that the caster plays and the speed of its animation. Without an action the caster stands.
    std::optional<std::size_t> action{};
    float rate = 1;
    // The caster cannot walk for this long.
    float busy = 0;
    // The caster cannot attack or cast again for this long.
    float ready_after = 0;
    // Steam only, 0 when damage cannot delay the cast. While it runs, damage delays the cast (`put_off`) and does not
    // stagger the caster.
    float held_for = 0;
    // Steam only. For this long, damage does not stagger the caster and the caster cannot start another cast.
    float steady_for = 0;
    // Collector's Edition only. What the caster is heard with as the cast starts, as `Launch::sound`.
    int sound = 0;

    bool operator==(const Cast&) const = default;
};

// Steam `00424440`: `Cast::steady_for` of a cast that launches something.
inline constexpr float steady_after_a_launch = 1.0F;

struct Caster {
    bool steam_version = false;
    bool is_player = false;
    std::size_t body_type = 0;
    // The caster is a creature with `MonsterRecord::LandsAndFlies` that is in the air now.
    bool flies = false;
    // A silenced caster launches nothing but a breath.
    bool silenced = false;
    // Steam: the player casts with an item of `ItemRecord::Potion`.
    bool drinks_a_potion = false;
    // For a player, `ItemRecord::use_time_ms` of the item that holds the spell. For a creature, `Spell::cast_time_ms`
    // plus the delay of its record by its strength (`CombatRules::attack_delay` less the 500 ms of an attack).
    int time_ms = 0;
    // Collector's Edition: the levels that the skill of a player, or a third of the level of a creature, is above the
    // level of the spell, times the multiplier of the school (docs/systems/spells.md, "How a spell scales").
    float levels_above = 0;
    // The player has status Quickened (Collector's Edition) or status Flash (Steam).
    bool quick = false;
};

// The cast of a creature, or of a player character with an item of `ItemRecord::AttackSpell` (1.5C `00422e30` and
// `00421550`, Steam `00433a50` and `00431e40`).
Cast cast_of(const data::Spell& spell, const Caster& caster, std::minstd_rand& random);
// The cast of a player character with an item of `ItemRecord::OtherSpell`, which only the Collector's Edition has
// (`00424070`). Its time is the use time of the item, whatever the skill and the statuses of the player. Nothing for a
// spell that such an item cannot cast: the item still loses its charge.
std::optional<Cast> invoked_cast_of(const data::Spell& spell, const Caster& player);
// The shot of a weapon that shoots magic (1.5C `0042bd10`, Steam `00437a40`). `number`: 4 to 12, the
// `ItemRecord::charge_type` of the weapon. Nothing for another number. `Caster::time_ms` is the use time of the weapon,
// or 200 for a weapon without a kind of ammunition, plus the delay between the attacks of the caster.
std::optional<Cast> cast_of_a_weapon(int number, const Caster& caster);

// Steam: how much longer `Cast::held_for` runs after damage (`00427b00`). `times`: how many times damage has already
// delayed this cast.
float put_off(float held_for, int damage, int max_hit_points, int times);

// How the missile of a spell is aimed (1.5C `0044ae80`, Steam `0045d0a0`): from 0.75 of the caster's height at 0.75 of
// the target's height, when the missile leaves. Distances are in world units.
struct SpellAim {
    // The aim starts this far in front of the caster. The missile itself starts at `Launch::socket`.
    float starts_ahead = 0;
    // Without a target, a creature aims this far along its heading, and a player this far along its view direction.
    float without_a_target = 0;
    // The place that is aimed at is moved this much nearer, after the turn and the stray.
    float nearer = 0;
    bool strays = false;
};
constexpr SpellAim aim_of_a_spell(bool is_player, bool steam_version) {
    return is_player ? SpellAim{.without_a_target = steam_version ? 65536.0F : 49152.0F, .nearer = 512.0F}
                     : SpellAim{.starts_ahead = 128.0F, .without_a_target = 16384.0F, .strays = true};
}
// How far the aim of a creature misses a target at this distance, along each of the two axes of the ground.
std::array<float, 2> stray_of_a_spell(float distance, std::minstd_rand& random);

// The actions that a player character can cast with, whatever the spell.
std::set<std::size_t> cast_actions_of_a_player();
// The same for the spells of a creature.
std::set<std::size_t> cast_actions_of(const formats::MonsterRecord& kind, const data::SpellTable& spells,
                                      Caster creature);

// What a creature has left to cast with, by the number of the school. It starts as `MonsterRecord::magic`.
using SpellPool = std::array<std::uint16_t, formats::MonsterRecord::magic_kinds>;
// The seconds between two calls of `give_back`. One clock runs for all creatures.
inline constexpr float seconds_to_give_back = 15.0F;
void give_back(SpellPool& pool, const formats::MonsterRecord& kind);
bool can_pay(const SpellPool& pool, const data::Spell& spell);
void pay(SpellPool& pool, const data::Spell& spell);

// Steam: a creature that casts one of these spells casts none of them for `shared_cooldown`.
bool has_shared_cooldown(std::uint16_t spell);
inline constexpr float shared_cooldown = 20.0F;

// The sound of whoever a spell damages: this or the next number of MONSOUND.DAT, at even odds.
inline constexpr int spell_hit_sound = 478;

// What a creature with a target knows when it chooses what to do.
struct SpellSituation {
    bool steam_version = false;
    // The index of its monster record.
    std::size_t kind = 0;
    // The distance to its target in world units.
    float distance = 0;
    // No wall crosses the line to its target, and nothing but the target and the player is within 512 world units of
    // the line.
    bool clear_line = false;
    // Someone on its side has a `need_of_healing`. For `blessed_spirit`: a player character has lost hit points.
    bool someone_is_hurt = false;
    // How many of the creatures that it has summoned are alive.
    int summoned = 0;
    bool silenced = false;
    // Steam: it cast a spell that `has_shared_cooldown` in the last `shared_cooldown`.
    bool on_shared_cooldown = false;
};

// The record of a creature that heals the player character that summoned it, and fights nobody.
inline constexpr std::uint16_t blessed_spirit = 736;

struct ChosenSpell {
    std::uint16_t spell = 0;
    // It casts the spell on who is hurt: the one with the highest `need_of_healing`, or for `blessed_spirit` the
    // player character that has lost the most hit points. Otherwise on its target.
    bool on_who_is_hurt = false;

    bool operator==(const ChosenSpell&) const = default;
};

// The spell that a creature casts now, if any (1.5C `00429dc0` and `004194a0`, Steam `00435ac0` and `00426b00`). It
// comes after the chance to steal, and before the chances to raise a shield and to strike. The game asks at every tick
// that the creature is ready to attack.
std::optional<ChosenSpell> next_spell(const formats::MonsterRecord& kind, const data::SpellTable& spells,
                                      const SpellPool& pool, const SpellSituation& situation,
                                      std::minstd_rand& random);

// How much one with these hit points needs healing (1.5C `00495390`, Steam `004aac80`). 0 for the dead and the unhurt.
// A creature heals within 8,192 world units and looks first within 288 units of angle of its heading, itself included.
float need_of_healing(int hit_points, int max_hit_points);

} // namespace odl::rules
