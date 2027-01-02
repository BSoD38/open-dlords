#include "engine/rules/attack_sounds.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <utility>

namespace odl::rules {

namespace {

using Pair = std::array<std::uint16_t, 2>;

enum SoundClass : std::uint16_t { Large, Medium, Small, Fist, Kick, Arrow, Magic, class_count };

constexpr Pair spell{478, 479};

// By the class and the material: flesh, three kinds of armour, and the monster types 9 or 10 and 3 or 4.
// 1.5C `00601a28`, Steam `007524f0`. The fourth armour is never rolled.
enum Material : std::uint8_t { Flesh, FirstArmour, OfType9Or10 = 5, OfType3Or4, material_count };
constexpr std::array<std::array<Pair, material_count>, class_count> impacts{{
    {{{415, 416}, {417, 418}, {419, 420}, {421, 422}, {421, 422}, {423, 424}, {423, 424}}},
    {{{425, 426}, {427, 428}, {429, 430}, {431, 432}, {431, 432}, {433, 434}, {433, 434}}},
    {{{435, 436}, {437, 438}, {439, 440}, {441, 442}, {443, 444}, {434, 445}, {434, 445}}},
    {{{446, 448}, {427, 428}, {429, 430}, {431, 432}, {431, 432}, {433, 434}, {433, 434}}},
    {{{449, 450}, {417, 418}, {419, 420}, {421, 422}, {421, 422}, {423, 424}, {423, 424}}},
    {{{434, 445}, {452, 453}, {454, 455}, {456, 457}, {458, 459}, {434, 445}, {434, 445}}},
    {{spell, spell, spell, spell, spell, spell, spell}},
}};
// 1.5C `00601bb0`, Steam `00752678`.
constexpr std::array<Pair, class_count> misses{
    {{460, 461}, {462, 463}, {464, 465}, {0, 0}, {0, 0}, {464, 465}, {0, 0}}};
// By the class of the weapon and of the shield. 1.5C `00601c58`.
constexpr std::array<std::array<Pair, 3>, class_count> guards{{
    {{{485, 486}, {421, 422}, {421, 422}}},
    {{{487, 488}, {431, 432}, {431, 432}}},
    {{{489, 490}, {441, 442}, {443, 444}}},
    {{{487, 488}, {431, 432}, {431, 432}}},
    {{{485, 486}, {421, 422}, {421, 422}}},
    {{{491, 492}, {456, 457}, {458, 459}}},
    {{spell, spell, spell}},
}};

std::size_t random_below(std::minstd_rand& random, std::size_t below) {
    return std::uniform_int_distribution<std::size_t>(0, below - 1)(random);
}

std::int32_t either(const Pair& pair, std::minstd_rand& random) {
    return pair[random_below(random, 2)];
}

std::uint16_t known(std::uint16_t sound_class) {
    return sound_class < class_count ? sound_class : std::uint16_t{Medium};
}

// A swing never sounds like `last`, if its class has another sound. 1.5C `00601be8`.
std::int32_t swing_of(std::uint16_t sound_class, std::int32_t last, std::minstd_rand& random) {
    constexpr std::array<std::pair<std::int32_t, std::size_t>, class_count> swings{
        {{466, 4}, {470, 4}, {474, 4}, {474, 4}, {470, 4}, {0, 0}, {493, 2}}};
    const auto [first, count] = swings[known(sound_class)];
    if (count == 0) {
        return 0;
    }
    const bool has_previous = last >= first && last < first + static_cast<std::int32_t>(count);
    const auto number = first + static_cast<std::int32_t>(random_below(random, has_previous ? count - 1 : count));
    return has_previous && number >= last ? number + 1 : number;
}

} // namespace

std::vector<AttackSound> sounds_of(const Move& move, std::size_t body_type, bool by_magic) {
    constexpr float hit_lead_seconds = 0.1F;
    constexpr std::uint8_t spits = 3;
    constexpr std::uint8_t ground_contact = 0xF;
    constexpr std::size_t fights_with_kicks = 77;
    std::optional<std::uint16_t> sound_class;
    if (by_magic || move.style == spits) {
        sound_class = Magic;
    } else if (body_type == fights_with_kicks || (is_kick(move.style) && move.style != jump_kick_style)) {
        sound_class = Kick;
    }
    std::vector<AttackSound> sounds;
    for (const float after : move.swings) {
        sounds.push_back({AttackSound::Of::Swing, after, sound_class});
    }
    if (sounds.empty()) {
        for (const auto& hit : move.hits) {
            sounds.push_back({AttackSound::Of::Swing, hit.after - hit_lead_seconds, sound_class});
        }
    }
    if (move.style == ground_contact && (body_type == 25 || body_type == 152)) {
        for (const auto& hit : move.hits) {
            sounds.push_back({AttackSound::Of::Ground, hit.after});
        }
    }
    return sounds;
}

std::vector<AttackSound> sounds_of(const Shot& shot) {
    using Of = AttackSound::Of;
    if (shot.is_drawn_silently <= 0.0F) {
        return {{Of::BowDrawn, shot.appears}, {Of::BowShot, shot.leaves}};
    }
    const float after = shot.leaves - shot.is_drawn_silently;
    return {shot.sounds_like_swing ? AttackSound{Of::Swing, after, Large} : AttackSound{Of::Throw, after}};
}

// 1.5C `0041ba50`, Steam `00427eb0`.
std::vector<AttackSound> fall_sounds(std::size_t body_type) {
    const auto at = [](std::initializer_list<float> times) {
        std::vector<AttackSound> sounds;
        for (const float after : times) {
            sounds.push_back({AttackSound::Of::Ground, after});
        }
        return sounds;
    };
    switch (body_type) {
    case 8:
    case 16: return at({0.75F});
    case 25:
    case 40:
    case 152: return at({1.25F});
    case 35: return at({3.0F, 3.55F});
    case 36:
    case 73:
    case 146: return at({1.9F});
    case 69:
    case 72:
    case 74: return at({3.73F, 4.03F});
    case 79: return at({3.0F});
    case 83: return at({2.0F, 4.0F});
    default: return {};
    }
}

void ComingSounds::start(const std::vector<AttackSound>& sounds, float attack_speed) {
    last_swing_ = 0;
    for (auto sound : sounds) {
        sound.after /= attack_speed;
        coming_.push_back(sound);
    }
}

void ComingSounds::pass_time(float seconds) {
    for (auto& sound : coming_) {
        sound.after -= seconds;
    }
}

bool ComingSounds::is_due() const {
    return std::ranges::any_of(coming_, [](const AttackSound& sound) { return sound.after <= 0.0F; });
}

std::optional<std::int32_t> ComingSounds::take_due(std::uint16_t weapon, std::minstd_rand& random) {
    const auto due = std::ranges::find_if(coming_, [](const AttackSound& sound) { return sound.after <= 0.0F; });
    if (due == coming_.end()) {
        return std::nullopt;
    }
    const auto sound = *due;
    coming_.erase(due);
    switch (sound.of) {
    case AttackSound::Of::Swing: return last_swing_ = swing_of(sound.sound_class.value_or(weapon), last_swing_, random);
    case AttackSound::Of::BowDrawn: return 480;
    case AttackSound::Of::BowShot: return either({481, 482}, random);
    case AttackSound::Of::Throw: return 483;
    case AttackSound::Of::Ground: return giant_ground_hit;
    }
    return std::nullopt;
}

// 1.5C `00426d60` and `00428ba0`, Steam `0042b0d0` and `0042d9b0`.
std::vector<std::int32_t> sounds_of(const AttackResult& result, const Impact& impact, bool steam_version,
                                    std::minstd_rand& random) {
    using Outcome = AttackResult::Outcome;
    const auto type = impact.target_type;
    const auto material = type == 9 || type == 10  ? std::size_t{OfType9Or10}
                          : type == 3 || type == 4 ? std::size_t{OfType3Or4}
                                                   : FirstArmour + random_below(random, 3);
    const bool is_special = material >= OfType9Or10;
    auto by = known(impact.sound_class);
    if (impact.kicks && by == Fist) {
        by = Kick;
    }
    const auto& row = impacts[impact.by_magic ? std::uint16_t{Magic} : by];
    std::vector<std::int32_t> heard;
    if (result.has_hit_shield()) {
        const auto shield = impact.shield ? std::min<std::size_t>(*impact.shield, 2) : 0;
        heard.push_back(either(impact.has_magic_shield_up ? spell
                               : impact.shield     ? guards[by][shield]
                                                   : row[material],
                               random));
    }
    switch (result.outcome) {
    case Outcome::Blocked: break;
    case Outcome::Hit:
        if (result.damage > 0) {
            heard.push_back(is_special                           ? either(row[material], random)
                            : impact.by_magic || impact.missile ? either(row[Flesh], random)
                                                                 : wound(result.damage, random));
        }
        break;
    // In the Collector's Edition this is a miss.
    case Outcome::Parried:
        if (steam_version) {
            heard.push_back(either(row[material], random));
            break;
        }
        [[fallthrough]];
    case Outcome::Missed:
    case Outcome::Dodged:
        if (!impact.missile && !is_special && (impact.is_by_player || random_below(random, 2) == 0)) {
            heard.push_back(either(impact.by_magic ? spell : misses[by], random));
        }
        break;
    case Outcome::Absorbed: heard.push_back(either(row[material], random)); break;
    }
    return heard;
}

// 1.5C `00424fd0`, Steam `00425120`.
std::int32_t wound(int damage, std::minstd_rand& random) {
    if (damage <= 0) {
        return 0;
    }
    const bool heavier = random_below(random, 2) == 0;
    const auto as = damage < 3    ? Small
                    : damage < 6  ? (heavier ? Medium : Small)
                    : damage < 15 ? (heavier ? Large : Medium)
                                  : Large;
    return either(impacts[as][Flesh], random);
}

} // namespace odl::rules
