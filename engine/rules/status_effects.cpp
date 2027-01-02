#include "engine/rules/status_effects.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace odl::rules {

namespace {

using data::Condition;
using data::DamageType;
using data::Status;
using data::StatusEffects;

constexpr std::array hold_conditions{Condition::Asleep, Condition::Paralysed, Condition::Frozen, Condition::InVines};
// How often a poison may lose a level. In the game all creatures share the clock.
constexpr float poison_wanes_every = 150;
// Where a helm goes.
constexpr std::uint8_t helm_socket = 10;
constexpr std::uint8_t body_socket = 24;

float& left_of(StatusEffects& on, Condition condition) { return on.conditions[static_cast<std::size_t>(condition)]; }

void raise(StatusEffects& on, Condition condition, float seconds) {
    left_of(on, condition) = std::max(left_of(on, condition), seconds);
}

bool is_held(const StatusEffects& on) {
    return std::ranges::any_of(hold_conditions, [&](Condition each) { return on.has(each); });
}

void end_holds(StatusEffects& on) {
    for (const auto each : hold_conditions) {
        left_of(on, each) = 0;
    }
}

bool is_alive(const StatusEffects& on, const Being& victim) { return victim.hit_points > 0 && !on.stone; }

StatusEffects::Given* find(StatusEffects& on, Status status) {
    const auto given = std::ranges::find(on.statuses, status, &StatusEffects::Given::status);
    return given != on.statuses.end() ? &*given : nullptr;
}

void give_status(StatusEffects& on, Status status, float seconds) {
    constexpr std::size_t max_statuses = 16;
    if (auto* had = find(on, status); had != nullptr) {
        had->left = seconds;
    } else if (on.statuses.size() < max_statuses) {
        on.statuses.push_back({status, seconds});
    } else {
        *std::ranges::min_element(on.statuses, {}, &StatusEffects::Given::left) = {status, seconds};
    }
}

// Adds a fire or a wound to what burns already.
void kindle(StatusEffects& on, StatusEffects::Burn fire) {
    constexpr float max_thaw_seconds = 1;
    if (fire.sprite != 0 && (on.has(Condition::Frozen) || on.has(Condition::InVines))) {
        left_of(on, Condition::Frozen) = 0;
        left_of(on, Condition::InVines) = 0;
        on.rooted = std::min(on.rooted, max_thaw_seconds);
        on.held = std::max(std::min(on.held, max_thaw_seconds), on.rooted);
    }
    fire.total_seconds = fire.left;
    auto& burns = on.burn;
    if (burns.left <= 0) {
        burns = fire;
        return;
    }
    burns.left = std::max(burns.left, fire.left);
    burns.total_seconds = std::max(burns.total_seconds, fire.total_seconds);
    burns.size = std::max(burns.size, fire.size);
    burns.growth = std::max(burns.growth, fire.growth);
    burns.strength = std::max(burns.strength, fire.strength);
    burns.sprite = fire.sprite;
}

std::optional<Status> ward_against(DamageType type) {
    switch (type) {
    case DamageType::Fire: return Status::WardOfFire;
    case DamageType::Ice: return Status::WardOfIce;
    case DamageType::Petrification: return Status::WardOfPetrification;
    default: return std::nullopt;
    }
}

// The resistance in percent, before the levels count.
int resistance(DamageType type, const StatusEffects& on, const Being& victim, const Being* by,
               std::minstd_rand& random) {
    int percent = std::min(victim.resistances[static_cast<std::size_t>(type)], 100);
    if (on.has(Status::RuneWarrior)) {
        percent += rune_warrior_resistance;
    }
    const auto ward = [&] {
        int min_percent = 90 + below(random, 20);
        if (by != nullptr && by->is_player) {
            min_percent -= below(random, 10 * by->spellfire);
        }
        percent = std::max(percent, min_percent);
    };
    if (type != DamageType::Poison && type != DamageType::Gas && on.has(Status::Sanctuary)) {
        ward();
    }
    if (const auto status = ward_against(type); status && on.has(*status)) {
        ward();
    }
    return type == DamageType::Fire && on.has(Status::FireProof) ? 100 : percent;
}

// Two creatures and all of one body type get through the resistances of a player character.
bool ignores_resistances(const Being& by) {
    return !by.is_player && (by.body_type == 83 || by.kind == 733 || by.kind == 735);
}

StrikeEffect claws_of(std::size_t body_type) {
    switch (body_type) {
    case 10: return {1, 95};
    case 45:
    case 157: return {4, 126};
    case 57:
    case 69:
    case 72:
    case 74:
    case 156: return {5, 110};
    case 85: return {0, 0, 3};
    case 154: return {9, 30};
    default: return {};
    }
}

} // namespace

StrikeEffect strike_effect_of(const data::ItemRecord& item, const Fighter& attacker, const StrikeEffect& enchantment) {
    using data::ItemRecord;
    const bool can_use_item = !attacker.is_player || item.level == 0 || attacker.magic_weaponry >= item.level;
    if (item.has(ItemRecord::HasStrikeEffect) && can_use_item) {
        const int level = !attacker.is_player || item.level == 0 ? 4 : item.level;
        switch (item.strike_effect) {
        case 50: return {7, 95};
        case 57: return {2, 116};
        case 58: return {3, 110};
        case 74: return {6, 0, 0.25F * static_cast<float>(level + 2)};
        case 85: return {8, 126};
        default: return {};
        }
    }
    if (!attacker.is_player && item.has(ItemRecord::Claw)) {
        if (const auto claws = claws_of(attacker.body_type); claws != StrikeEffect{}) {
            return claws;
        }
    }
    return enchantment;
}

std::optional<std::uint8_t> effect_kind_of(const StrikeEffect& effect) {
    constexpr std::array<std::uint8_t, 10> kinds{114, 118, 122, 125, 122, 68, 114, 125, 95, 96};
    return effect.number > 0 ? std::optional(kinds.at(effect.number - 1U)) : std::nullopt;
}

bool is_helpless(const StatusEffects& on) { return on.stone || is_held(on) || on.has(Condition::Charmed); }

bool can_act(const StatusEffects& on) { return !on.stone && on.held <= 0; }

bool can_walk(const StatusEffects& on) { return !on.stone && on.rooted <= 0; }

std::optional<std::uint16_t> getting_up(std::uint16_t hold_action, float seconds_left) {
    if (hold_action == action::paralysed && seconds_left < 1.0F) {
        return action::rise_from_paralysis;
    }
    if (hold_action == action::stunned && seconds_left < 1.4F) {
        return action::rise_from_stun;
    }
    return std::nullopt;
}

bool can_cast(const StatusEffects& on) { return can_act(on) && !on.has(Condition::Silenced); }

bool fights(const StatusEffects& on) { return !on.has(Condition::Charmed) && on.flees <= 0; }

bool dares(const StatusEffects& on, std::minstd_rand& random) {
    return !on.has(Condition::Afraid) || below(random, 20) == 0;
}

bool roll_betrayal(const StatusEffects& on, std::minstd_rand& random) {
    return on.has(Condition::Possessed) || (on.has(Condition::Insane) && below(random, 2) == 0);
}

bool is_hated(const StatusEffects& on, std::minstd_rand& random) {
    return on.has(Status::Hated) && below(random, 2) == 0;
}

bool roll_combo_break(const StatusEffects& on, std::minstd_rand& random) {
    return on.has(Status::Slowed) && below(random, 4) != 0;
}

bool has_magic_shield(const StatusEffects& on) {
    return on.has(Status::RuneShield) || on.has(Status::SpittingShield) || on.has(Status::AntiMagicShield);
}

int StatusRules::absorb_with_aura(StatusEffects& on, int amount) const {
    if (!steam_version_ || !on.has(Status::DivineAura)) {
        return amount;
    }
    const int spent = std::clamp(amount, 0, on.aura);
    on.aura -= spent;
    return amount - spent;
}

bool StatusRules::is_untouchable(const StatusEffects& on, const Being& victim, const Being* by) const {
    constexpr std::size_t spared_by_players = 659;
    return victim.untouchable || on.has(Status::Untouchable) ||
           (!victim.is_player && victim.kind == spared_by_players && by != nullptr && by->is_player);
}

int StatusRules::resisted(int amount, DamageType type, StatusEffects& on, const Being& victim, const Being* by,
                          bool contest, std::minstd_rand& random) const {
    if (is_untouchable(on, victim, by)) {
        return 0;
    }
    amount = absorb_with_aura(on, amount);
    if (amount < 1) {
        return 0;
    }
    constexpr int max_percent = 95;
    int percent = resistance(type, on, victim, by, random);
    if (by != nullptr && victim.is_player && ignores_resistances(*by)) {
        percent = std::min(percent, max_percent) - below(random, 20);
        if (percent < 1) {
            return amount;
        }
    }
    if (percent > 99) {
        return 0;
    }
    if (contest && by != nullptr) {
        if (steam_version_) {
            percent += percent * (victim.level - by->level) / 10;
        } else {
            percent -= below(random, by->level);
            percent += below(random, victim.level);
        }
    }
    percent = std::min(percent, max_percent);
    if (percent < 1) {
        return amount;
    }
    const int half = percent / 2;
    const int left = amount - amount * (half + below(random, half)) / 100;
    return left < 1 ? below(random, 2) : left;
}

float StatusRules::resisted_time(float seconds, DamageType type, StatusEffects& on, const Being& victim,
                                 const Being* by, bool contest, std::minstd_rand& random) const {
    const auto ms = static_cast<int>(std::lround(seconds * 1000.0F));
    return static_cast<float>(resisted(ms, type, on, victim, by, contest, random)) / 1000.0F;
}

bool StatusRules::is_in_flames(const StatusEffects& on) const {
    return on.has(Status::RuneWarrior) || (steam_version_ && on.has(Status::Vengeance));
}

bool StatusRules::apply_status(StatusEffects& on, const Being& victim, Status status, float seconds) const {
    if (!is_alive(on, victim)) {
        return false;
    }
    const bool is_new = !on.has(status);
    give_status(on, status, seconds);
    if (status == Status::RuneWarrior || (steam_version_ && status == Status::Vengeance)) {
        StatusEffects::Burn flames;
        flames.left = seconds;
        flames.sprite = status == Status::RuneWarrior ? 131 : 119;
        flames.size = 0.65F * victim.radius;
        flames.growth = 256;
        kindle(on, flames);
        on.burn.left = seconds;
        on.burn.strength = 0;
    }
    return is_new;
}

void StatusRules::spend(StatusEffects& on, Status status, float seconds) const {
    if (auto* had = find(on, status); had != nullptr) {
        had->left = std::max(had->left - seconds, 0.0F);
    }
}

bool StatusRules::apply_condition(StatusEffects& on, const Being& victim, Condition condition, float seconds,
                                  const Being* by, std::minstd_rand& random) const {
    if (!is_alive(on, victim) || is_untouchable(on, victim, by)) {
        return false;
    }
    auto& left = left_of(on, condition);
    switch (condition) {
    case Condition::Asleep:
    case Condition::InVines:
        left += seconds;
        hold(on, victim, seconds, action::asleep);
        break;
    case Condition::Paralysed:
        left += seconds;
        hold(on, victim, seconds, action::paralysed);
        break;
    case Condition::Afraid:
        left += seconds;
        // Steam `00436b30`.
        if (steam_version_) {
            on.flees = seconds;
            on.held = 0;
            on.rooted = 0;
        }
        break;
    case Condition::Silenced:
    case Condition::Blind:
    case Condition::Insane:
    case Condition::Charmed: left += seconds; break;
    case Condition::Ill:
        left = std::max(left, seconds + left / 4.0F);
        on.held = std::max(on.held, left);
        break;
    case Condition::Diseased: on.diseased = true; break;
    case Condition::Frozen: return freeze(on, victim, seconds, false, random);
    case Condition::Poisoned:
    case Condition::Cursed:
    case Condition::Possessed: return false;
    }
    return true;
}

void StatusRules::hold(StatusEffects& on, const Being& victim, float seconds, std::uint16_t action) const {
    if (!is_alive(on, victim)) {
        return;
    }
    on.held = std::max(on.held, seconds);
    on.rooted = std::max(on.rooted, seconds);
    on.hold_action = action;
}

float StatusRules::repeated(StatusEffects::Repeated& earlier, const Being& victim, float seconds) const {
    constexpr int max_times = 3;
    constexpr float max_seconds = 8;
    constexpr float memory_seconds = 20;
    if (!steam_version_ || !victim.is_player) {
        return seconds;
    }
    if (earlier.count >= max_times) {
        return 0;
    }
    const float shortened = std::min(seconds, max_seconds) / static_cast<float>(1 << earlier.count);
    ++earlier.count;
    earlier.forget_seconds = memory_seconds;
    return shortened;
}

bool StatusRules::freeze(StatusEffects& on, const Being& victim, float seconds, bool resistible,
                         std::minstd_rand& random) const {
    if (resistible) {
        seconds = resisted_time(seconds, DamageType::Ice, on, victim, nullptr, false, random);
        const int chance = resisted(150, DamageType::Ice, on, victim, nullptr, false, random);
        if (chance < below(random, 100) || is_in_flames(on)) {
            return false;
        }
    }
    seconds = repeated(on.frosts, victim, seconds);
    if (seconds <= 0) {
        return false;
    }
    on.burn = {};
    raise(on, Condition::Frozen, seconds);
    hold(on, victim, seconds, action::frozen);
    return true;
}

bool StatusRules::burn(StatusEffects& on, const Being& victim, StatusEffects::Burn fire, std::optional<DamageType> type,
                       std::minstd_rand& random) const {
    const bool is_harmless = is_in_flames(on);
    if (type) {
        fire.left = resisted_time(fire.left, *type, on, victim, nullptr, false, random);
        if (is_harmless) {
            return false;
        }
    }
    if (fire.left <= 0) {
        return false;
    }
    const int unit_ms = fire.sprite == 0 ? 500 : 1000;
    fire.next = static_cast<float>(unit_ms / 2 + below(random, unit_ms / 4)) / 1000.0F;
    fire.strength = std::max(fire.strength, 2);
    kindle(on, fire);
    if (is_harmless) {
        on.burn.left = fire.left;
        on.burn.strength = 0;
    }
    return true;
}

bool StatusRules::poison(StatusEffects& on, const Being& victim, int level, const Being* by, bool is_from_hit,
                         std::minstd_rand& random) const {
    const auto drawn = [&] { return resisted(100 * level, DamageType::Poison, on, victim, by, false, random); };
    int left = drawn();
    if (left > 0 && !is_from_hit) {
        left = std::min(left, drawn());
    }
    return left >= 1 && take_poison(on, std::min(left / 100 + 1, level), random);
}

bool StatusRules::take_poison(StatusEffects& on, int level, std::minstd_rand& random) const {
    on.next_poison = 0;
    if (level <= on.poison) {
        return false;
    }
    if (on.poison == 0) {
        on.poison_wanes = static_cast<float>(1 + below(random, static_cast<int>(poison_wanes_every)));
    }
    on.poison = level;
    return true;
}

bool StatusRules::turn_to_stone(StatusEffects& on, const Being& victim, const Being* by,
                                std::minstd_rand& random) const {
    if (!is_alive(on, victim) || is_untouchable(on, victim, by)) {
        return false;
    }
    const int left = resisted(100, DamageType::Petrification, on, victim, by, true, random);
    if (below(random, 125) >= left) {
        return false;
    }
    constexpr float seconds_per_hour = 3600;
    hold(on, victim, seconds_per_hour, action::asleep);
    on.stone = true;
    return true;
}

bool StatusRules::possess(StatusEffects& on, const Being& victim, std::size_t owner, float seconds, const Being& by,
                          std::minstd_rand& random) const {
    if (!steam_version_ || victim.is_player || on.owner || !is_alive(on, victim) || is_untouchable(on, victim, &by)) {
        return false;
    }
    const int chance = 5 * (17 + by.level - victim.level);
    if (below(random, 100) >= resisted(chance, DamageType::Petrification, on, victim, &by, true, random)) {
        return false;
    }
    on.owner = owner;
    on.owned_seconds = seconds;
    return true;
}

bool StatusRules::cure(StatusEffects& on, const Being& victim, Cure what) const {
    if (!is_alive(on, victim)) {
        return false;
    }
    const auto end = [&](Condition condition) {
        const bool had = on.has(condition);
        left_of(on, condition) = 0;
        return had;
    };
    switch (what) {
    case Cure::Blindness: return end(Condition::Blind);
    case Cure::Insanity: return end(Condition::Insane);
    case Cure::Poison: return std::exchange(on.poison, 0) > 0;
    case Cure::Illness: return end(Condition::Ill);
    case Cure::Disease:
        if (!on.diseased) {
            return false;
        }
        on.diseased = false;
        end(Condition::Ill);
        return true;
    case Cure::Silence: return end(Condition::Silenced);
    case Cure::Fear: {
        const bool was_charmed = end(Condition::Charmed);
        return end(Condition::Afraid) || was_charmed;
    }
    case Cure::Possession: {
        const bool had = on.owner.has_value();
        on.owner.reset();
        on.owned_seconds = 0;
        return had;
    }
    case Cure::Curse: return false;
    case Cure::Holds: {
        const bool had = is_held(on);
        end_holds(on);
        return had;
    }
    }
    return false;
}

void StatusRules::loosen(StatusEffects& on, const Being& victim, float seconds) const {
    if (!is_held(on)) {
        return;
    }
    on.held = std::max(on.held - seconds, 0.0F);
    on.rooted = std::max(on.rooted - seconds, 0.0F);
    if (on.held <= 0 || on.rooted <= 0) {
        cure(on, victim, Cure::Holds);
    }
}

void StatusRules::release(StatusEffects& on, const Being& victim) const {
    if (cure(on, victim, Cure::Holds)) {
        on.held = 0;
        on.rooted = 0;
    }
}

int StatusRules::healed(const StatusEffects& on, int amount, std::minstd_rand& random) const {
    return on.diseased ? amount / 4 + below(random, amount / 2) : amount;
}

void StatusRules::wake(StatusEffects& on) const {
    constexpr float max_waking_seconds = 0.5F;
    const bool is_bound =
        on.has(Condition::Frozen) || on.has(Condition::InVines) || on.has(Condition::Paralysed);
    if (is_bound || !(on.has(Condition::Asleep) || on.has(Condition::Charmed))) {
        return;
    }
    left_of(on, Condition::Asleep) = 0;
    left_of(on, Condition::Charmed) = 0;
    on.held = std::min(on.held, max_waking_seconds);
    on.rooted = std::min(on.rooted, max_waking_seconds);
}

void StatusRules::die(StatusEffects& on) const {
    for (const auto each :
         {Condition::Asleep, Condition::Paralysed, Condition::InVines, Condition::Ill, Condition::Charmed}) {
        left_of(on, each) = 0;
    }
    on.statuses.clear();
    on.enchantment = {};
    on.held = 0;
    on.rooted = 0;
    on.hold_action = 0;
    on.flees = 0;
}

void StatusRules::come_back(StatusEffects& on) const {
    StatusEffects back;
    back.statuses = std::move(on.statuses);
    back.held = 1;
    back.rooted = 1;
    give_status(back, Status::Untouchable, 3);
    on = std::move(back);
}

StatusUpdate StatusRules::update(StatusEffects& on, const Being& victim, float seconds, std::minstd_rand& random,
                                 bool only_statuses) const {
    StatusUpdate result;
    const bool alive = is_alive(on, victim);
    const auto count_down = [&](float& left) { left = std::max(left - seconds, 0.0F); };

    for (auto& given : on.statuses) {
        if (steam_version_ && given.status == Status::Sneaking) {
            continue;
        }
        count_down(given.left);
        if (given.left <= 0 || (steam_version_ && given.status == Status::DivineAura && on.aura < 1)) {
            result.ended.push_back(given.status);
        }
    }
    std::erase_if(on.statuses, [&](const StatusEffects::Given& given) {
        return std::ranges::find(result.ended, given.status) != result.ended.end();
    });
    if (on.enchantment.spell != 0) {
        count_down(on.enchantment.left);
        if (on.enchantment.left <= 0) {
            on.enchantment = {};
        }
    }

    auto& burns = on.burn;
    if (burns.left > 0) {
        const bool is_wound = burns.sprite == 0;
        count_down(burns.left);
        const float third = burns.total_seconds / 3.0F;
        if (burns.left > 2.0F * third) {
            burns.size += burns.growth * seconds;
        } else if (burns.left < third && !is_in_flames(on)) {
            burns.size -= third * burns.size * seconds;
        }
        if (burns.left <= 0 || burns.size <= 0) {
            burns = {};
        } else if (burns.strength > 0) {
            if (seconds < burns.next) {
                burns.next -= seconds;
            } else {
                const int unit_ms = is_wound ? 500 : 1000;
                burns.next = static_cast<float>(unit_ms + below(random, unit_ms / 2)) / 1000.0F;
                const int damage = 1 + below(random, burns.strength);
                burns.strength = std::max(static_cast<int>(static_cast<float>(burns.strength) * 0.9F), 1);
                if (alive) {
                    result.damage = resisted(damage, is_wound ? DamageType::Petrification : DamageType::Fire, on,
                                             victim, nullptr, false, random);
                }
            }
        }
    }

    count_down(on.flees);
    if (only_statuses) {
        return result;
    }
    count_down(on.rooted);
    if (on.rooted <= 0) {
        on.hold_action = 0;
    }
    on.held = std::max(on.held - (on.has(Status::Slowed) ? 0.5F * seconds : seconds), 0.0F);
    if (on.held <= 0 && victim.hit_points > 0 && is_held(on)) {
        end_holds(on);
        result.freed = true;
    }
    for (const auto each : {Condition::Ill, Condition::Afraid, Condition::Charmed, Condition::Silenced}) {
        count_down(left_of(on, each));
    }
    if (steam_version_) {
        count_down(left_of(on, Condition::Blind));
    }
    if (on.owned_seconds > 0) {
        count_down(on.owned_seconds);
        if (on.owned_seconds <= 0) {
            on.owner.reset();
        }
    }
    for (auto* earlier : {&on.holds, &on.frosts}) {
        count_down(earlier->forget_seconds);
        if (earlier->forget_seconds <= 0) {
            earlier->count = 0;
        }
    }

    if (on.poison > 0 && alive) {
        const int resistance = victim.resistances[static_cast<std::size_t>(DamageType::Poison)];
        on.poison_wanes -= seconds;
        if (on.poison_wanes <= 0) {
            on.poison_wanes += poison_wanes_every;
            on.poison -= below(random, 100 * (on.poison + 1)) < resistance ? 1 : 0;
        }
        if (seconds < on.next_poison) {
            on.next_poison -= seconds;
        } else if (on.poison > 0) {
            const float every = 60.0F * std::pow(0.6F, static_cast<float>(on.poison - 1));
            on.next_poison = every * (1.0F + static_cast<float>(resistance) / 50.0F);
            result.poisoned = true;
        }
    }
    return result;
}

HitTaken StatusRules::hit(StatusEffects& on, const Being& victim, StatusEffects& attacker_statuses,
                          const Being& attacker, const HitDealt& dealt, std::minstd_rand& random) const {
    const auto chance = [&](int percent) { return below(random, 100) < percent; };
    const auto type = DamageType::Petrification;
    HitTaken taken{false, dealt.effect};
    const int half = std::max(dealt.force / 2, 1);
    StatusEffects::Burn fire;
    fire.place = {0, victim.height / 2.0F, 0};
    fire.size = 512;
    fire.growth = 128;
    fire.strength = half;
    const float burn_seconds = 0.25F * static_cast<float>(half + 6);

    if (is_alive(on, victim) && !is_untouchable(on, victim, &attacker)) {
        float hold_seconds = 0;
        auto pose = action::paralysed;
        switch (attacker.is_player ? 0 : attacker.body_type) {
        case 8:
        case 35: hold_seconds = chance(25) ? 3.0F : 0.0F; break;
        case 69:
        case 72:
        case 74:
        case 79:
        case 83:
            if (chance(25)) {
                hold_seconds = 5;
                pose = action::stunned;
            }
            break;
        default: break;
        }
        bool bleeds = false;
        bool freezes = false;
        float fear_seconds = 0;
        for (const auto& [effect, percent, strength] : dealt.item.hit_effects) {
            if (effect == 0 || !chance(percent)) {
                continue;
            }
            const auto time = static_cast<float>(strength);
            switch (effect) {
            case 1:
                if (const float left = resisted_time(time, type, on, victim, &attacker, true, random); left > 0) {
                    raise(on, Condition::Asleep, left);
                    hold(on, victim, left, action::asleep);
                }
                break;
            case 2:
            case 3:
            case 4:
                hold_seconds = time;
                pose = effect == 2 ? action::paralysed : effect == 3 ? action::stunned : action::asleep;
                break;
            case 5: fear_seconds = time; break;
            case 6: raise(on, Condition::Blind, resisted_time(time, type, on, victim, &attacker, false, random)); break;
            case 7: poison(on, victim, strength, &attacker, true, random); break;
            case 8:
                if (chance(resisted(50, DamageType::Poison, on, victim, &attacker, false, random))) {
                    on.diseased = true;
                }
                break;
            case 9:
                hold_seconds = time;
                freezes = true;
                break;
            case 11:
                if (!on.has(Condition::InVines)) {
                    const float once =
                        repeated(on.holds, victim, resisted_time(time, type, on, victim, &attacker, false, random));
                    if (const float left = resisted_time(once, type, on, victim, &attacker, true, random); left > 0) {
                        apply_condition(on, victim, Condition::InVines, left, &attacker, random);
                    }
                }
                break;
            case 12: turn_to_stone(on, victim, &attacker, random); break;
            // 1.5C `0042b7e0`, Steam `00437510`.
            case 13: {
                const int weak = std::max(125 - victim.hit_points, 0) - 2 * victim.level;
                const int resistance = victim.resistances[static_cast<std::size_t>(type)];
                taken.kills = below(random, 150) < weak - weak * resistance / 200;
                break;
            }
            case 15: bleeds = true; break;
            default: break;
            }
        }
        if (bleeds && victim.bleeds) {
            fire.left = std::min(burn_seconds, 5.0F);
            burn(on, victim, fire, std::nullopt, random);
        }
        if (fear_seconds > 0) {
            raise(on, Condition::Afraid, resisted_time(fear_seconds, type, on, victim, &attacker, true, random));
        }
        if (hold_seconds > 0 && freezes) {
            freeze(on, victim, hold_seconds, true, random);
        } else if (hold_seconds > 0) {
            const float left =
                repeated(on.holds, victim, resisted_time(hold_seconds, type, on, victim, &attacker, false, random));
            if (left > 0) {
                raise(on, Condition::Paralysed, left);
                hold(on, victim, left, pose);
            }
        }
    }

    auto& shown = taken.shown;
    const auto touches = [&](Status status) { return !dealt.missile && attacker_statuses.has(status); };
    const auto show = [&](std::uint8_t number, std::uint8_t sprite) {
        shown.number = shown.number == 0 ? number : shown.number;
        shown.burn = shown.burn == 0 ? sprite : shown.burn;
    };
    const bool burning = touches(Status::BurningHands);
    const bool is_crystal_touch = steam_version_ && !burning && touches(Status::OfCrystal);
    if (burning) {
        show(5, 110);
    } else if (is_crystal_touch) {
        show(4, 126);
    } else if (steam_version_ && touches(Status::RuneStrike)) {
        show(1, 0);
    } else if (steam_version_ && touches(Status::Bloodlust)) {
        show(9, 0);
    }

    constexpr float attack_chill_cost = 2.5F;
    float chill = dealt.effect.chill;
    if (touches(Status::FreezingTouch)) {
        chill = std::max(chill, std::trunc(dealt.touch.chill));
        spend(attacker_statuses, Status::FreezingTouch, attack_chill_cost);
    } else if (steam_version_ && !dealt.missile) {
        spend(attacker_statuses, attacker_statuses.has(Status::RuneStrike) ? Status::RuneStrike : Status::Bloodlust,
              attack_chill_cost);
    }
    if (chill > 0) {
        freeze(on, victim, chill, true, random);
    }
    if (shown.burn != 0) {
        fire.sprite = shown.burn;
        fire.left = std::min(burn_seconds, steam_version_ ? 6.0F : 5.0F);
        if (burning || is_crystal_touch) {
            spend(attacker_statuses, burning ? Status::BurningHands : Status::OfCrystal, fire.left / 2.0F);
            fire.left += std::min(0.1F * std::trunc(dealt.touch.burn), 5.0F);
            fire.strength += static_cast<int>(dealt.touch.strength);
        }
        burn(on, victim, fire, is_crystal_touch ? DamageType::Magic : DamageType::Fire, random);
    }
    return taken;
}

WeaponSpell StatusRules::weapon_spell(std::uint8_t spell) const {
    const auto seconds = [&](float in_steam) { return steam_version_ ? in_steam : 0.0F; };
    switch (spell) {
    case 7: return {10, 50, {1, 95}, seconds(60)};
    case 96: return {20, 35, {10, 115}, seconds(30)};
    case 107:
    case 117:
        return steam_version_ ? WeaponSpell{10, 25, {9, 30}, spell == 107 ? 30.0F : 20.0F}
                              : WeaponSpell{5, 20, {9, 30}};
    default: return {};
    }
}

int StatusRules::armour_percent(const StatusEffects& on) const {
    return (on.has(Status::RuneArmour) ? 15 : 0) + (on.has(Status::RuneWarrior) ? 5 : 0) +
           (on.has(Condition::InVines) ? 10 : 0) - (on.has(Status::Softened) ? 25 : 0);
}

void StatusRules::weigh(Fighter& attacker, const StatusEffects& attacker_statuses, Fighter& target,
                        const StatusEffects& target_statuses, bool missile, std::minstd_rand& random) const {
    const auto& by = attacker_statuses;
    const auto& on = target_statuses;
    const auto spell = missile ? WeaponSpell{} : weapon_spell(by.enchantment.spell);
    const bool is_open = is_helpless(on) || on.has(Condition::Blind);

    int strike = spell.strike;
    if (by.has(Condition::Blind)) {
        strike -= steam_version_ ? 20 : missile ? 15 : 10;
    } else if (by.has(Condition::Afraid)) {
        strike -= steam_version_ ? 5 : 2;
    }
    if (steam_version_ || !missile) {
        strike += by.has(Status::RuneWarrior) ? 5 : 0;
        strike += by.has(Status::Unseen) ? 4 : by.has(Status::Faint) ? 2 : 0;
    }
    if (is_helpless(on)) {
        strike += steam_version_ ? 20 : 10;
    } else if (on.has(Condition::Blind)) {
        strike += 5;
    } else if (on.has(Condition::Afraid)) {
        strike += 2;
    }
    if (on.has(Status::Unseen)) {
        strike -= 25;
    } else if (on.has(Status::Faint) || (steam_version_ && on.has(Status::Sneaking))) {
        strike -= 15;
    }
    // One for each quarter of a second that the target cannot move yet.
    strike += std::min(static_cast<int>(4.0F * std::max(on.held, on.rooted)), steam_version_ ? 3 : 5);
    strike += on.hold_action != 0 ? 4 : 0;

    const auto either = [&](Status status) { return by.has(status) || on.has(status); };
    if (has_magic_shield(on)) {
        target.shield = 5;
        target.shield_left = 100;
    }
    if (steam_version_) {
        attacker.skill += strike;
        attacker.damage_bonus_percent +=
            spell.damage_bonus_percent + (!missile && by.has(Status::RuneWarrior) ? 35 : 0);
        if (missile) {
            attacker.damage_bonus_percent += on.has(Status::Berserk) ? below(random, 100) : 0;
        } else {
            attacker.damage_bonus_percent += either(Status::Berserk) ? 100 : 0;
            attacker.never_misses = touch_weapon(by).has_value();
        }
        attacker.weakened = by.has(Status::Weakened);
        if (is_open) {
            target.dodges = Fighter::Dodges::None;
        } else if (on.has(Condition::Afraid)) {
            target.dodges = Fighter::Dodges::Half;
            target.dodge /= 2;
        }
        target.dodge += on.has(Status::RuneWarrior) ? 5 : 0;
        target.armour_percent = armour_percent(on);
        return;
    }
    if (is_open) {
        target.parry = target.worn_parry;
        target.parry_skill = 0;
    }
    target.armour += on.has(Condition::InVines) ? 10 : 0;
    if (missile) {
        attacker.strike += 2 * strike;
        return;
    }
    strike += by.has(Status::RuneStrike) ? 2 : 0;
    attacker.strike += 2 * strike;
    // A fault of the game: the softened target is the harder to hit.
    if (on.has(Status::Softened)) {
        attacker.strike = attacker.strike / 2 - 20;
    }
    attacker.damage_bonus_percent += spell.damage_bonus_percent + (by.has(Status::RuneWarrior) ? 35 : 0);
    if (by.has(Status::Weakened)) {
        attacker.damage_bonus_percent = attacker.damage_bonus_percent / 2 - 50;
    }
    attacker.damage_bonus_percent += either(Status::Berserk) ? 100 : either(Status::Bloodlust) ? 50 : 0;
    if (on.has(Status::RuneWarrior)) {
        target.parry += is_open ? 0 : 5;
        target.armour += 5;
    }
    target.armour += on.has(Status::RuneArmour) ? 5 : 0;
}

std::optional<TouchWeapon> StatusRules::touch_weapon(const StatusEffects& attacker_statuses) const {
    if (!steam_version_) {
        return std::nullopt;
    }
    constexpr std::array<std::pair<Status, TouchWeapon>, 5> weapons{{{Status::BurningHands, {40, {1, 9, 9}}},
                                                                     {Status::FreezingTouch, {39, {1, 6, 6}}},
                                                                     {Status::OfCrystal, {82, {1, 7, 8}}},
                                                                     {Status::RuneStrike, {29, {1, 6, 7}}},
                                                                     {Status::Bloodlust, {46, {1, 6, 6}}}}};
    for (const auto& [status, weapon] : weapons) {
        if (attacker_statuses.has(status)) {
            return weapon;
        }
    }
    return std::nullopt;
}

formats::Dice StatusRules::spitting_shield_damage() const {
    return steam_version_ ? formats::Dice{1, 7, 5} : formats::Dice{1, 4, 2};
}

int StatusRules::vengeance_damage(int damage, std::minstd_rand& random) const {
    return damage / 3 + 1 + below(random, damage / 6);
}

int StatusRules::healing_of_bloodlust(int damage, std::minstd_rand& random) const {
    const int fifth = damage / 5;
    return 1 + 2 * fifth + below(random, fifth + 1);
}

float StatusRules::wait_after_attack(const StatusEffects& on, float seconds, bool melee) const {
    if (melee && on.has(Status::RuneWarrior)) {
        seconds *= 0.75F;
    }
    if (on.has(Status::Quickened)) {
        seconds *= steam_version_ ? 0.65F : 0.5F;
    }
    return seconds;
}

float StatusRules::effective_cast_time(const StatusEffects& on, float seconds) const {
    if (steam_version_) {
        return on.has(Status::Flash) ? std::min(seconds, 0.5F) : seconds;
    }
    return on.has(Status::Quickened) ? 0.5F * seconds : seconds;
}

float StatusRules::pace(const StatusEffects& on, bool is_player) const {
    if (!steam_version_) {
        return 1;
    }
    return is_player ? (on.has(Status::Quickened) ? 1.35F : 1.0F) : (on.has(Status::Slowed) ? 0.5F : 1.0F);
}

int StatusRules::transparency(const StatusEffects& on) const {
    if (on.has(Status::Unseen)) {
        return 192;
    }
    if (steam_version_ && on.has(Status::Sneaking)) {
        return 160;
    }
    return on.has(Status::Faint) ? 124 : 0;
}

std::vector<ShownEffect> StatusRules::effects_of(Status status, std::optional<std::uint8_t> shield) const {
    constexpr std::uint8_t right_hand = 0;
    constexpr std::uint8_t left_hand = 1;
    using Effects = std::vector<ShownEffect>;
    const auto shield_effects = [&](std::uint8_t kind) { return shield ? Effects{{kind, *shield}} : Effects{}; };
    const auto when = [](bool shown, ShownEffect effect) { return shown ? Effects{effect} : Effects{}; };
    switch (status) {
    case Status::RuneStrike: return when(!steam_version_, {1, body_socket});
    case Status::Berserk: return {{77, right_hand}, {77, left_hand}};
    case Status::Bloodlust: return when(!steam_version_, {77, right_hand});
    case Status::Weakened: return when(!steam_version_, {14, helm_socket});
    case Status::DivineAura: return when(steam_version_, {45, body_socket});
    case Status::Quickened: return {{6, body_socket}};
    case Status::Slowed: return {{15, helm_socket}};
    case Status::RuneArmour: return {{50, body_socket}};
    case Status::Softened: return when(!steam_version_, {13, helm_socket});
    case Status::BreathOfAir: return {{49, body_socket}};
    case Status::Sanctuary: return {{44, body_socket}};
    case Status::Hated: return {{17, helm_socket}};
    case Status::WardOfFire: return {{48, body_socket}};
    case Status::WardOfIce: return {{46, body_socket}};
    case Status::WardOfPetrification: return {{47, body_socket}};
    case Status::RuneShield: return shield_effects(37);
    case Status::SpittingShield: {
        auto effects = shield_effects(40);
        if (shield && !steam_version_) {
            effects.push_back({38, *shield});
        }
        return effects;
    }
    case Status::AntiMagicShield: return shield_effects(38);
    default: return {};
    }
}

std::optional<ShownEffect> StatusRules::effect_of(Condition condition) const {
    switch (condition) {
    case Condition::Asleep: return ShownEffect{12, helm_socket};
    case Condition::Afraid: return ShownEffect{16, helm_socket};
    case Condition::Silenced: return ShownEffect{10, helm_socket};
    case Condition::Charmed: return ShownEffect{18, helm_socket};
    case Condition::InVines: return ShownEffect{30, body_socket};
    case Condition::Paralysed: return steam_version_ ? std::optional(ShownEffect{11, helm_socket}) : std::nullopt;
    case Condition::Poisoned: return steam_version_ ? std::optional(ShownEffect{13, helm_socket}) : std::nullopt;
    default: return std::nullopt;
    }
}

std::optional<std::uint8_t> StatusRules::emitter_of(Status status) const {
    switch (status) {
    case Status::FreezingTouch: return 74;
    case Status::BurningHands: return 58;
    case Status::RuneStrike: return steam_version_ ? std::optional<std::uint8_t>(50) : std::nullopt;
    case Status::Bloodlust: return steam_version_ ? std::optional<std::uint8_t>(60) : std::nullopt;
    case Status::OfCrystal: return steam_version_ ? std::optional<std::uint8_t>(85) : std::nullopt;
    default: return std::nullopt;
    }
}

} // namespace odl::rules
