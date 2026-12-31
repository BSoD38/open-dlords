#include "engine/rules/item_description.h"

#include "engine/rules/combat.h"
#include "engine/rules/inventory.h"
#include "engine/rules/item_quality.h"
#include "engine/rules/spell_book.h"
#include "engine/rules/steam_rules.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <string_view>
#include <utility>

namespace odl::rules {

using data::Character;
using data::ItemMake;
using data::ItemRecord;
using data::Spell;
using Carried = Character::Carried;
using Kind = DescriptionLine::Kind;
using Names = ItemDescriptions::Names;

namespace {

// Numbers in D6STRING.DAT. A plural is the first of a list.
enum String : std::uint32_t {
    AttributeNames = 1100,
    WordsOfAFind = 1200,
    CreatureTypes = 1600,
    SkillNames = 1800,
    StrikeEffects = 4650,
    ChargeNames = 4700,
    HitEffects = 4750,
    WeaponKinds = 4800,
    ArmourKinds = 4850,
    JewelleryKinds = 4900,
    Categories = 4950,
    Charges = 5017,
    Spellbook = 5018,
    CelestialCrystal = 5019,
    NetherSpell = 5020,
    Quantity = 5021,
    NetherKatal = 5022,
    RuneSpell = 5023,
    RuneStone = 5024,
    ManaOf = 5025,
    Damage = 5026,
    Range = 5028,
    Skill = 5029,
    ProVersus = 5030,
    Armour = 5031,
    Shield = 5032,
    BeltArmour = 5033,
    AddedArmour = 5034,
    SpecialItem = 5035,
    Level = 5036,
    SpecialTool = 5037,
    ToolQuantity = 5038,
    SpecialMessage = 5039,
    Strike = 5040,
    DamagePercent = 5041,
    Parry = 5042,
    // In percent in the Steam version.
    Speed = 5043,
    Influence = 5044,
    Strength = 5045,
    Penalty = 5046,
    Damaged = 5047,
    Price = 5048,
    Regeneration = 5152,
    LevelAndName = 5159,
    UnknownDamage = 5163,
    UnknownRange = 5164,
    UnknownLevelAndName = 5165,
    UnknownArmour = 5166,
    UnknownShield = 5167,
    Invoke = 5173,
    Special = 5174,
    CurePoison = 5175,
    PoisonStrength = 5176,
    UnknownDamaged = 5177,
    Mana = 5239,
    // By `data::SpellSchool`.
    MagicRequired = 5246,
    ClickToLearn = 5250,
    LevelRequired = 5251,
    Required = 5252,
    Critical = 5253,
    Power = 5254,
    WornToInvoke = 5275,
    ClickToRead = 5288,
    SpellNames = 9000,
    ReagentNames = 9200,
    StoneNames = 9250,
    ResistanceNames = 9900,
};
// By `data::SpellSchool`.
constexpr std::array school_items{Spellbook, CelestialCrystal, NetherSpell, RuneSpell};

std::string text_of(const Names& names, std::uint32_t number) {
    const auto found = names.find(number);
    return found != names.end() ? found->second : "#" + std::to_string(number);
}

// Puts the values at the places %d, %s and %c of the text, in their order.
std::string filled(std::string_view text, std::initializer_list<std::string_view> values) {
    constexpr std::string_view letters = "dsc";
    std::string whole;
    const auto* value = values.begin();
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool is_a_place =
            text[i] == '%' && i + 1 < text.size() && letters.find(text[i + 1]) != std::string_view::npos;
        if (!is_a_place) {
            whole += text[i];
            continue;
        }
        ++i;
        whole += value != values.end() ? *value++ : std::string_view();
    }
    return whole;
}

std::string of_most(int left, int most) { return std::to_string(left) + '/' + std::to_string(most); }

// The words around the name of a find, as places in the list `WordsOfAFind`. 0 for none (Steam `004fbcc0`).
int word_before(const ItemMake& make) {
    constexpr int superior = 16;
    if (make.grade < 6) {
        return make.grade > 2 && make.quality == 4 ? superior : 0;
    }
    return 5 * std::clamp(make.quality - 3, 0, 2) + std::clamp(make.grade - 4, 1, 5);
}

int word_after(const ItemMake& make) {
    constexpr int of_a_bonus = 26;
    constexpr int of_a_pair = 41;
    constexpr int of_a_resistance = 36;
    constexpr int last_resistance = 20;
    int resistance = 0;
    int other = 0;
    bool other_goes_first = false;
    std::vector<int> attributes;
    for (const auto& [kind, amount] : make.bonuses) {
        if (kind >= 1 && kind < armour_bonus) {
            attributes.push_back(kind);
        } else if (kind >= armour_bonus && kind <= influence_bonus) {
            other = kind;
            other_goes_first = other_goes_first || (kind != armour_bonus && kind != damage_bonus);
        } else if (kind > influence_bonus && kind <= last_resistance) {
            resistance = kind;
        }
    }
    if (resistance > 0) {
        return of_a_resistance + resistance;
    }
    if (attributes.size() > 1) {
        // The pairs of the first five are in the order 1 and 2, 1 and 3, to 4 and 5. The game finds none that starts
        // with the fifth.
        const auto [low, high] = std::minmax(attributes[0], attributes[1]);
        const bool has_a_word = attributes[0] < 5 && high < 6 && low != high;
        return has_a_word ? of_a_pair + (low - 1) * (10 - low) / 2 + high - low - 1 : 0;
    }
    if (other > 0 && (other_goes_first || attributes.empty())) {
        return of_a_bonus + other;
    }
    return attributes.empty() ? 0 : of_a_bonus + attributes.front();
}

std::uint32_t string_of_kind(const ItemRecord& item) {
    switch (item.category) {
    case ItemRecord::Weapon: return WeaponKinds + item.kind;
    case ItemRecord::Armour: return ArmourKinds + item.kind;
    case ItemRecord::Jewellery: return JewelleryKinds + item.kind;
    default: return Categories + item.category;
    }
}

Kind kind_of_name(int quality) {
    switch (quality) {
    case 1: return Kind::NameOfQuality1;
    case 3: return Kind::NameOfQuality3;
    case 4: return Kind::NameOfQuality4;
    case 5: return Kind::NameOfQuality5;
    default: return Kind::Name;
    }
}

bool counts_as_identified(const ItemRecord& item, bool identified, bool steam_version) {
    return identified ||
           (item.identify_level == 0 && !(steam_version && item.quality == ItemRecord::rolled_quality));
}

const ItemRecord* record_of(const data::ItemTable& items, std::int32_t number) {
    return number > 0 && static_cast<std::size_t>(number) <= items.count()
               ? &items.item(static_cast<std::size_t>(number))
               : nullptr;
}

// Writes the lines under the name of one item.
class Writer {
public:
    Writer(bool steam_version, const data::ItemTable& items, const data::SpellTable& spells, const Names& strings,
           const Character& character, const Carried& carried, const ItemRecord& item, bool identified)
        : steam_version_(steam_version), items_(items), spells_(spells), strings_(strings), character_(character),
          carried_(carried), item_(item), identified_(identified), spell_(spells.find(item.use_parameter)),
          book_(steam_version, items, spells), rules_(steam_version) {}

    std::vector<DescriptionLine> lines() && {
        steam_version_ ? steam_lines() : collectors_lines();
        return std::move(lines_);
    }

private:
    std::string text(std::uint32_t number) const { return text_of(strings_, number); }
    void add(std::string text, Kind kind = Kind::Plain) { lines_.push_back({std::move(text), kind}); }
    void add(String string, Kind kind = Kind::Plain) { add(text(string), kind); }
    void add(String string, std::initializer_list<std::string_view> values, Kind kind = Kind::Plain) {
        add(filled(text(string), values), kind);
    }
    void add_number(String string, int number) { add(string, {std::to_string(number)}); }
    // Some of the strings have a place for the percent sign.
    void add_signed(String string, int number) {
        add(string, {number < 0 ? "" : "+", std::to_string(number), "%"});
    }
    void add_bonus(String string, int number) {
        if (number != 0) {
            add_signed(string, number);
        }
    }
    // For the strings that are a word alone.
    void add_count(String string, const std::string& count) { add(text(string) + ": " + count); }

    void collectors_lines() {
        switch (item_.category) {
        case ItemRecord::Special:
        case ItemRecord::Key:
            add(SpecialItem);
            invoke();
            break;
        case ItemRecord::Weapon: weapon(); break;
        case ItemRecord::Ammunition:
            invoke();
            damage(item_);
            break;
        case ItemRecord::Armour: rating(Armour, UnknownArmour); break;
        case ItemRecord::Shield: rating(Shield, UnknownShield); break;
        case ItemRecord::Jewellery:
            if (is_piece_of_armour(item_, steam_version_)) {
                rating(BeltArmour, UnknownArmour);
            } else {
                invoke();
                if (item_.armour_bonus != 0) {
                    identified_ ? add_signed(AddedArmour, item_.armour_bonus) : add(UnknownArmour);
                }
            }
            if (const int left = book_.charges_of(carried_); left > 0) {
                add_count(Charges, std::to_string(left));
            }
            break;
        case ItemRecord::ArcaneSpell:
        case ItemRecord::Potion:
        case ItemRecord::Scroll:
        case ItemRecord::Reagent:
        case ItemRecord::Rune:
        case ItemRecord::Crystal:
        case ItemRecord::NetherSpell:
        case ItemRecord::RuneSpell: collectors_spell(); break;
        case ItemRecord::Letter:
            add(SpecialMessage);
            invoke();
            break;
        case ItemRecord::Tool: tool(1); break;
        default: break;
        }
        if (identified_) {
            regeneration();
            for (std::size_t i = 0; i < item_.resistances.size(); ++i) {
                if (item_.resistances[i] != 0) {
                    add(text(ResistanceNames + static_cast<std::uint32_t>(i)) + ": " +
                        std::to_string(item_.resistances[i]) + '%');
                }
            }
            add_bonus(Strike, item_.strike_bonus);
            add_bonus(DamagePercent, item_.damage_bonus_percent);
            add_bonus(Parry, item_.parry_bonus);
            add_bonus(Speed, -item_.attack_delay);
            add_bonus(Influence, item_.influence_bonus);
            if (item_.required_strength > 0) {
                add_number(Strength, item_.required_strength);
            }
            if (const int missing = shortfall(item_, character_); missing > 0) {
                add_number(Penalty, -missing);
            }
        }
        const bool counts_charges = item_.category == ItemRecord::ArcaneSpell ||
                                    item_.category == ItemRecord::Crystal || item_.category == ItemRecord::Rune;
        if (!counts_charges) {
            wear();
        }
    }

    void steam_lines() {
        if (item_.category == ItemRecord::Gold) {
            return;
        }
        bool can_be_learned = false;
        switch (item_.category) {
        case ItemRecord::Special:
        case ItemRecord::Key:
            add(SpecialItem);
            invoke();
            break;
        case ItemRecord::Weapon: weapon(); break;
        case ItemRecord::Ammunition:
            invoke();
            damage(item_);
            break;
        case ItemRecord::Armour:
        case ItemRecord::Shield:
            skill();
            invoke();
            wear();
            break;
        case ItemRecord::Jewellery:
            if (is_piece_of_armour(item_, steam_version_)) {
                skill();
            }
            invoke();
            break;
        case ItemRecord::ArcaneSpell:
        case ItemRecord::Crystal:
        case ItemRecord::NetherSpell:
        case ItemRecord::RuneSpell: can_be_learned = steam_spell(); break;
        case ItemRecord::Reagent: add(NetherKatal); [[fallthrough]];
        case ItemRecord::Potion:
        case ItemRecord::Scroll: add_count(Quantity, std::to_string(carried_.amount)); break;
        case ItemRecord::Rune: add(RuneStone); break;
        case ItemRecord::Letter:
            add(ClickToRead, Kind::Hint);
            invoke();
            break;
        case ItemRecord::Tool: tool(2); break;
        default: break;
        }
        if (identified_) {
            steam_bonuses();
        } else if (item_.category == ItemRecord::Armour) {
            add(UnknownArmour);
        } else if (item_.category == ItemRecord::Shield) {
            add(UnknownShield);
        }
        if (can_be_learned) {
            add(ClickToLearn, Kind::Hint);
        }
        if (item_.value > 0) {
            const auto price = std::uint64_t{item_.value} * static_cast<unsigned>(grade_of(item_, carried_.make));
            add(Price, {std::to_string(price)});
        }
    }

    void steam_bonuses() {
        const auto rolled = [&](int kind) { return bonus_of(carried_.make, kind); };
        for (std::uint32_t i = 0; i < data::attribute_count; ++i) {
            if (const int bonus = rolled(static_cast<int>(i) + 1); bonus != 0) {
                add(column(AttributeNames + i) + (bonus < 0 ? "" : "+") + std::to_string(bonus));
            }
        }
        const bool is_shield = item_.category == ItemRecord::Shield;
        const int rating = is_shield || is_piece_of_armour(item_, steam_version_)
                               ? worn_rating(item_.armour, percent_left(item_, carried_.condition))
                               : 0;
        add_bonus(Armour, rolled(armour_bonus) + item_.armour_bonus + rating);
        add_bonus(Shield, is_shield ? rating : 0);
        add_bonus(Power, rolled(power_bonus) + item_.power_bonus);
        add_bonus(Strike, rolled(strike_bonus) + item_.strike_bonus);
        add_bonus(DamagePercent, item_.damage_bonus_percent);
        add_bonus(Critical, rolled(critical_bonus) + item_.critical_bonus);
        add_bonus(Parry, rolled(dodge_bonus) + item_.parry_bonus);
        add_bonus(Speed, rolled(delay_bonus) + item_.attack_delay);
        add_bonus(Influence, rolled(influence_bonus) + item_.influence_bonus);
        regeneration();
        for (std::size_t i = 0; i < item_.resistances.size(); ++i) {
            if (item_.resistances[i] != 0) {
                const int percent = std::min(item_.resistances[i] + rolled(resistance_bonuses[i]), 100);
                add(column(ResistanceNames + static_cast<std::uint32_t>(i)) + std::to_string(percent) + '%');
            }
        }
    }

    // The text filled up to 12 characters, and a colon.
    std::string column(std::uint32_t string) const {
        constexpr std::ptrdiff_t width = 12;
        auto name = text(string);
        const auto characters =
            std::ranges::count_if(name, [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0U) != 0x80U; });
        name.append(static_cast<std::size_t>(std::max(width - characters, std::ptrdiff_t{0})), ' ');
        return name + " : ";
    }

    void skill() {
        if (item_.skill > 0) {
            const bool lacks_it = steam_version_ && skill_of(character_, item_.skill) < 1;
            add(Skill, {text(SkillNames + item_.skill)}, lacks_it ? Kind::Warning : Kind::Plain);
        }
    }

    void rating(String known, String unknown) {
        skill();
        invoke();
        identified_ ? add_signed(known, item_.armour) : add(unknown);
    }

    // 1.5C `004e0430`, Steam `004fbb80`.
    void invoke() {
        constexpr std::uint16_t special = 1;
        constexpr std::uint16_t poison = 3;
        if (!identified_ || item_.invoke == 0 || item_.invoke > ItemRecord::by_charges) {
            return;
        }
        std::string use;
        if (item_.invoke == special) {
            use = text(Special);
        } else if (item_.use_effect == ItemRecord::Cure) {
            use = item_.use_parameter == poison ? text(CurePoison) : "";
        } else if (spell_ != nullptr &&
                   (item_.use_effect == ItemRecord::AttackSpell || item_.use_effect == ItemRecord::OtherSpell ||
                    item_.use_effect == ItemRecord::Revive)) {
            use = text(SpellNames + spell_->number);
        }
        if (!use.empty()) {
            add(text(Invoke) + ": " + use, Kind::Detail);
        }
        if (steam_version_ && item_.invoke == ItemRecord::by_charges && item_.category != ItemRecord::Special) {
            add(WornToInvoke, Kind::Detail);
        }
    }

    void damage(const ItemRecord& dealer) {
        if (!identified_) {
            add(UnknownDamage);
            return;
        }
        const auto dice = rules_.weapon(dealer, carried_.make).damage;
        add(Damage, {std::to_string(dice.base + dice.count), std::to_string(dice.base + dice.count * dice.sides)});
    }

    // 1.5C `004e04e0`, Steam `00509aa0`.
    void weapon() {
        enum : std::uint16_t { melee, thrown, bow, magic };
        const bool strikes = item_.kind == melee ||
                             (item_.kind == magic && item_.has(ItemRecord::MagicWeaponUsableInMelee));
        const auto* missile = item_.kind == bow ? record_of(items_, item_.projectile_item) : nullptr;
        const auto& dealer = missile != nullptr ? *missile : item_;
        skill();
        if (item_.level > 0) {
            const auto magic_weaponry = text(SkillNames + static_cast<std::uint32_t>(rules_.skills().magic_weaponry));
            identified_ ? add(LevelAndName, {std::to_string(item_.level), magic_weaponry})
                        : add(UnknownLevelAndName, {magic_weaponry});
        }
        if (steam_version_) {
            wear();
        }
        if (identified_) {
            if (item_.kind == magic) {
                add(text(ChargeNames + item_.charge_type) + ' ' +
                    of_most(book_.charges_of(carried_), static_cast<int>(item_.quantity)));
            }
            effects(dealer);
            invoke();
        }
        if (strikes || item_.kind == thrown || item_.kind == bow) {
            damage(dealer);
            effective_against(dealer);
            range(strikes ? item_.reach : item_.range);
        } else {
            effective_against(dealer);
        }
    }

    void effects(const ItemRecord& dealer) {
        constexpr std::array<std::uint16_t, 5> strike_effects{57, 58, 50, 85, 74};
        constexpr std::uint16_t poison = 7;
        const auto strike = std::ranges::find(strike_effects, dealer.strike_effect);
        if (dealer.has(ItemRecord::HasStrikeEffect) && strike != strike_effects.end()) {
            add(text(StrikeEffects + static_cast<std::uint32_t>(strike - strike_effects.begin())));
        }
        for (const auto& [effect, chance, strength] : dealer.hit_effects) {
            if (effect != 0) {
                const auto of_poison = ' ' + text(PoisonStrength) + std::to_string(strength);
                add(text(HitEffects + effect) + (effect == poison ? of_poison : "") + ' ' + std::to_string(chance) +
                    '%');
            }
        }
    }

    void effective_against(const ItemRecord& dealer) {
        if (!identified_ || dealer.effective_against == 0) {
            return;
        }
        auto line = text(ProVersus);
        for (std::uint32_t bit = 0; bit < 16; ++bit) {
            line += (dealer.effective_against >> bit & 1U) != 0 ? ' ' + text(CreatureTypes + bit) : "";
        }
        add(std::move(line));
    }

    void range(std::uint32_t units) {
        constexpr std::uint32_t units_of_a_foot = 256;
        if (!identified_) {
            add(UnknownRange);
            return;
        }
        add(Range, {std::to_string(units / units_of_a_foot) + "' " +
                    std::to_string(units % units_of_a_foot * 12 / units_of_a_foot) + '"'});
    }

    // The kinds below `kinds_with_a_level` have one.
    void tool(std::uint16_t kinds_with_a_level) {
        invoke();
        item_.kind < kinds_with_a_level ? add_number(Level, item_.level) : add(SpecialTool);
        if (carried_.amount != 0) {
            add_number(ToolQuantity, carried_.amount);
        }
    }

    void regeneration() {
        if (item_.regeneration_seconds > 0.0F) {
            std::array<char, 64> number{};
            std::snprintf(number.data(), number.size(), "%5.2f", double{item_.regeneration_seconds});
            add_count(Regeneration, number.data());
        }
    }

    void wear() {
        if (item_.durability == 0) {
            return;
        }
        const float left = percent_left(item_, carried_.condition);
        const int worn = std::max(static_cast<int>(100.0F - left - (steam_version_ ? 0.0F : 0.5F)), 0);
        if (!steam_version_ && !identified_) {
            add(UnknownDamaged, {"/", std::to_string(worn), "%"});
            return;
        }
        const Kind kind = !steam_version_ || worn < 10 ? Kind::Plain : worn < 25 ? Kind::Detail : Kind::Warning;
        add(Damaged,
            {std::to_string(condition_of(item_, carried_.condition)), "/", std::to_string(item_.durability),
             std::to_string(worn), "%"},
            kind);
    }

    void spell_title() {
        const auto name = text(school_items[static_cast<std::size_t>(*school_of(item_))]);
        spell_ != nullptr ? add(LevelAndName, {std::to_string(spell_->level), name}) : add(name);
    }

    // 1.5C `004dfbb0`.
    void collectors_spell() {
        const int left = book_.charges_of(carried_);
        const int most = carried_.amount * static_cast<int>(item_.quantity);
        const auto shown = [](int charges, int all) {
            return all > 0 ? of_most(charges, all) : std::to_string(charges);
        };
        const auto mana = [&] { add(ManaOf, {std::to_string(left), "/", std::to_string(most)}); };
        switch (item_.category) {
        case ItemRecord::ArcaneSpell:
            spell_title();
            add_count(Charges, shown(left, most));
            break;
        case ItemRecord::Crystal: {
            const int of_a_cast = std::max(static_cast<int>(item_.charges_per_use), 1);
            spell_title();
            add_count(Charges, shown(left / of_a_cast, most / of_a_cast));
            mana();
            break;
        }
        case ItemRecord::NetherSpell:
            spell_title();
            add_count(Charges, std::to_string(carried_.amount));
            each_part(spells_.reagents, [&](const auto& part) { add(text(ReagentNames + part.kind)); });
            break;
        case ItemRecord::RuneSpell:
            spell_title();
            add_count(Charges, std::to_string(spell_ != nullptr
                                                  ? book_.casts_left(character_, carried_, *spell_).value_or(0)
                                                  : 0));
            each_part(spells_.stones, [&](const auto& part) {
                add(text(StoneNames + part.kind) + " : " + std::to_string(part.amount));
            });
            break;
        case ItemRecord::Reagent:
            add(NetherKatal);
            add_count(Quantity, std::to_string(carried_.amount));
            break;
        case ItemRecord::Rune:
            add(RuneStone);
            mana();
            break;
        default: add_count(Charges, std::to_string(carried_.amount)); break;
        }
    }

    template <typename Use>
    void each_part(const std::vector<data::SpellRecipe>& recipes, Use use) {
        if (const auto* recipe = recipe_of(recipes, item_.use_parameter); recipe != nullptr) {
            std::ranges::for_each(recipe->parts, use);
        }
    }

    // Steam `004fb420`. Returns whether the character can learn the spell, known or not.
    bool steam_spell() {
        spell_title();
        bool can_be_learned = false;
        if (spell_ != nullptr && !carried_.learned) {
            const bool has_the_skill = skill_of(character_, book_.skill_for(*spell_)) > 0;
            const bool has_the_level = character_.level >= spell_->learned_at_level;
            if (!has_the_skill) {
                add(text(MagicRequired + static_cast<std::uint32_t>(*school_of(item_))), Kind::Warning);
            }
            if (!has_the_level) {
                add(LevelRequired, {std::to_string(spell_->learned_at_level)}, Kind::Warning);
            }
            can_be_learned = has_the_skill && has_the_level;
        }
        const auto* recipe =
            item_.category == ItemRecord::NetherSpell ? recipe_of(spells_.reagents, item_.use_parameter) : nullptr;
        if (spell_ != nullptr && recipe != nullptr && !recipe->parts.empty()) {
            const auto name = text(ReagentNames + recipe->parts.front().kind);
            const int count = book_.casts_left(character_, carried_, *spell_).value_or(0);
            count > 0 ? add(name + " (" + std::to_string(count) + ')')
                      : add(name + ' ' + text(Required), Kind::Warning);
        }
        const int cost = spell_ != nullptr ? steam::mana_cost(item_.mana_cost, character_.level, spell_->level)
                                           : item_.mana_cost;
        if (cost > 0) {
            add(text(Mana) + ' ' + std::to_string(cost));
        }
        return can_be_learned;
    }

    bool steam_version_;
    const data::ItemTable& items_;
    const data::SpellTable& spells_;
    const Names& strings_;
    const Character& character_;
    const Carried& carried_;
    const ItemRecord& item_;
    bool identified_;
    // What the item casts. Null for an item without a spell.
    const Spell* spell_;
    SpellBook book_;
    CombatRules rules_;
    std::vector<DescriptionLine> lines_;
};

} // namespace

std::string ItemDescriptions::name(const Carried& carried, bool identified) const {
    const auto* item = record_of(*items_, carried.item);
    auto name = text_of(*item_names_, static_cast<std::uint32_t>(carried.item));
    if (item == nullptr) {
        return name;
    }
    if (!counts_as_identified(*item, identified, steam_version_)) {
        return "? " + text_of(*strings_, string_of_kind(*item)) + (steam_version_ ? "" : " ?");
    }
    const auto& make = carried.make;
    if (!steam_version_ || item->quality != ItemRecord::rolled_quality || !make || make->quality < 2 ||
        make->grade == 0) {
        return name;
    }
    const auto word = [&](int place) { return text_of(*strings_, WordsOfAFind + static_cast<std::uint32_t>(place)); };
    if (make->quality == 2) {
        const bool is_armour = item->category == ItemRecord::Armour || item->category == ItemRecord::Shield ||
                               item->category == ItemRecord::Jewellery;
        return word(is_armour ? 16 + make->grade : 0) + ' ' + name + " +" + std::to_string(make->grade);
    }
    if (const int before = word_before(*make); before > 0) {
        name = word(before) + ' ' + name;
    }
    if (const int after = word_after(*make); after > 0) {
        name += ' ' + word(after);
    }
    return name;
}

std::vector<DescriptionLine> ItemDescriptions::lines(const Character& character, const Carried& carried,
                                                     bool identified) const {
    const auto* item = record_of(*items_, carried.item);
    DescriptionLine first{name(carried, identified), Kind::Name};
    if (item == nullptr) {
        return {std::move(first)};
    }
    if (steam_version_) {
        first.kind = kind_of_name(carried.make ? carried.make->quality : item->quality);
    }
    std::vector<DescriptionLine> lines{std::move(first)};
    std::ranges::move(Writer(steam_version_, *items_, *spells_, *strings_, character, carried, *item,
                             counts_as_identified(*item, identified, steam_version_))
                          .lines(),
                      std::back_inserter(lines));
    return lines;
}

} // namespace odl::rules
