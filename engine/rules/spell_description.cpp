#include "engine/rules/spell_description.h"

#include "engine/formats/text.h"
#include "engine/rules/inventory.h"
#include "engine/rules/summoning.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <random>
#include <string_view>
#include <utility>

namespace odl::rules {

using data::Character;
using data::ItemRecord;
using data::Spell;
using data::Status;
using Kind = DescriptionLine::Kind;
using Names = SpellDescriptions::Names;

namespace {

// Numbers in D6STRING.DAT.
enum String : std::uint32_t {
    Instant = 5240,
    CastTime = 5241,
    Seconds = 5242,
    Minutes = 5243,
    Cooldown = 5244,
    RemainingCooldown = 5274,
    WornToInvoke = 5275,
};
// The words for the kinds of damage.
enum Word : std::uint32_t {
    Magic = 2950,
    Fire = 2951,
    Ice = 2954,
    Gas = 2955,
    Nether = 2956,
    Blade = 2957,
    Holy = 2958,
    Unholy = 2959,
    Unpreventable = 2960,
    Wind = 2961,
    Electric = 2962,
    Insect = 2963,
    Rune = 2964,
};

std::string text_of(const Names& names, std::uint32_t number) {
    const auto found = names.find(number);
    return found != names.end() ? found->second : "#" + std::to_string(number);
}

std::string with_decimals(double value, int decimals) {
    std::array<char, 64> number{};
    std::snprintf(number.data(), number.size(), "%.*f", decimals, value);
    return number.data();
}

std::string one_decimal(float value) { return with_decimals(value, 1); }
std::string truncated_to_tenth(float value) { return one_decimal(std::trunc(10.0F * value) / 10.0F); }

std::string amount_of(std::uint32_t ms, std::uint32_t unit_ms) {
    return ms % unit_ms == 0 ? std::to_string(ms / unit_ms) : with_decimals(static_cast<double>(ms) / unit_ms, 2);
}

// One spell and its caster, for the numbers in the text of the spell.
class Writer {
public:
    Writer(const Spells& rules, const StatusRules& statuses, const Names& strings, const SpellEffect& effect,
           const SpellCaster& caster)
        : rules_(rules), statuses_(statuses), strings_(strings), effect_(effect), caster_(caster) {}

    std::string text() const {
        constexpr const char* percent = "%";
        switch (effect_.spell) {
        case 1: return filled(2621, {max_damage_text(1), word(Electric), yards()});
        case 2: return filled(2600, {least(), most(), word(Magic), feet()});
        case 3: return filled(2607, {least(), most(), word(Fire), feet(), burning()});
        case 4: return filled(2624, {least(), most()});
        case 5: return lasts(2640);
        case 6: return summons(2652);
        case 7: return enchantment(2667);
        case 11: return holds(2650);
        case 12: return holds(2664);
        case 13: return filled(2662, {least(), most(), word(Nether), whole(Spells::seconds_paralysed)});
        case 14: return filled(2626, {least(), most(), word(Holy), feet(*rules_.also(effect_))});
        case 15: return filled(2665, {least(), most(), word(Nether), feet(), burning()});
        case 16: return filled(2609, {least(), most(), word(Magic), feet()});
        case 17: return summons(2654);
        case 27: return filled(2678, {armour(), percent, seconds()});
        case 28: return lasts(2688);
        case 29: return strike(2604, Blade);
        case 30: return filled(2611, {least(), most(), word(Fire), yards(), one_decimal(Spells::max_seconds_burning)});
        case 31: return filled(2608, {least(), most(), word(Ice), yards(), one_decimal(Spells::steam_seconds_frozen)});
        case 32: return filled(2614, {least(), most(), word(Magic), yards(), one_decimal(Spells::seconds_paralysed)});
        case 33: return filled(2610, {least(), most(), word(Ice), feet(), one_decimal(Spells::steam_seconds_frozen)});
        case 34: return holds(2668);
        case 35: return stream(2619, Ice, 2.5F);
        case 36: return stream(2648, Electric, 2.4F);
        case 37: return filled(2674, {max_damage_text(1), word(Insect), whole(effect_.radius.base / units_per_yard)});
        case 38: return filled(2676, {max_damage_text(20), word(Gas), one_decimal(20), one_decimal(4)});
        case 39: return strike(2601, Ice, truncated_to_tenth(touch(touch_chill)));
        case 40: return strike(2602, Fire, burning());
        case 41: return filled(2606, {least(), most(), word(Ice), feet(), one_decimal(Spells::seconds_slowed)});
        case 42: return filled(2612, {least(), most(), word(Ice)});
        case 43: return stream(2617, Wind, 1.3F);
        case 44: return filled(2663, {yards(), std::to_string(effect_.dice.base)});
        case 45: return filled(2666, {std::to_string(grown(effect_.dice.base))});
        case 46: return strike(2605, Nether);
        case 47: return summons(2653);
        case 49: return filled(2651, {yards(), std::to_string(effect_.dice.base)});
        case 50: return summons(2655);
        case 51: return filled(2670, {yards(), most()});
        case 53: return lasts(2669);
        case 55: return summons(2656);
        case 58: return summons(2657);
        case 61: return summons(2658);
        case 63: return lasts(2672);
        case 64: return summons(2659);
        case 65: return stream(2675, Electric, 2.4F);
        case 66: return summons(2660);
        case 67: return lasts(2671);
        case 69: return summons(2661);
        case 70: return stream(2618, Electric, 2.5F);
        case 71: return stream(2622, Electric, 2.4F);
        case 72: return filled(2623, {max_damage_text(1), word(Wind), yards()});
        case 73: return stream(2620, Fire, 2.5F);
        case 77: return filled(2613, {least(), most(), word(Ice), one_decimal(Spells::steam_seconds_frozen)});
        case 79: return filled(2615, {"5", least(), most(), word(Unpreventable), yards()});
        case 80: return holds(2625);
        case 81: return filled(2627, {whole(effect_.seconds.base / 60)});
        case 82: return strike(2603, Unholy);
        case 83: return stream(2647, Fire, 2.4F);
        case 84: return filled(2641, {yards(), least(), most()});
        case 85: return filled(2628, {});
        case 86: return filled(2631, {least(), most()});
        case 87: return filled(2643, {word(Fire), seconds()});
        case 88: return filled(2637, {least(), most(), word(Holy), yards()});
        case 90: return filled(2633, {least(), most(), yards()});
        case 91: return filled(2634, {});
        case 92: return filled(2638, {whole(effect_.seconds.base / 60)});
        case 94: return filled(2635, {whole(effect_.seconds.base / 60)});
        case 95: return filled(2632, {});
        case 96: return enchantment(2630);
        case 97: return filled(2642, {});
        case 98: return filled(2644, {word(Ice), seconds()});
        case 99: return filled(2629, {minutes()});
        case 100: return filled(2636, {"50", percent});
        case 101: return lasts(2645);
        case 102: return filled(2639, {minutes()});
        case 103: return filled(2646, {minutes()});
        case 105: return filled(2679, {speed(), percent, seconds()});
        case 106: return lasts(2680);
        case 107: return enchantment(2681);
        case 111: return filled(2690, {yards(), armour(), percent, seconds()});
        case 112: return filled(2682, {least(), most(), word(Rune), yards(), one_decimal(Spells::seconds_slowed)});
        case 113: return filled(2692, {speed(), percent, yards(), seconds()});
        case 114: return filled(2691, {yards(), seconds()});
        case 115: return filled(2686, {least(), most(), word(Rune), "40", percent});
        case 116: return rune_warrior(2683);
        case 117: return weapons_of_all(2693);
        case 118: return filled(2684, {spitting_shield(), word(Rune), seconds()});
        case 119: return stream(2694, Blade, 2.5F);
        case 120: return lasts(2687);
        case 122: return holds(2685);
        case 125: return filled(2689, {"50", percent, seconds()});
        case 129: return stream(2698, Nether, 1.3F);
        case 130: return summons(2695);
        case 131: return summons(2696);
        case 133: return summons(2697);
        case 140: return filled(2699, {with_decimals(rules_.scaled(effect_.seconds, effect_, caster_), 1)});
        case 142: return charge(2677);
        case 143:
            return filled(2616, {one_decimal(statuses_.effective_cast_time(under(Status::Flash), 60)), seconds()});
        case 144: return filled(2649, {std::to_string(rules_.aura(effect_, caster_)), seconds()});
        case 145: return filled(2673, {});
        default: return {};
        }
    }

private:
    static constexpr float units_per_foot = 256;
    static constexpr float units_per_yard = 768;

    static data::StatusEffects under(Status status) {
        data::StatusEffects on;
        on.statuses = {{status, 1.0F}};
        return on;
    }
    static std::string whole(float value) { return std::to_string(std::lround(value)); }

    std::string filled(std::uint32_t string, std::initializer_list<std::string_view> values) const {
        return formats::filled(text_of(strings_, string), values);
    }
    std::string word(Word kind) const { return text_of(strings_, kind); }

    std::string least() const { return std::to_string(rules_.range(effect_, caster_).least); }
    std::string most() const { return std::to_string(rules_.range(effect_, caster_).most); }
    std::string feet() const { return feet(effect_); }
    std::string feet(const SpellEffect& effect) const {
        return truncated_to_tenth(rules_.radius(effect, caster_) / units_per_foot);
    }
    std::string yards() const { return truncated_to_tenth(rules_.radius(effect_, caster_) / units_per_yard); }
    std::string seconds() const { return whole(effect_.seconds.base); }

    std::string lasts(std::uint32_t string) const { return filled(string, {seconds()}); }
    std::string holds(std::uint32_t string) const { return filled(string, {std::to_string(effect_.dice.base)}); }

    int grown(std::uint32_t value) const {
        auto effect = effect_;
        effect.scales = true;
        return rules_.grown(static_cast<int>(value), effect, caster_);
    }

    float touch(const TouchGrowth& growth) const {
        SpellEffect effect;
        effect.level = growth.level;
        effect.scales = true;
        return rules_.scaled(growth.value, effect, caster_);
    }
    std::string burning() const { return one_decimal(std::trunc(touch(touch_burn)) / 10.0F); }

    std::string strike(std::uint32_t string, Word kind, const std::string& lasts = {}) const {
        const auto dice = statuses_.touch_weapon(under(*effect_.statuses[0]))->damage;
        return filled(string, {std::to_string(grown(dice.base + dice.count)),
                               std::to_string(grown(dice.base + dice.count * dice.sides)), word(kind), lasts});
    }

    std::string spitting_shield() const {
        const auto dice = statuses_.spitting_shield_damage();
        return std::to_string(grown(dice.base + dice.count * dice.sides));
    }

    // The most that the damage of so many seconds can come to. The text grows with the skill for every stream.
    std::string max_damage_text(float seconds) const {
        auto effect = effect_;
        effect.scales = true;
        effect.dice = rules_.stream_tick_dice(static_cast<int>(effect.stream_damage * seconds));
        return std::to_string(rules_.range(effect, caster_).most);
    }

    std::string stream(std::uint32_t string, Word kind, float seconds) const {
        return filled(string, {max_damage_text(seconds), word(kind), one_decimal(seconds)});
    }

    std::string armour() const { return std::to_string(statuses_.armour_percent(under(Status::RuneArmour))); }
    std::string speed() const { return whole(100.0F * (statuses_.pace(under(Status::Quickened), true) - 1.0F)); }

    std::string enchantment(std::uint32_t string) const {
        const auto bonus = rules_.enchantment(effect_, caster_);
        return filled(string, {std::to_string(bonus.strike), "%", std::to_string(bonus.damage_bonus_percent),
                               "%", whole(bonus.seconds)});
    }
    // The text has the seconds of the spell 107, and not the 20 of its own.
    std::string weapons_of_all(std::uint32_t string) const {
        const auto bonus = rules_.enchantment(rules_.effect(107), caster_);
        return filled(string, {yards(), std::to_string(bonus.strike), "%",
                               std::to_string(bonus.damage_bonus_percent), "%", whole(bonus.seconds)});
    }

    std::string rune_warrior(std::uint32_t string) const {
        const auto on = under(Status::RuneWarrior);
        Fighter attacker;
        Fighter target;
        std::minstd_rand unused;
        statuses_.weigh(attacker, on, target, on, false, unused);
        const float speed = 1.0F - statuses_.wait_after_attack(on, 1.0F, true);
        return filled(string, {std::to_string(attacker.damage_bonus_percent), "%", whole(100.0F * speed), "%",
                               std::to_string(attacker.skill), "%", std::to_string(target.armour_percent), "%",
                               std::to_string(target.dodge), "%", std::to_string(rune_warrior_resistance), "%",
                               seconds()});
    }

    // The text has the damage of the Rune Charge of creatures, grown from the level of this spell.
    std::string charge(std::uint32_t string) const {
        constexpr std::size_t rune_charge = 109;
        auto effect = rules_.effect(rune_charge);
        effect.level = effect_.level;
        const auto [least, most] = rules_.range(effect, caster_);
        return filled(string, {std::to_string(least), std::to_string(most), word(Rune),
                               truncated_to_tenth(rules_.radius(effect, caster_) / units_per_yard),
                               one_decimal(Spells::seconds_paralysed)});
    }

    SummoningRange summoned() const {
        return *steam_summoning_range(effect_.spell, {.above = rules_.surplus(effect_, caster_),
                                                      .factor = Spells::multiplier(caster_)});
    }
    std::string minutes() const { return one_decimal(std::trunc(summoned().seconds / 6.0F) / 10.0F); }
    std::string summons(std::uint32_t string) const {
        const auto [least, most, seconds] = summoned();
        return least < most ? filled(string, {std::to_string(least), std::to_string(most), minutes()})
                            : filled(string, {std::to_string(least), minutes()});
    }

    const Spells& rules_;
    const StatusRules& statuses_;
    const Names& strings_;
    const SpellEffect& effect_;
    const SpellCaster& caster_;
};

} // namespace

std::string SpellDescriptions::sentence(const Character& character, const Spell& spell) const {
    constexpr std::uint16_t charge = 142;
    const auto& effect = rules_.effect(spell.number);
    auto scaled_spell = spell;
    scaled_spell.school = spell.number == charge ? data::SpellSchool::Rune : spell.school;
    SpellCaster caster{.power = book_.power(character, scaled_spell)};
    if (effect.skill != 0) {
        caster.power.skill = skill_of(character, effect.skill);
    }
    return Writer(rules_, statuses_, *strings_, effect, caster).text();
}

std::vector<DescriptionLine> SpellDescriptions::lines(const Character& character, const Character::Carried& carried,
                                                      On on) const {
    const auto number = static_cast<std::size_t>(carried.item);
    const auto* item = carried.item > 0 && number <= items_->count() ? &items_->item(number) : nullptr;
    const auto* spell =
        item != nullptr && item->use_effect == ItemRecord::AttackSpell ? spells_->find(item->use_parameter) : nullptr;
    if (spell == nullptr) {
        return {};
    }
    const auto text = [this](std::uint32_t string) { return text_of(*strings_, string); };
    std::vector<DescriptionLine> lines{item_descriptions_->title(carried)};
    const bool is_on_bar = on == On::ActionBar;
    if (is_on_bar && item->invoke == ItemRecord::by_charges && item->category != ItemRecord::Special &&
        !carried.worn) {
        lines.push_back({text(WornToInvoke), Kind::Warning});
    }
    if (school_of(*item) || item->category == ItemRecord::ClassAbility) {
        std::ranges::move(item_descriptions_->cost(character, carried), std::back_inserter(lines));
    }
    constexpr std::uint32_t second = 1000;
    constexpr std::uint32_t minute = 60 * second;
    constexpr std::uint32_t max_instant_ms = 500;
    lines.push_back({item->use_time_ms <= max_instant_ms
                         ? text(Instant)
                         : text(CastTime) + ' ' + amount_of(item->use_time_ms, second) + ' ' + text(Seconds)});
    if (is_on_bar && carried.cooldown > 0) {
        const bool in_minutes = carried.cooldown >= 60.0F;
        const int left = static_cast<int>(in_minutes ? carried.cooldown / 60.0F : carried.cooldown) + 1;
        lines.push_back(
            {text(RemainingCooldown) + ' ' + std::to_string(left) + ' ' + text(in_minutes ? Minutes : Seconds)});
    } else if (item->cooldown_ms > 0) {
        const bool in_minutes = item->cooldown_ms >= minute;
        lines.push_back({text(Cooldown) + ' ' + amount_of(item->cooldown_ms, in_minutes ? minute : second) + ' ' +
                         text(in_minutes ? Minutes : Seconds)});
    }
    if (auto effect_sentence = sentence(character, *spell); !effect_sentence.empty()) {
        lines.push_back({});
        lines.push_back({std::move(effect_sentence), Kind::Sentence});
    }
    return lines;
}

} // namespace odl::rules
