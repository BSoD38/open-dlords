#include "engine/rules/spell_book.h"

#include "engine/rules/combat.h"
#include "engine/rules/dice.h"
#include "engine/rules/inventory.h"
#include "engine/rules/steam_rules.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <set>

namespace odl::rules {

using data::Character;
using data::ItemRecord;
using data::Spell;
using data::SpellSchool;
using Carried = Character::Carried;

namespace {

constexpr std::uint16_t shadowlord = 140;
constexpr std::uint16_t divine_aura = 144;
// Steam: costs nothing and asks for nothing.
constexpr std::uint16_t rune_charge = 109;

struct Skills {
    // In the order of `SpellSchool`.
    std::array<int, 4> schools;
    int scribe;
    int channel;
    int alchemy;
    int spellfire;
    int shadow_lord;
    int drain_life;
};
constexpr Skills collectors_skills{{30, 31, 32, 33}, 35, 36, 37, 42, 44, 43};
constexpr Skills steam_skills{{18, 19, 20, 21}, 26, 24, 22, 44, 45, 41};

const Skills& skills_of(bool steam_version) { return steam_version ? steam_skills : collectors_skills; }

// The spells of creatures that an item gives a player count as Nether, but for one.
SpellSchool player_school(const Spell& spell) {
    return spell.number == divine_aura              ? SpellSchool::Celestial
           : spell.school >= SpellSchool::Creatures ? SpellSchool::Nether
                                                    : spell.school;
}

bool is_one_of(std::uint16_t spell, std::initializer_list<std::uint16_t> spells) {
    return std::ranges::find(spells, spell) != spells.end();
}

bool is_dead(const Character& character) { return character.hit_points <= 0; }

bool is_magic_weapon(const ItemRecord& item) {
    constexpr std::uint16_t takes_charges = 4;
    return item.category == ItemRecord::Weapon && item.ammunition_kind == takes_charges;
}

bool can_be_enchanted(const ItemRecord* weapon) {
    return weapon != nullptr && weapon->category == ItemRecord::Weapon && weapon->kind == 0 && weapon->blade_shape != 0;
}

void take_one(Character& character, std::size_t place) {
    if (--character.carried[place].amount <= 0) {
        character.carried.erase(character.carried.begin() + static_cast<std::ptrdiff_t>(place));
    }
}

std::optional<std::size_t> reagent_of(const Character& character, const data::ItemTable& items, std::uint8_t kind) {
    for (std::size_t place = 0; place < character.carried.size(); ++place) {
        const auto number = static_cast<std::size_t>(std::max(character.carried[place].item, 0));
        if (number > 0 && number <= items.count() && character.carried[place].amount > 0 &&
            items.item(number).category == ItemRecord::Reagent && items.item(number).kind == kind) {
            return place;
        }
    }
    return std::nullopt;
}

} // namespace

std::optional<SpellSchool> school_of(const ItemRecord& item) {
    switch (item.category) {
    case ItemRecord::ArcaneSpell: return SpellSchool::Arcane;
    case ItemRecord::Crystal: return SpellSchool::Celestial;
    case ItemRecord::NetherSpell: return SpellSchool::Nether;
    case ItemRecord::RuneSpell: return SpellSchool::Rune;
    default: return std::nullopt;
    }
}

const data::SpellRecipe* recipe_of(const std::vector<data::SpellRecipe>& recipes, std::uint16_t spell) {
    const auto recipe = std::ranges::find(recipes, spell, &data::SpellRecipe::spell);
    return recipe != recipes.end() ? &*recipe : nullptr;
}

const ItemRecord* SpellBook::record_of(const Carried& carried) const {
    const bool known = carried.item > 0 && static_cast<std::size_t>(carried.item) <= items_->count();
    return known ? &items_->item(static_cast<std::size_t>(carried.item)) : nullptr;
}

const Spell* SpellBook::spell_of(const Carried& carried) const {
    const auto* item = record_of(carried);
    if (item == nullptr) {
        return nullptr;
    }
    const bool belongs_in_book = school_of(*item) || item->category == ItemRecord::ClassAbility;
    if (steam_version_ && belongs_in_book && !carried.learned) {
        return nullptr;
    }
    switch (item->use_effect) {
    case ItemRecord::AttackSpell:
    case ItemRecord::EnchantHeldWeapon:
    case ItemRecord::OtherSpell:
    case ItemRecord::Revive: return spells_->find(item->use_parameter);
    default: return nullptr;
    }
}

int SpellBook::charges_of(const Carried& carried) const {
    const auto* item = record_of(carried);
    if (item == nullptr) {
        return 0;
    }
    const bool is_page_or_stone = item->category == ItemRecord::ArcaneSpell ||
                                  item->category == ItemRecord::Crystal || item->category == ItemRecord::Rune;
    if ((steam_version_ || !is_page_or_stone) && item->invoke != ItemRecord::by_charges && !is_magic_weapon(*item)) {
        return 0;
    }
    return std::max(carried.amount * static_cast<int>(item->quantity) - carried.spent, 0);
}

bool SpellBook::use_charge(Character& character, std::size_t place) const {
    if (charges_of(character.carried.at(place)) < 1) {
        return false;
    }
    ++character.carried[place].spent;
    return true;
}

int SpellBook::mana_for(const Character& character, const ItemRecord& item, const Spell& spell) const {
    return steam_version_ && item.invoke != ItemRecord::by_charges && school_of(item)
               ? steam::mana_cost(item.mana_cost, character.level, spell.level)
               : 0;
}

std::optional<std::size_t> SpellBook::reagent_for(const Character& character, const Spell& spell) const {
    const auto* recipe = recipe_of(spells_->reagents, spell.number);
    return recipe != nullptr && !recipe->parts.empty() ? reagent_of(character, *items_, recipe->parts.front().kind)
                                                       : std::nullopt;
}

std::optional<int> SpellBook::remaining_casts(const Character& character, const Carried& carried,
                                              const Spell& spell) const {
    const auto& item = *record_of(carried);
    if (item.invoke == ItemRecord::by_charges) {
        const int charges = charges_of(carried);
        // The Steam release asks for a charge and takes none.
        return steam_version_ && charges > 0 ? std::nullopt : std::optional(charges);
    }
    if (item.category == ItemRecord::Scroll || item.category == ItemRecord::Potion) {
        return carried.amount;
    }
    if (steam_version_) {
        if (item.category != ItemRecord::NetherSpell) {
            return std::nullopt;
        }
        const auto reagent = reagent_for(character, spell);
        return reagent ? character.carried[*reagent].amount : 0;
    }
    if (item.category == ItemRecord::RuneSpell) {
        const auto* recipe = recipe_of(spells_->stones, spell.number);
        std::optional<int> casts;
        for (const auto& [kind, amount] : recipe != nullptr ? recipe->parts : std::vector<data::SpellRecipe::Part>()) {
            int charges = 0;
            for (const auto& stone : character.carried) {
                const auto* record = record_of(stone);
                charges += record != nullptr && record->category == ItemRecord::Rune && record->kind == kind
                               ? charges_of(stone)
                               : 0;
            }
            const int charges_each = charges / std::max<int>(amount, 1);
            casts = std::min(casts.value_or(charges_each), charges_each);
        }
        return casts.value_or(0);
    }
    if (item.category == ItemRecord::Crystal) {
        return charges_of(carried) / std::max(static_cast<int>(item.charges_per_use), 1);
    }
    return item.category == ItemRecord::ArcaneSpell ? charges_of(carried) : carried.amount;
}

Refusal SpellBook::refusal_of(const Character& character, const Carried& carried, const CasterState& now) const {
    constexpr std::uint16_t resurrection = 91;
    const auto& item = *record_of(carried);
    const auto& spell = *spell_of(carried);
    // In the Steam release the check of a spell that attacks, which all of them are there, undoes these exceptions.
    const bool frees = !steam_version_ && is_one_of(spell.number, {85, 97});
    const bool revives = !steam_version_ && spell.number == resurrection;
    if (is_dead(character) && !revives) {
        return Refusal::Dead;
    }
    if (now.held && !frees) {
        return Refusal::Held;
    }
    if (now.busy && !is_dead(character) && !now.held) {
        return Refusal::Busy;
    }
    const bool by_school = school_of(item) && item.invoke != ItemRecord::by_charges;
    const bool attacks = item.use_effect == ItemRecord::AttackSpell;
    if (now.silenced && by_school) {
        return Refusal::Silenced;
    }
    if (now.ill && attacks) {
        return Refusal::Ill;
    }
    if (!steam_version_) {
        if (item.use_effect == ItemRecord::EnchantHeldWeapon && !can_be_enchanted(weapon_in_hand(character, *items_))) {
            return Refusal::NoWeapon;
        }
        if (remaining_casts(character, carried, spell).value_or(1) < 1) {
            return Refusal::NoCharge;
        }
        return now.silenced && attacks ? Refusal::Silenced : Refusal::None;
    }

    if (spell.number == rune_charge) {
        return now.on_cooldown ? Refusal::OnCooldown : Refusal::None;
    }
    if (item.invoke == ItemRecord::by_charges && item.category != ItemRecord::Special && !carried.worn) {
        return Refusal::NotWorn;
    }
    if (mana_for(character, item, spell) > character.mana) {
        return Refusal::NoMana;
    }
    if (remaining_casts(character, carried, spell).value_or(1) < 1) {
        return item.category == ItemRecord::NetherSpell ? Refusal::NoReagent : Refusal::NoCharge;
    }
    if (spell.number == sneak && now.in_combat) {
        return Refusal::InCombat;
    }
    if (carried.cooldown > 0.0F || now.on_cooldown) {
        return Refusal::OnCooldown;
    }
    if (is_one_of(spell.number, {7, 96, 107}) && !can_be_enchanted(melee_weapon_of(character, *items_))) {
        return Refusal::NoWeapon;
    }
    if (is_one_of(spell.number, {11, 12, 14, 34, 45, 63, 67, 77, 80, 84, 115, 122}) && !now.has_any_target) {
        return Refusal::NoTarget;
    }
    if (is_touch_spell(spell.number) && !now.target_in_reach) {
        return Refusal::OutOfReach;
    }
    const bool passes_silence = item.category == ItemRecord::Potion || is_one_of(spell.number, {129, 142, 143, sneak});
    return now.silenced && !passes_silence ? Refusal::Silenced : Refusal::None;
}

std::vector<SpellBook::Entry> SpellBook::entries(const Character& character, const CasterState& now) const {
    std::vector<Entry> entries;
    for (std::size_t place = 0; place < character.carried.size(); ++place) {
        const auto& carried = character.carried[place];
        if (const auto* spell = spell_of(carried); spell != nullptr) {
            entries.push_back({place, spell, remaining_casts(character, carried, *spell),
                               mana_for(character, *record_of(carried), *spell), refusal_of(character, carried, now)});
        }
    }
    return entries;
}

void SpellBook::take_stones(Character& character, std::uint16_t spell) const {
    const auto* recipe = recipe_of(spells_->stones, spell);
    if (recipe == nullptr) {
        return;
    }
    for (const auto& [kind, amount] : recipe->parts) {
        int asked = amount;
        for (auto& stone : character.carried) {
            const auto* record = record_of(stone);
            if (record != nullptr && record->category == ItemRecord::Rune && record->kind == kind) {
                const int taken = std::min(asked, charges_of(stone));
                stone.spent += taken;
                asked -= taken;
            }
        }
    }
}

Refusal SpellBook::cast(Character& character, std::size_t place, const CasterState& now,
                        std::minstd_rand& random) const {
    if (place >= character.carried.size() || spell_of(character.carried[place]) == nullptr) {
        return Refusal::NoCharge;
    }
    auto& carried = character.carried[place];
    const auto& item = *record_of(carried);
    const auto& spell = *spell_of(carried);
    const auto& skills = skills_of(steam_version_);
    const auto refusal = refusal_of(character, carried, now);
    const bool is_scroll_or_potion = item.category == ItemRecord::Scroll || item.category == ItemRecord::Potion;
    const bool by_school = school_of(item) && item.invoke != ItemRecord::by_charges;
    // These are asked once the cost is taken. The Steam release then gives all back but a scroll.
    const bool too_late = refusal == Refusal::Silenced && !by_school;
    const bool uses_up_scroll =
        steam_version_ && is_scroll_or_potion &&
        (refusal == Refusal::NoWeapon || refusal == Refusal::NoTarget || refusal == Refusal::OutOfReach);
    if (refusal != Refusal::None && !too_late && !uses_up_scroll) {
        return refusal;
    }

    if (!steam_version_) {
        if (item.category == ItemRecord::RuneSpell) {
            take_stones(character, spell.number);
        } else if (item.category == ItemRecord::Crystal) {
            carried.spent += static_cast<int>(item.charges_per_use);
        } else if (item.category == ItemRecord::ArcaneSpell || item.invoke == ItemRecord::by_charges) {
            ++carried.spent;
        } else if (item.category == ItemRecord::NetherSpell) {
            // The empty mixture stays in the pack.
            --carried.amount;
        } else {
            take_one(character, place);
        }
        return refusal;
    }

    if (!uses_up_scroll) {
        carried.cooldown = static_cast<float>(item.cooldown_ms) / 1000.0F;
    }
    if (is_scroll_or_potion) {
        const int scribe = skill_of(character, skills.scribe);
        const int chance = item.category == ItemRecord::Scroll && scribe > 0 ? (16 - scribe) * 5 : 100;
        if (below(random, 100) < chance) {
            take_one(character, place);
        }
        return refusal;
    }
    character.mana -= mana_for(character, item, spell);
    if (by_school && item.category == ItemRecord::NetherSpell) {
        const int alchemy = std::min(skill_of(character, skills.alchemy), 20);
        const auto percent = recipe_of(spells_->reagents, spell.number)->parts.front().amount;
        if (below(random, 100) < static_cast<int>(percent * std::pow(0.9, alchemy))) {
            take_one(character, *reagent_for(character, spell));
        }
    }
    return refusal;
}

void SpellBook::pass_time(Character& character, float seconds, const Rest& rest) const {
    const auto& skills = skills_of(steam_version_);
    const auto adds = [&](int heraldry, float share) { return has_heraldry(character, heraldry) ? share : 0.0F; };
    const auto level = [&](int skill) { return static_cast<float>(skill_of(character, skill)); };
    const float arcane_rate = 1.0F + adds(34, 0.1F) + adds(37, 0.05F) + 0.1F * level(skills.scribe);
    const float crystal_rate = 1.0F + adds(8, 0.1F) + adds(36, 0.05F) + 0.1F * level(skills.channel);
    for (auto& carried : character.carried) {
        const auto* item = record_of(carried);
        if (item == nullptr) {
            continue;
        }
        if (!rest.sneaking || item->category != ItemRecord::ClassAbility || item->use_parameter != sneak) {
            carried.cooldown = std::max(carried.cooldown - seconds, 0.0F);
        }
        const bool is_arcane = item->category == ItemRecord::ArcaneSpell;
        const bool is_crystal = item->category == ItemRecord::Crystal || item->category == ItemRecord::Rune;
        const bool is_rechargeable = steam_version_ ? is_magic_weapon(*item)
                                                    : is_arcane || is_crystal || is_magic_weapon(*item) ||
                                                     item->invoke == ItemRecord::by_charges;
        if (!is_rechargeable || item->recharge_seconds <= 0.0F) {
            continue;
        }
        const float rate = steam_version_                      ? 1.0F
                           : is_arcane                          ? arcane_rate
                           : is_crystal                       ? crystal_rate
                           : item->use_parameter == shadowlord ? 1.0F + 0.1F * level(skills.shadow_lord)
                                                               : 1.0F;
        carried.recharging += seconds * rate;
        const float back = std::floor(carried.recharging / item->recharge_seconds);
        carried.recharging -= back * item->recharge_seconds;
        carried.spent = std::max(carried.spent - static_cast<int>(back), 0);
    }
    if (!steam_version_) {
        return;
    }
    if (is_dead(character) || rest.casting) {
        character.mana_clock = 0;
        return;
    }
    character.mana_clock += seconds;
    float rate = static_cast<float>(character.level + attribute_in_use(character, data::Intellect)) / 5.0F;
    rate *= rest.in_camp ? 5.0F : 1.0F;
    rate /= rest.in_combat ? 5.0F : 1.0F;
    rate *= has_heraldry(character, 34) || has_heraldry(character, 8) ? 1.1F : 1.0F;
    rate *= has_heraldry(character, 37) || has_heraldry(character, 36) ? 1.05F : 1.0F;
    rate *= 1.0F + level(skills.channel) / 20.0F;
    if (const int points = static_cast<int>(rate * character.mana_clock); points > 0) {
        // The original takes points × rate off the clock, not points / rate.
        character.mana_clock = std::max(character.mana_clock - static_cast<float>(points) * rate, 0.0F);
        character.mana =
            std::min(character.mana + points, std::max(character.mana, CombatRules(true).max_mana(character)));
    }
}

int SpellBook::max_mixtures(const Character& character, const data::SpellRecipe& recipe) const {
    if (steam_version_ || recipe.parts.empty()) {
        return 0;
    }
    std::optional<int> max_count;
    for (const auto& part : recipe.parts) {
        const auto place = reagent_of(character, *items_, part.kind);
        const auto asked = std::ranges::count(recipe.parts, part.kind, &data::SpellRecipe::Part::kind);
        const int affordable_count = place ? character.carried[*place].amount / static_cast<int>(asked) : 0;
        max_count = std::min(max_count.value_or(affordable_count), affordable_count);
    }
    return *max_count;
}

const data::SpellRecipe* SpellBook::recipe_from(const Character& character,
                                                std::span<const std::int32_t> reagents) const {
    std::set<std::uint16_t> chosen;
    for (const auto item : reagents) {
        if (const auto* record = record_of({item}); record != nullptr) {
            chosen.insert(record->kind);
        }
    }
    const auto found = std::ranges::find_if(spells_->reagents, [&](const data::SpellRecipe& recipe) {
        std::set<std::uint16_t> asked;
        std::ranges::transform(recipe.parts, std::inserter(asked, asked.end()), &data::SpellRecipe::Part::kind);
        return asked == chosen && max_mixtures(character, recipe) > 0;
    });
    return found != spells_->reagents.end() ? &*found : nullptr;
}

void SpellBook::mix(Character& character, const data::SpellRecipe& recipe, int amount) const {
    if (amount < 1 || amount > max_mixtures(character, recipe)) {
        return;
    }
    for (const auto& part : recipe.parts) {
        const auto place = *reagent_of(character, *items_, part.kind);
        character.carried[place].amount -= amount - 1;
        take_one(character, place);
    }
    character.give(recipe.item, amount);
}

bool SpellBook::can_learn(const Character& character, std::int32_t item) const {
    const auto* record = record_of({item});
    const bool known = std::ranges::any_of(
        character.carried, [&](const Carried& carried) { return carried.learned && carried.item == item; });
    if (!steam_version_ || record == nullptr || known) {
        return false;
    }
    if (record->category != ItemRecord::ClassAbility) {
        const auto school = school_of(*record);
        const auto* spell = spells_->find(record->use_parameter);
        if (!school || spell == nullptr || spell->learned_at_level > character.level ||
            skill_of(character, steam_skills.schools[static_cast<std::size_t>(*school)]) < 1) {
            return false;
        }
    }
    return true;
}

bool SpellBook::learn(Character& character, std::int32_t item) const {
    const bool can = can_learn(character, item);
    if (can) {
        character.carried.push_back({.item = item, .learned = true});
    }
    return can;
}

bool SpellBook::learn_from(Character& character, std::size_t place) const {
    if (place >= character.carried.size() || !learn(character, character.carried[place].item)) {
        return false;
    }
    character.carried.erase(character.carried.begin() + static_cast<std::ptrdiff_t>(place));
    return true;
}

void SpellBook::learn_kit_spells(Character& character) const {
    for (std::size_t place = 0; place < character.carried.size();) {
        place += learn_from(character, place) ? 0 : 1;
    }
}

std::vector<std::int32_t> SpellBook::learn_level_spells(Character& character) const {
    // By the first class, from 1: Fighter, Mage, Adept, Rogue.
    constexpr std::array categories{ItemRecord::RuneSpell, ItemRecord::ArcaneSpell, ItemRecord::Crystal,
                                    ItemRecord::NetherSpell};
    const auto first_class = static_cast<std::size_t>(std::max<int>(character.classes.front(), 0));
    std::vector<std::int32_t> taught;
    if (!steam_version_ || first_class < 1 || first_class > categories.size()) {
        return taught;
    }
    const auto category = categories[first_class - 1];
    for (std::size_t number = 1; number <= items_->count(); ++number) {
        const auto& item = items_->item(number);
        const auto* spell = item.category == category ? spells_->find(item.use_parameter) : nullptr;
        if (spell == nullptr || spell->level < 1 || spell->learned_at_level > character.level) {
            continue;
        }
        const bool known = std::ranges::any_of(character.carried, [&](const Carried& carried) {
            const auto* own = carried.learned ? record_of(carried) : nullptr;
            return own != nullptr && own->category == category && own->use_parameter == item.use_parameter;
        });
        if (known) {
            continue;
        }
        // A spell that the player has no skill for goes into the pack, again at every level.
        if (!learn(character, static_cast<std::int32_t>(number))) {
            character.give(static_cast<std::int32_t>(number));
        }
        taught.push_back(static_cast<std::int32_t>(number));
    }
    return taught;
}

int SpellBook::skill_for(const Spell& spell) const {
    const auto& skills = skills_of(steam_version_);
    return spell.number == shadowlord ? skills.shadow_lord
                                      : skills.schools[static_cast<std::size_t>(player_school(spell))];
}

SpellPower SpellBook::power(const Character& character, const Spell& spell) const {
    const auto& skills = skills_of(steam_version_);
    const auto school = player_school(spell);
    const bool is_shadow_lord = spell.number == shadowlord;

    struct Favour {
        int heraldry;
        SpellSchool school;
        float share;
    };
    using enum SpellSchool;
    constexpr std::array favours{
        Favour{1, Arcane, 0.1F},     Favour{23, Arcane, 0.15F},    Favour{30, Arcane, 0.15F},
        Favour{37, Arcane, 0.05F},   Favour{2, Celestial, 0.1F},   Favour{24, Celestial, 0.15F},
        Favour{36, Celestial, 0.05F}, Favour{15, Nether, 0.1F},    Favour{22, Nether, 0.15F},
        Favour{23, Nether, 0.15F},   Favour{27, Nether, 0.15F},    Favour{30, Nether, 0.15F},
        Favour{7, Rune, 0.1F},       Favour{20, Rune, 0.15F},
    };
    constexpr int all_schools_heraldry = 33;
    float heraldries = has_heraldry(character, all_schools_heraldry) ? 0.1F : 0.0F;
    for (const auto& favour : favours) {
        heraldries += !is_shadow_lord && favour.school == school && has_heraldry(character, favour.heraldry)
                          ? favour.share
                          : 0.0F;
    }
    return {.is_player = true,
            .level = character.level,
            .skill = skill_of(character, skill_for(spell)),
            .heraldries = heraldries,
            .spellfire = skill_of(character, skills.spellfire),
            .shortfall = CombatRules(steam_version_).shortfall_of_gear(character, *items_),
            .drain_life = skill_of(character, skills.drain_life),
            .healer = has_heraldry(character, 16)};
}

} // namespace odl::rules
