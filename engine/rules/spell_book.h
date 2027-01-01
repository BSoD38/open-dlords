#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"
#include "engine/data/spell_table.h"
#include "engine/rules/spell_power.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

// What a player character can cast, what a cast takes and how that comes back (docs/systems/spells.md).
namespace odl::rules {

// The number of the spell Sneak.
inline constexpr std::uint16_t sneak = 145;
// Steam: the spells that reach only a target near enough to touch (`004f9ed0`).
constexpr bool is_a_touch(std::uint16_t spell) { return spell == 45 || spell == 115 || spell == 122; }

// Why a player cannot cast.
enum class Refusal : std::uint8_t {
    None,
    Dead,
    Held,
    Busy,
    Silenced,
    Ill,
    NotWorn,
    NoCharge,
    NoMana,
    NoReagent,
    NoWeapon,
    NoTarget,
    OutOfReach,
    OnCooldown,
    // The player has dealt or taken a hit in the last 5 seconds, and cannot sneak.
    InCombat,
    // Charge from a quick slot of the Steam version without a target. The player is told of it, with no sound.
    NeedsTarget,
};

// What bears on a cast besides the player's sheet.
struct CasterState {
    // Asleep, paralysed, frozen or in vines.
    bool held = false;
    bool silenced = false;
    bool ill = false;
    // The player is in another action or cast.
    bool busy = false;
    // Steam: the player is within a second of its last cast, or damage can still delay that cast.
    bool on_cooldown = false;
    // Within 5 seconds of a hit dealt or taken.
    bool in_combat = false;
    // The creature that the player aims at, or else the enemy ahead of it.
    bool has_a_target = true;
    // The target is near enough to touch.
    bool target_in_reach = true;
};

// The school of a page, a crystal, a mixture or a rune spell, by its category. Empty for any other item.
std::optional<data::SpellSchool> school_of(const data::ItemRecord& item);
// What a spell takes, from one of the lists of `data::SpellTable`. Null when it is not in there.
const data::SpellRecipe* recipe_of(const std::vector<data::SpellRecipe>& recipes, std::uint16_t spell);

class SpellBook {
public:
    // `items` and `spells` have to outlive this object.
    SpellBook(bool steam_version, const data::ItemTable& items, const data::SpellTable& spells)
        : steam_version_(steam_version), items_(&items), spells_(&spells) {}

    struct Entry {
        // Index in `Character::carried`.
        std::size_t place = 0;
        const data::Spell* spell = nullptr;
        // The charges, mixtures, scrolls or reagents that the player has, counted in casts. Empty when nothing but mana
        // limits the spell.
        std::optional<int> casts;
        int mana = 0;
        Refusal refusal = Refusal::None;
    };
    // Every spell that the player has, in the order of what it carries.
    std::vector<Entry> entries(const data::Character& character, const CasterState& now) const;
    // Null for an item without a spell. The Steam release casts a page, a crystal, a mixture or a rune from the book
    // only.
    const data::Spell* spell_of(const data::Character::Carried& carried) const;

    // Takes what the cast costs. When the result is not `None`, no cast begins: the player keeps everything, except
    // that a scroll or ring can be used for nothing (1.5C `00424070` and `00422e30`, Steam `00435460` and `00433a50`).
    Refusal cast(data::Character& character, std::size_t place, const CasterState& now, std::minstd_rand& random) const;

    // The charges of a page, a crystal, a stone, a magic weapon or a worn item with a spell. A crystal has 100 and more
    // of them for one cast.
    int charges_of(const data::Character::Carried& carried) const;
    // How many casts what the player carries still pays for, of the spell in `carried`, as `Entry::casts`. For the
    // Steam version's nether spells that is the first stack of the reagent, and for rune spells the stones.
    std::optional<int> casts_left(const data::Character& character, const data::Character::Carried& carried,
                                  const data::Spell& spell) const;
    // A shot of a magic weapon takes one (1.5C `0042bd10`, Steam `00437a40`). Returns false when none is left.
    bool take_a_charge(data::Character& character, std::size_t place) const;

    struct Rest {
        bool in_camp = false;
        bool in_combat = false;
        bool casting = false;
        // The cooldown of Sneak waits for the end of it.
        bool sneaking = false;
    };
    // Charges, mana and cooldowns come back (1.5C `004386c0`, Steam `00444e80`).
    void pass_time(data::Character& character, float seconds, const Rest& rest) const;

    // How many of the recipe's mixture the player's reagents make. 0 in the Steam release, which mixes nothing.
    int max_mixtures(const data::Character& character, const data::SpellRecipe& recipe) const;
    // The recipe of a mixture whose reagents are of the kinds of these items and no others, when the player has enough
    // of each for one. Null for none (1.5C `004dc9e0`).
    const data::SpellRecipe* recipe_from(const data::Character& character, std::span<const std::int32_t> reagents) const;
    // Makes `amount` of it, or nothing when that is more than `max_mixtures` (1.5C `004dc8d0`).
    void mix(data::Character& character, const data::SpellRecipe& recipe, int amount) const;

    // Puts the spell or ability of a page, a crystal, a mixture, a rune or a class item into the book of a player that
    // can learn it. Returns false when it cannot, and always in the Collector's Edition (Steam `0052cb50`).
    bool learn(data::Character& character, std::int32_t item) const;
    bool can_learn(const data::Character& character, std::int32_t item) const;
    // The same with an item of the pack, which is then gone from it.
    bool learn_from(data::Character& character, std::size_t place) const;
    // What a new character learns from its kit.
    void learn_the_kit(data::Character& character) const;
    // What a player's first class teaches it when it gains a level (Steam `004fd460`). Returns the items of the spells.
    std::vector<std::int32_t> learn_of_the_level(data::Character& character) const;

    // The number of the skill that the spell scales with.
    int skill_for(const data::Spell& spell) const;
    SpellPower power(const data::Character& character, const data::Spell& spell) const;

private:
    const data::ItemRecord* record_of(const data::Character::Carried& carried) const;
    int mana_for(const data::Character& character, const data::ItemRecord& item, const data::Spell& spell) const;
    std::optional<std::size_t> reagent_for(const data::Character& character, const data::Spell& spell) const;
    Refusal refusal_of(const data::Character& character, const data::Character::Carried& carried,
                       const CasterState& now) const;
    void take_stones(data::Character& character, std::uint16_t spell) const;

    bool steam_version_;
    const data::ItemTable* items_;
    const data::SpellTable* spells_;
};

} // namespace odl::rules
