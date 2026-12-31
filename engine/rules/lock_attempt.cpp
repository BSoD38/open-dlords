#include "engine/rules/lock_attempt.h"

#include "engine/rules/dice.h"
#include "engine/rules/inventory.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace odl::rules {

namespace {

using data::SceneRules;

struct Skills {
    int pick_locks;
    int inspect;
    int disarm_trap;
    int bash;
};
constexpr Skills collectors_skills{23, 24, 25, 0};
constexpr Skills steam_skills{29, 28, 30, 36};

// In the units that the speed of the pointer is in (1.5C `005d4704`, Steam `006c7198`).
struct Ring {
    float place;
    float length;
};
constexpr Ring collectors_ring{28, 195};
constexpr Ring steam_ring{39, 272};

// 1.5C `0043f970`, Steam `0044cf00`.
int heraldry_bonus(const data::Character& member) {
    return (has_heraldry(member, 17) ? 10 : 0) + (has_heraldry(member, 27) ? 10 : 0) +
           (has_heraldry(member, 39) ? 5 : 0);
}

std::size_t count_to_find(int level) {
    int count = 1;
    for (int rest = level - 1; rest > 0; rest -= count) {
        ++count;
    }
    return std::min(static_cast<std::size_t>(count), LockAttempt::most_to_find);
}

template <std::size_t size>
std::array<std::uint8_t, size> shuffled(std::minstd_rand& random) {
    std::array<std::uint8_t, size> values;
    std::iota(values.begin(), values.end(), std::uint8_t{0});
    for (std::size_t i = size - 1; i > 0; --i) {
        std::swap(values[i], values[static_cast<std::size_t>(below(random, static_cast<int>(i) + 1))]);
    }
    return values;
}

} // namespace

// 1.5C `0043eda0`, Steam `0044cb80`.
LockAttempt::LockAttempt(bool steam_version, const data::Character& member, int effect, int level, bool jammed,
                         const SceneRules& rules, std::minstd_rand& random)
    : steam_version_(steam_version), lock_(effect == 0), level_(level), jammed_(jammed) {
    const auto& skills = steam_version ? steam_skills : collectors_skills;
    const auto from_skill = [&, bonus = heraldry_bonus(member)](int skill) {
        return 25 * (skill_of(member, skill) - level + 2) + bonus;
    };
    base_ = from_skill(lock_ ? skills.pick_locks : skills.disarm_trap);
    choose(nullptr);
    inspect_chance_ = std::clamp(from_skill(skills.inspect), 0, 100);
    // Of a member's attributes, the Collector's Edition takes the numbers without what it wears.
    bash_chance_ = steam_version ? std::clamp(25 + 15 * (skill_of(member, skills.bash) - level), 5, 95)
                                 : std::clamp(member.attributes[data::Intellect] + 5 +
                                                  2 * (member.attributes[data::Strength] - 5 * level),
                                              1, 90);

    const auto symbols = shuffled<SceneRules::symbols>(random);
    const auto wanted = count_to_find(level);
    if (lock_) {
        for (; count_ < wanted; ++count_) {
            to_find_[count_].symbol = symbols[count_];
        }
    } else {
        const auto own = static_cast<std::size_t>(effect) < rules.trap_symbols.size() ? rules.trap_symbols[effect] : 0;
        for (std::uint8_t symbol = 0; symbol < SceneRules::symbols && count_ < wanted; ++symbol) {
            if ((own >> symbol & 1U) != 0) {
                to_find_[count_++].symbol = symbol;
            }
        }
    }
    const auto order = shuffled<places>(random);
    std::size_t placed = 0;
    for (; placed < count_; ++placed) {
        ring_[order[placed]] = to_find_[placed].symbol;
    }
    for (const auto symbol : symbols) {
        if (placed < places && std::ranges::find(to_find(), symbol, &ToFind::symbol) == to_find().end()) {
            ring_[order[placed++]] = symbol;
        }
    }
}

// In places a second (1.5C `0043f070`, Steam `0044cec0`).
float LockAttempt::speed() const {
    return std::max(16.0F, 120.0F - static_cast<float>(chance_) * 1.12F) /
           (steam_version_ ? steam_ring : collectors_ring).place;
}

bool LockAttempt::all_found() const { return std::ranges::all_of(to_find(), &ToFind::found); }

// A lock jams unless a number drawn below the chance is above its level and 5 more.
LockAttempt::Outcome LockAttempt::failed(bool by_bash, std::minstd_rand& random) {
    if (!lock_) {
        return by_bash ? Outcome::BashFailed : Outcome::Failed;
    }
    if (below(random, by_bash ? bash_chance_ : chance_) <= level_ + 5) {
        return Outcome::Failed;
    }
    return by_bash ? Outcome::BashFailed : Outcome::Missed;
}

LockAttempt::Outcome LockAttempt::end(Outcome outcome) {
    ended_ = true;
    return outcome;
}

void LockAttempt::start() {
    if (can_start()) {
        countdown_ = countdown_seconds;
    }
}

std::optional<LockAttempt::Outcome> LockAttempt::bash(std::minstd_rand& random) {
    if (!can_start()) {
        return std::nullopt;
    }
    if (!steam_version_) {
        automatic_ = true;
        running_ = true;
        chance_ = bash_chance_;
        return std::nullopt;
    }
    const int half = bash_chance_ / 2;
    bash_progress_ += (half + below(random, half)) / static_cast<int>(std::max<std::size_t>(count_, 1));
    if (bash_progress_ > 75 && below(random, 25) < bash_progress_ - 75) {
        return end(Outcome::Bashed);
    }
    if (below(random, bash_chance_ + 40) >= 10) {
        return std::nullopt;
    }
    const auto outcome = failed(true, random);
    if (outcome == Outcome::Failed) {
        jammed_ = true;
    }
    return outcome;
}

void LockAttempt::choose(const data::ItemRecord* item) {
    if (running_ || ended_) {
        return;
    }
    const bool lockpick = item != nullptr && item->category == data::ItemRecord::Tool && item->kind == 0;
    if (steam_version_) {
        chance_ = lockpick ? std::max(std::min(base_ + 25 * item->level, 99), 5 * item->level)
                           : std::clamp(base_, 1, 99);
    } else if (lockpick) {
        chance_ = std::clamp(base_ + 25 * item->level, 0, 100);
    } else if (item == nullptr) {
        chance_ = std::clamp(base_, 0, 100);
    }
}

std::optional<LockAttempt::Outcome> LockAttempt::pick(std::size_t index, std::minstd_rand& random) {
    if (ended_ || !running_ || automatic_ || index >= count_ || to_find_[index].found) {
        return std::nullopt;
    }
    const auto place = std::min(static_cast<std::size_t>(position_), places - 1);
    if (to_find_[index].symbol != ring_[place]) {
        return end(failed(false, random));
    }
    to_find_[index].found = true;
    return all_found() ? std::optional(end(Outcome::Solved)) : std::nullopt;
}

std::optional<LockAttempt::Outcome> LockAttempt::advance(float seconds, std::minstd_rand& random) {
    if (ended_) {
        return std::nullopt;
    }
    if (countdown_ > 0) {
        countdown_ -= seconds;
        if (countdown_ > 0) {
            return std::nullopt;
        }
        seconds = -countdown_;
        countdown_ = 0;
        running_ = true;
    }
    if (!running_) {
        return std::nullopt;
    }
    position_ += seconds * speed();
    if (automatic_) {
        const auto to_find = std::span(to_find_).first(count_);
        const auto reached = std::min(static_cast<std::size_t>(position_) + 1, places);
        while (places_tried_ < reached) {
            const auto wanted = std::ranges::find(to_find, ring_[places_tried_++], &ToFind::symbol);
            if (wanted == to_find.end()) {
                continue;
            }
            if (below(random, 100) >= bash_chance_) {
                return end(failed(true, random));
            }
            wanted->found = true;
            if (all_found()) {
                return end(Outcome::Bashed);
            }
        }
    }
    const auto& ring = steam_version_ ? steam_ring : collectors_ring;
    return position_ >= ring.length / ring.place ? std::optional(end(failed(false, random))) : std::nullopt;
}

} // namespace odl::rules
