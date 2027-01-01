#include "engine/rules/casting.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <initializer_list>
#include <utility>

namespace odl::rules {

namespace {

using data::Spell;
using formats::MonsterRecord;
using At = Launch::At;

constexpr std::size_t stand_and_cast = 0x3B;
constexpr std::size_t point_and_cast = 0x3A;
constexpr std::size_t one_hand_then_the_other = 0x2D;
constexpr std::size_t call_with_both_arms = 0x2F;
constexpr std::size_t stream_from_both_hands = 0x32;

// Steam `00424440`.
constexpr float steady_after_a_launch = 1.0F;

float in_seconds(int ms) { return static_cast<float>(ms) / 1000.0F; }

template <typename Value, typename Each>
bool is_one_of(Value value, std::initializer_list<Each> values) {
    return std::ranges::any_of(values, [value](Each each) { return std::cmp_equal(value, each); });
}

// What a caster does during a cast. Its missiles leave at `first`. The missile from the second hand in spell 16 and the
// healing spells of the Collector's Edition leave at `second`.
struct Motion {
    std::optional<std::size_t> action{};
    float first = 0;
    float emitters_until = 0;
    float second = 0;
    float second_until = 0;
    float busy = 0;
};

struct Breath {
    std::size_t action = 0;
    float first = 0;
    float busy = 0;
    float seconds = 3.0F;
};

std::optional<Breath> breath_of(std::uint16_t spell, const Caster& caster) {
    const auto body = [&](std::initializer_list<int> types) { return is_one_of(caster.body_type, types); };
    constexpr std::size_t breathes = 0x44;
    const std::size_t breathes_in_the_air = caster.flies ? 0x5E : breathes;
    switch (spell) {
    case 8: return Breath{breathes, 0.2F, 2.8F};
    case 9: return Breath{breathes_in_the_air, body({0x34}) ? 0.4F : body({0x3F, 0x95, 0x96}) ? 0.9F : 1.0F, 2.5F};
    case 10:
    case 20: return body({0x2B}) ? Breath{breathes, 0.73F, 2.6F} : Breath{breathes, 0.2F, 2.8F};
    case 18:
    case 26:
    case 128:
    case 129:
    case 137:
        return body({0x53})                     ? Breath{breathes_in_the_air, 0.6F, 2.7F}
               : body({0x24, 0x92})             ? Breath{breathes_in_the_air, 1.2F, 2.8F}
               : body({0x45, 0x48, 0x4A})       ? Breath{breathes_in_the_air, 1.4F, 3.5F, 3.5F}
               : body({0x57, 0x58, 0x59, 0x5A}) ? Breath{breathes_in_the_air, 0.38F, 1.8F}
               : body({0x55, 0x9C, 0x9D})       ? Breath{breathes_in_the_air, 0.93F, 2.2F}
               : body({0x3F, 0x95, 0x96})       ? Breath{breathes_in_the_air, 0.9F, 2.5F}
                                                : Breath{breathes_in_the_air, 1.0F, 2.8F};
    case 21:
    case 135:
        return body({0x25})                     ? Breath{breathes, 1.16F, 2.3F}
               : body({0x28})                   ? Breath{breathes, 0.33F, 2.6F}
               : body({0x2E, 0x33, 0x93, 0x94}) ? Breath{breathes, 0.5F, 3.0F}
               : body({0x4F})                   ? Breath{breathes, 1.13F, 3.9F, 3.9F}
                                                : Breath{breathes, 1.33F, 3.0F};
    case 22: return Breath{0x7E, 1.66F, 3.5F, 3.5F};
    case 23: return Breath{0x7E, 1.33F, 0.0F, 2.5F};
    case 25: return Breath{0xA1, 0.83F, 3.0F};
    case 24:
    case 83:
    case 138: return body({0x3F, 0x95, 0x96}) ? std::optional(Breath{0x7E, 0.83F, 2.2F, 2.2F}) : std::nullopt;
    case 35:
    case 119:
        if (caster.is_player) {
            return std::nullopt;
        }
        return body({0x55, 0x9C, 0x9D})         ? Breath{breathes_in_the_air, 0.93F, 2.2F}
               : body({0x57, 0x58, 0x59, 0x5A}) ? Breath{breathes_in_the_air, 0.38F, 1.8F}
               : body({0x2E, 0x93, 0x94})       ? Breath{breathes_in_the_air, 0.5F, 3.0F}
               : body({0x24, 0x92})             ? Breath{breathes_in_the_air, 1.2F, 2.8F}
                                                : Breath{breathes_in_the_air, 1.0F, 2.0F};
    case 37:
    case 134:
        if (caster.is_player) {
            return std::nullopt;
        }
        return body({0x4F})   ? Breath{breathes, 0.93F, 2.2F}
               : body({0x28}) ? Breath{breathes, 0.33F, 2.6F}
               : body({0x2C}) ? Breath{breathes, 0.66F, 2.4F}
                              : Breath{breathes, 1.0F, 2.0F};
    case 38: return body({0x2E, 0x93, 0x94}) ? std::optional(Breath{breathes, 0.5F, 3.0F}) : std::nullopt;
    case 70: return body({0x3F, 0x95, 0x96}) ? std::optional(Breath{breathes, 0.9F, 2.5F}) : std::nullopt;
    case 73:
        return body({0x55, 0x9C, 0x9D}) ? std::optional(Breath{breathes, 0.93F, 2.2F})
               : body({0x97})           ? std::optional(Breath{breathes, 0.45F, 3.0F})
                                        : std::nullopt;
    default: return std::nullopt;
    }
}

bool casts_like_a_player(std::size_t body_type) {
    return is_one_of(body_type, {0x3E, 0x47, 0x4E, 0x50, 0x51, 0x52, 0x54, 0x9E, 0xA0, 0xA1}) ||
           (body_type >= 0x5B && body_type <= 0x90);
}

Motion motion_of_a_player(std::size_t action, bool steam_version) {
    if (steam_version) {
        switch (action) {
        case 0x28: return {action, 0.4F, 0.5F};
        case 0x2D: return {action, 0.35F, 0.36F, 0.68F, 0.69F};
        case 0x2F: return {action, 1.5F, 1.6F, 0, 0, 1.6F};
        case 0x33: return {action, 0.2F, 0.3F};
        default: break;
        }
    }
    switch (action) {
    case 0x2D: return {action, 0.4F, 0.41F, 0.73F, 0.74F};
    case 0x2E: return {action, 0.5F, 0.6F, 0, 0, 1.5F};
    case 0x2F: return {action, 0.33F, 0.43F, 0, 0, 1.6F};
    case 0x30: return {action, 1.3F, 1.4F, 0, 0, 2.5F};
    case 0x31:
    case 0x32: return {action, 0.53F, 0.63F};
    case 0x35: return {action, 0.83F, 0.93F};
    case 0x36: return {action, 2.7F, 2.8F};
    case 0x37: return {action, 2.26F, 2.36F, 0, 0, 3.0F};
    case 0x3A: return {action, 0.9F, 0.91F};
    default: return {stand_and_cast, 0.6F, 0.7F};
    }
}

Motion motion_of_a_creature(std::size_t body_type, int spell_action) {
    const bool points = spell_action == point_and_cast;
    const auto at = [&](float first, float until, float busy = 0) {
        return Motion{points ? point_and_cast : stand_and_cast, first, until, first, until, busy};
    };
    const auto playing = [](std::size_t action, Motion motion) {
        motion.action = action;
        return motion;
    };
    switch (body_type) {
    case 7:
    case 0x1F:
    case 0x9B: return points ? at(0.6F, 0.61F) : at(0.65F, 0.75F);
    case 0x0E:
    case 0x36:
    case 0x37:
    case 0x38: return points ? at(0.9F, 0.91F) : at(0.6F, 0.7F);
    case 0x1B:
    case 0x2F:
    case 0x35: return at(1.6F, points ? 1.61F : 1.7F, 2.6F);
    case 0x25: return at(2.0F, 2.01F, 3.9F);
    case 0x26:
    case 0x39: return points ? at(0.63F, 0.64F) : at(1.0F, 1.1F);
    case 0x28: return playing(call_with_both_arms, at(0.9F, 1.0F, 3.0F));
    case 0x2D:
    case 0x9A: return points ? at(0.86F, 0.87F) : at(0.95F, 1.0F);
    case 0x34: return points ? at(0.76F, 0.77F) : at(1.06F, 1.16F);
    case 0x3F:
    case 0x95:
    case 0x96: return playing(0x7E, at(0.83F, 0.84F));
    case 0x43:
        return spell_action == call_with_both_arms ? playing(call_with_both_arms, at(1.3F, 1.3F, 2.3F))
               : points                            ? at(0.86F, 0.87F)
                                                   : at(0.95F, 1.0F);
    case 0x45:
    case 0x48:
    case 0x4A: return points ? at(0.6F, 0.61F) : at(1.3F, 1.4F);
    case 0x46: return points ? at(0.6F, 0.61F) : at(0.9F, 1.0F);
    case 0x4D: return points ? at(0.2F, 0.21F) : at(1.23F, 1.33F);
    case 0x4F: return points ? at(0.6F, 0.61F, 1.2F) : at(0.56F, 0.66F, 0.9F);
    case 0x53: return at(0.56F, points ? 0.57F : 0.66F);
    case 0x55:
    case 0x9C:
    case 0x9D:
        return spell_action == call_with_both_arms ? playing(call_with_both_arms, at(0.8F, 0.81F))
               : points                            ? at(0.8F, 0.81F)
                                                   : at(1.73F, 1.83F);
    default: return playing(10, at(0.95F, 1.0F));
    }
}

Motion motion_of(const Spell& spell, const Caster& caster) {
    const int action = spell.caster_action;
    if (caster.steam_version && action < 0) {
        return {};
    }
    if (!caster.is_player && !casts_like_a_player(caster.body_type)) {
        return motion_of_a_creature(caster.body_type, action);
    }
    const bool can_play_it = caster.is_player || is_one_of(action, {0x2D, 0x2F, 0x32, 0x3A, 0x3B}) ||
                             (caster.steam_version && action == 0x31);
    return motion_of_a_player(can_play_it ? static_cast<std::size_t>(action) : stand_and_cast, caster.steam_version);
}

struct Hands {
    int first = 0;
    int second = 1;
};

Hands hands_of(std::size_t body_type) {
    return body_type == 0x25 ? Hands{21, 22} : body_type == 0x53 ? Hands{1, 0} : Hands{};
}

enum class From : std::uint8_t { Nowhere, Hand, BothHands, Mouth, Eyes };

struct Missile {
    int effect = 0;
    From from = From::Nowhere;
};

std::optional<Missile> missile_of(std::uint16_t spell, bool steam_version) {
    if (steam_version) {
        switch (spell) {
        case 41:
        case 42: return Missile{23, From::Hand};
        case 88: return Missile{27};
        case 90:
        case 91:
        case 100: return Missile{62};
        case 109:
        case 112: return Missile{20};
        case 115: return Missile{95};
        default: break;
        }
    }
    switch (spell) {
    case 1: return Missile{117, From::Hand};
    case 2: return Missile{115, From::Hand};
    case 3: return Missile{111, From::Hand};
    case 4:
    case 85:
    case 86: return Missile{62};
    case 8: return Missile{24, From::Mouth};
    case 9: return Missile{25, From::Mouth};
    case 10:
    case 20: return Missile{67, From::Mouth};
    case 13: return Missile{36, From::Hand};
    case 15: return Missile{126, From::Hand};
    case 16: return Missile{115, From::BothHands};
    case 18: return Missile{124, From::Mouth};
    case 19: return Missile{133};
    case 21: return Missile{134, From::Mouth};
    case 24: return Missile{88, From::Eyes};
    case 30: return Missile{29};
    case 31: return Missile{28};
    case 32: return Missile{27};
    case 33: return Missile{23, From::Hand};
    case 35: return Missile{31, From::Mouth};
    case 36: return Missile{137, From::BothHands};
    case 37: return Missile{32, From::Mouth};
    case 38: return Missile{33};
    case 43: return Missile{90, From::Mouth};
    case 65:
    case 136: return Missile{92, From::BothHands};
    case 70: return Missile{41, From::Mouth};
    case 71: return Missile{93, From::BothHands};
    case 72: return Missile{34};
    case 73: return Missile{69, From::Mouth};
    case 83: return Missile{105, From::BothHands};
    case 95: return Missile{64};
    case 97: return Missile{63};
    case 119: return Missile{91, From::Mouth};
    case 129: return Missile{35, From::Mouth};
    case 134: return Missile{42, From::Mouth};
    case 138: return Missile{89, From::Eyes};
    default: return std::nullopt;
    }
}

bool works_without_a_missile(std::uint16_t spell, bool steam_version) {
    if (spell == 5 || spell == 7 || spell == 45 || spell == 63 || spell == 82 || spell == 96 || spell == 102 ||
        spell == 107 || spell == 122 || spell == 125 || (spell >= 142 && spell <= 145)) {
        return steam_version;
    }
    if (spell == 88 || spell == 90 || spell == 110) {
        return !steam_version;
    }
    return is_one_of(spell, {6,  11, 12, 14, 17, 27,  28,  29,  34,  39,  40,  44,  46,  47,  49,  50,  51,
                             53, 55, 58, 61, 64, 66,  67,  69,  77,  80,  81,  84,  87,  92,  94,  98,  99,
                             101, 103, 105, 106, 111, 113, 114, 116, 117, 118, 120, 130, 131, 132, 133, 139, 140, 141});
}

// Socket 7, 13 or 25 of a creature that breathes the spell, else its hand or nothing.
std::optional<int> mouth_of(std::uint16_t spell, const Caster& caster) {
    const auto body = [&](std::initializer_list<int> types) { return is_one_of(caster.body_type, types); };
    constexpr int mouth = 7;
    constexpr int other_mouth = 13;
    const int hand = hands_of(caster.body_type).first;
    if (spell == 9) {
        return body({0x34, 0x3F, 0x95, 0x96}) ? mouth : body({0x39}) ? other_mouth : hand;
    }
    if (spell == 37 || spell == 134) {
        return caster.is_player              ? std::nullopt
               : body({0x2C, 0x4F})          ? std::optional(mouth)
               : spell == 37 && body({0x28}) ? std::optional(other_mouth)
                                             : std::nullopt;
    }
    if (caster.is_player) {
        return hand;
    }
    switch (spell) {
    case 8: return body({0x1D, 0x32}) ? other_mouth : mouth;
    case 10:
    case 20: return body({0x2B}) ? 25 : body({0x1D, 0x32, 0x57, 0x58, 0x59, 0x5A}) ? other_mouth : mouth;
    case 18:
    case 35:
        return body({0x24, 0x45, 0x48, 0x4A, 0x53, 0x57, 0x58, 0x59, 0x5A, 0x92}) ? other_mouth : mouth;
    case 21: return body({0x3F, 0x4F, 0x95, 0x96}) ? mouth : other_mouth;
    case 26:
    case 73:
    case 129: return body({0x24, 0x45, 0x48, 0x4A, 0x53, 0x92}) ? other_mouth : mouth;
    case 43: return body({0x48}) ? other_mouth : body({0x51}) ? hand : mouth;
    case 70:
        return body({0x24, 0x45, 0x48, 0x4A, 0x53, 0x92})   ? other_mouth
               : body({0x3F, 0x55, 0x95, 0x96, 0x9C, 0x9D}) ? mouth
                                                            : hand;
    case 119: return body({0x48}) ? other_mouth : mouth;
    case 128: return body({0x53}) ? other_mouth : mouth;
    case 135: return body({0x28}) ? other_mouth : mouth;
    case 137: return body({0x24, 0x92}) ? other_mouth : mouth;
    default: return mouth;
    }
}

At place_of_work(std::uint16_t spell, bool steam_version) {
    if (!steam_version) {
        return missile_of(spell, false) || is_one_of(spell, {14, 34, 67, 77, 79, 80}) ? At::Target : At::Caster;
    }
    if (is_one_of(spell, {4, 85, 86, 87, 91, 92, 94, 95, 97, 98, 100, 101})) {
        return At::Friend;
    }
    if (is_one_of(spell, {11, 12, 14, 34, 45, 63, 67, 77, 79, 80, 84, 115, 122})) {
        return At::Enemy;
    }
    return is_one_of(spell, {27, 28, 29,  39,  40,  46,  53,  81,  82,  90,  105, 106, 107,
                             111, 113, 114, 116, 117, 118, 120, 125, 140, 143, 144, 145})
               ? At::Caster
               : At::Target;
}

bool has_eyes_in_place_of_hands(std::uint16_t spell, std::size_t body_type) {
    return spell == 83 && is_one_of(body_type, {0x3F, 0x95, 0x96});
}

// A breath that missiles of another spell follow, a quarter of a second apart. Of three, the first turns to one side,
// the second not at all and the third to the other side.
struct Volley {
    int breath = 0;
    std::uint16_t breath_carries = 0;
    int effect = 0;
    std::uint16_t carries = 0;
    int count = 3;
    std::array<int, 2> min_turns{1, 2};
};

std::optional<Volley> volley_of(std::uint16_t spell) {
    switch (spell) {
    case 26: return Volley{124, 18, 111, 3};
    case 128: return Volley{94, 129, 42, 134, 3, {7, 7}};
    case 135: return Volley{134, 21, 32, 37, 1};
    case 137: return Volley{31, 35, 23, 33};
    default: return std::nullopt;
    }
}

bool is_a_summoning(std::uint16_t spell) {
    return is_one_of(spell, {6, 17, 47, 50, 55, 58, 61, 64, 66, 69, 99, 103, 130, 131, 132, 133, 139, 141});
}

// The sound of a spell as its missile leaves. In the Steam version, a spell that works without a missile has one too.
int sound_of_a_launch(std::uint16_t spell, bool steam_version, std::minstd_rand& random) {
    const auto is = [&](std::initializer_list<int> spells) { return is_one_of(spell, spells); };
    if (steam_version) {
        if (spell == 115) {
            return spell_hit_sound + below(random, 2);
        }
        const int only_here = is({5})                                   ? 37
                              : is({7, 96, 107})                        ? 61
                              : is({14, 63, 67, 88})                    ? 33
                              : is({11, 12, 34, 44, 45, 49, 51, 84})    ? 38
                              : is({27, 28, 87, 94, 98, 101, 105, 106}) ? 35
                              : is({116, 118, 120, 125})                ? 35
                              : is({29, 39, 41, 42})                    ? 20
                              : is({40, 46, 82})                        ? 11
                              : is({53, 81, 92})                        ? 53
                              : is({77, 80})                            ? 696
                              : is({90, 91, 100, 143, 144})             ? 52
                              : is({102})                               ? 36
                              : is({109, 122})                          ? 182
                              : is({112})                               ? 29
                              : is({142})                               ? 66
                              : is({145})                               ? 54
                              : is_a_summoning(spell)                   ? 34
                                                                        : 0;
        if (only_here != 0) {
            return only_here;
        }
    }
    return is({1})                   ? 13
           : is({2, 15, 16, 129})    ? 16
           : is({3})                 ? 11
           : is({4, 85, 86, 95, 97}) ? 52
           : is({9, 18, 26, 73})     ? 19
           : is({13})                ? 40
           : is({19})                ? 58
           : is({21, 128, 135})      ? 62
           : is({24, 83, 138})       ? 21
           : is({30})                ? 30
           : is({31})                ? 28
           : is({32, 79})            ? 29
           : is({33, 35, 119, 137})  ? 20
           : is({36, 65, 71, 136})   ? 60
           : is({37})                ? 5
           : is({38})                ? 32
           : is({43})                ? 697
           : is({70})                ? 67
           : is({72})                ? 57
           : is({134})               ? 46
                                     : 0;
}

// What the user of an item is heard with as it invokes a spell, unless a missile of the spell has a sound.
int sound_of_an_invoked(std::uint16_t spell) {
    const auto is = [&](std::initializer_list<int> spells) { return is_one_of(spell, spells); };
    return is({5})                                      ? 37
           : is({11, 12, 44, 49, 51, 84})               ? 38
           : is({14, 67, 88, 140})                      ? 33
           : is({27, 34, 46, 53, 80, 81, 92, 105, 106}) ? 53
           : is({110, 111, 113, 114, 116, 118, 120})    ? 53
           : is({28, 87, 94, 98, 101})                  ? 35
           : is({77})                                   ? 696
           : is({90})                                   ? 52
           : is({99, 103})                              ? 34
           : is({117})                                  ? 61
           : spell == 102 || is_a_summoning(spell)      ? 36
                                                        : 0;
}

std::vector<Launch> launches_of(std::uint16_t spell, const Caster& caster, const Motion& motion,
                                std::minstd_rand& random) {
    const bool steam = caster.steam_version;
    const int sound = sound_of_a_launch(spell, steam, random);
    const auto at = place_of_work(spell, steam);
    if (const auto volley = volley_of(spell)) {
        const auto mouth = mouth_of(spell, caster);
        std::vector<Launch> launches{{.effect = volley->breath,
                                      .spell = volley->breath_carries,
                                      .after = motion.first,
                                      .socket = mouth,
                                      .sound = sound}};
        const std::array turns{-(volley->min_turns[0] + below(random, 7)), 0, volley->min_turns[1] + below(random, 7)};
        for (std::size_t i = 0; i < static_cast<std::size_t>(volley->count); ++i) {
            launches.push_back({.effect = volley->effect,
                                .spell = volley->carries,
                                .after = launches.back().after + 0.25F,
                                .socket = mouth,
                                .turn = volley->count == 1 ? 0.0F : static_cast<float>(turns.at(i)),
                                .sound = sound_of_a_launch(volley->carries, steam, random)});
        }
        return launches;
    }
    if (spell == 79) {
        std::vector<Launch> launches{{.effect = 26, .spell = spell, .after = motion.first, .at = at, .sound = sound}};
        for (int i = 1; i < 5; ++i) {
            const int aside = 64 + below(random, 64);
            const float between = 0.25F + 0.001F * static_cast<float>(below(random, 500));
            launches.push_back({.effect = 26,
                                .spell = spell,
                                .after = launches.back().after + between,
                                .at = at,
                                .turn = static_cast<float>(i % 2 == 1 ? -aside : aside),
                                .sound = sound});
        }
        return launches;
    }
    if (const auto missile = missile_of(spell, steam)) {
        const bool heals = !steam && is_one_of(spell, {4, 85, 86, 95, 97});
        Launch launch{.effect = missile->effect,
                      .spell = spell,
                      .after = heals ? motion.second : motion.first,
                      .at = at,
                      .sound = sound};
        const auto hands = hands_of(caster.body_type);
        const auto from = has_eyes_in_place_of_hands(spell, caster.body_type) ? From::Eyes : missile->from;
        switch (from) {
        case From::Nowhere: return {launch};
        case From::Hand: launch.socket = hands.first; return {launch};
        case From::Mouth: launch.socket = mouth_of(spell, caster); return {launch};
        case From::Eyes: launch.socket = 27; return {launch};
        case From::BothHands: break;
        }
        launch.socket = hands.first;
        auto other = launch;
        other.socket = hands.second;
        other.after = spell == 16 ? motion.second : motion.first;
        other.sound = 0;
        return {launch, other};
    }
    if (works_without_a_missile(spell, steam)) {
        const bool at_once = !steam || is_one_of(spell, {5,   27,  29,  39,  40,  46,  53,  82,  92, 105,
                                                         111, 113, 114, 117, 140, 142, 143, 144, 145});
        return {{.spell = spell, .after = at_once ? 0.0F : motion.first, .at = at, .sound = sound}};
    }
    return {};
}

struct Glow {
    int kind = 0;
    std::array<int, 2> textures{-1, -1};
    bool on_both_hands = false;
};

std::optional<Glow> glow_of(std::uint16_t spell, bool steam_version) {
    if (steam_version) {
        switch (spell) {
        case 41:
        case 42: return Glow{74, {9, 10}};
        case 72: return Glow{87, {124, 109}, true};
        case 77: return Glow{74, {9, 10}, true};
        case 79: return Glow{50, {95, 106}, true};
        case 88: return Glow{58, {110, 106}, true};
        default: break;
        }
    }
    switch (spell) {
    case 1: return Glow{59, {115, 106}};
    case 2: return Glow{60, {115, -1}};
    case 3:
    case 30:
    case 32:
    case 79: return Glow{58, {110, 106}, true};
    case 13: return Glow{60, {30, -1}};
    case 15: return Glow{60, {126, -1}};
    case 16: return Glow{59, {115, 106}, true};
    case 31:
    case 33: return Glow{74, {9, 10}, true};
    case 36: return Glow{79, {95, -1}, true};
    case 65:
    case 136: return Glow{79, {126, -1}, true};
    case 71:
    case 83: return Glow{79, {115, -1}, true};
    default: return std::nullopt;
    }
}

std::vector<HandEmitter> emitters_of(std::uint16_t spell, const Caster& caster, const Motion& motion) {
    const auto glow = glow_of(spell, caster.steam_version);
    if (!glow || has_eyes_in_place_of_hands(spell, caster.body_type)) {
        return {};
    }
    const float stays_on = glow->kind == 79 ? 2.2F : 0.0F;
    const auto hands = hands_of(caster.body_type);
    std::vector<HandEmitter> emitters{
        {glow->kind, glow->textures, hands.first, motion.emitters_until + stays_on}};
    if (glow->on_both_hands) {
        emitters.push_back({glow->kind, glow->textures, hands.second,
                            (spell == 16 ? motion.second_until : motion.emitters_until) + stays_on, true});
    }
    return emitters;
}

// Steam: damage delays the first launch of these spells.
bool can_be_put_off(std::uint16_t spell) {
    return is_one_of(spell, {1,  2,  3,  6,  8,  9,  10, 13, 15, 17, 18,  19,  20,  21,  24,  33,
                             38, 41, 47, 50, 51, 55, 58, 61, 64, 66, 69,  72,  79,  80,  90,  91,
                             99, 102, 103, 129, 130, 131, 132, 133, 134, 138, 139, 141});
}

// Steam: a second sound that these spells have soon after the cast has started.
std::optional<Launch> second_sound_of(std::uint16_t spell) {
    if (spell == 80) {
        return Launch{.after = 0.1F, .sound = 53};
    }
    return spell == 102 || is_a_summoning(spell) ? std::optional(Launch{.after = 0.1F, .sound = 33}) : std::nullopt;
}

// The seconds that a caster takes over a spell, without what its action asks for.
float time_of(const Spell& spell, const Caster& caster) {
    int time_ms = caster.time_ms;
    if (!caster.is_player) {
        if (caster.body_type == 0x53) {
            time_ms /= 2;
        } else if (is_one_of(caster.body_type, {0x43, 0x74})) {
            time_ms += 1000;
        }
    }
    if (caster.steam_version) {
        constexpr int max_ms_with_flash = 500;
        return in_seconds(caster.quick ? std::min(time_ms, max_ms_with_flash) : time_ms);
    }
    const int min_ms = time_ms / 4;
    if (spell.school != data::SpellSchool::Creatures) {
        time_ms -= static_cast<int>(100.0F * std::max(caster.levels_above, 0.0F));
    }
    if (caster.quick) {
        time_ms -= time_ms / 2;
    }
    return in_seconds(std::max(time_ms, min_ms));
}

float min_time_of(const std::optional<std::size_t>& action) {
    return action == 0x31 ? 2.1F : action == stream_from_both_hands ? 3.3F : 0.0F;
}

} // namespace

Cast cast_of(const Spell& spell, const Caster& caster, std::minstd_rand& random) {
    const bool steam = caster.steam_version;
    // Steam: a potion, Charge, Flash and Sneak take no action and no time.
    const bool in_passing = steam && (caster.drinks_a_potion || is_one_of(spell.number, {142, 143, 145}));
    const auto breath = in_passing ? std::nullopt : breath_of(spell.number, caster);
    Motion motion = in_passing ? Motion{} : motion_of(spell, caster);
    float seconds = time_of(spell, caster);
    if (breath) {
        seconds = breath->seconds;
        motion.busy = breath->busy;
        if (!caster.is_player) {
            motion = {breath->action, breath->first, 0, breath->first, 0, breath->busy};
        }
    }
    Cast cast{.action = motion.action};
    if (steam && motion.action && seconds > 0.0F && (caster.is_player || !breath)) {
        cast.rate = motion.first / seconds;
        motion.first = seconds;
        motion.emitters_until /= cast.rate;
        motion.second /= cast.rate;
        motion.second_until /= cast.rate;
        if (!breath && (caster.is_player || casts_like_a_player(caster.body_type))) {
            motion.busy /= cast.rate;
        }
    }
    cast.busy = motion.busy;
    cast.ready_after = in_passing || (steam && caster.is_player && spell.number == 109)
                           ? 0.0F
                           : std::max(seconds, min_time_of(motion.action));
    if (caster.silenced && !breath && !in_passing && !(steam && caster.is_player && spell.number == 109)) {
        return cast;
    }
    if (motion.action) {
        cast.ready_after = std::max(cast.ready_after, motion.first + 0.1F);
    }
    if (spell.number == 9 && !is_one_of(caster.body_type, {0x34, 0x39, 0x3F, 0x95, 0x96})) {
        motion.first = 0.65F;
    }
    cast.launches = launches_of(spell.number, caster, motion, random);
    cast.emitters = emitters_of(spell.number, caster, motion);
    cast.sound = !steam && is_one_of(spell.number, {11, 12, 34, 44, 49, 51}) ? 38 : 0;
    if (steam && !cast.launches.empty()) {
        cast.steady_for = is_one_of(spell.number, {111, 113, 114, 117, 140}) ? 0.0F : steady_after_a_launch;
        if (can_be_put_off(spell.number)) {
            cast.held_for = cast.launches.front().after;
            for (auto& launch : cast.launches) {
                launch.held = cast.held_for > 0.0F && (caster.is_player || launch.effect == 0);
            }
        }
        if (const auto second = second_sound_of(spell.number)) {
            cast.launches.push_back(*second);
        }
    }
    return cast;
}

std::optional<Cast> invoked_cast_of(const Spell& spell, const Caster& player) {
    const auto number = spell.number;
    const float seconds = in_seconds(player.time_ms);
    const int sound = sound_of_an_invoked(number);
    std::minstd_rand unused;
    if (is_one_of(number, {4, 85, 86, 90, 95, 97})) {
        const auto missile = missile_of(number, false);
        return Cast{.launches = {{.effect = missile ? missile->effect : 0,
                                  .spell = number,
                                  .at = At::Caster,
                                  .sound = sound_of_a_launch(number, false, unused)}},
                    .action = 0x36,
                    .ready_after = std::max(seconds, 2.75F),
                    .sound = sound};
    }
    if (number == 5) {
        return Cast{.launches = {{.spell = number, .at = At::Caster}},
                    .action = 0x37,
                    .busy = 2.75F,
                    .ready_after = seconds,
                    .sound = sound};
    }
    if (is_one_of(number, {36, 65, 71, 83, 129, 136})) {
        const Motion motion{stream_from_both_hands, 0.53F, 0.63F};
        return Cast{.launches = launches_of(number, player, motion, unused),
                    .emitters = emitters_of(number, player, motion),
                    .action = motion.action,
                    .ready_after = std::max(seconds, min_time_of(motion.action))};
    }
    Cast cast{.action = call_with_both_arms, .busy = 1.6F, .ready_after = seconds, .sound = sound};
    if (number == 38) {
        cast.launches = {{.effect = 33, .spell = number, .sound = sound_of_a_launch(number, false, unused)}};
    } else if (works_without_a_missile(number, false)) {
        const auto at = place_of_work(number, false);
        cast.launches = {{.spell = number, .at = at == At::Target ? At::Enemy : at}};
    } else if (number != 102) {
        return std::nullopt;
    }
    return cast;
}

std::optional<Cast> cast_of_a_weapon(int number, const Caster& caster) {
    struct Shot {
        int effect = 0;
        std::uint16_t spell = 0;
        int sound = 0;
        float after = 0;
        int count = 1;
        float between = 0;
        // The turn of the first missile is below 0. The following ones each turn this much more.
        float turn = 0;
    };
    const auto shot = [&]() -> std::optional<Shot> {
        switch (number) {
        case 4: return Shot{25, 9, 19};
        case 5: return Shot{24, 8, 1};
        case 6: return Shot{137, 36, 60, 0.5F};
        case 7: return Shot{115, 2, 16, 0.5F};
        case 8: return Shot{31, 35, 20};
        case 9: return Shot{35, 129, 20};
        case 10: return Shot{126, 15, 16, 0.5F, 5, 0.125F, 18};
        case 11: return Shot{126, 15, 16, 0.5F, 3, 0.25F, 12};
        case 12: return Shot{92, 65, 60, 0.5F};
        default: return std::nullopt;
        }
    }();
    if (!shot) {
        return std::nullopt;
    }
    const bool points = number != 5 && (caster.is_player || is_one_of(caster.body_type, {7, 0x54, 0x6B, 0x74}));
    Cast cast{.action = points ? std::optional<std::size_t>(0x33) : std::nullopt,
              .ready_after = in_seconds(caster.time_ms),
              .steady_for = caster.steam_version ? steady_after_a_launch : 0.0F};
    for (int i = 0; i < shot->count; ++i) {
        cast.launches.push_back({.effect = shot->effect,
                                 .spell = shot->spell,
                                 .after = shot->after + shot->between * static_cast<float>(i),
                                 .turn = shot->count == 1 ? 0.0F : shot->turn * static_cast<float>(i - 1),
                                 .sound = shot->sound});
    }
    return cast;
}

float put_off(float held_for, int damage, int max_hit_points, int times) {
    const float percent =
        std::min(500.0F * static_cast<float>(damage) / static_cast<float>(std::max(max_hit_points, 1)),
                 30.0F - 10.0F * static_cast<float>(times));
    return held_for * std::max(percent, 0.0F) / 100.0F;
}

std::array<float, 2> stray_of_a_spell(float distance, std::minstd_rand& random) {
    constexpr float sure_within = 2048.0F;
    const float wide = (distance - sure_within) / 8.0F;
    if (wide <= 0.0F) {
        return {};
    }
    const auto astray = [&] { return static_cast<float>(below(random, static_cast<int>(wide))) - wide / 2.0F; };
    return {astray(), astray()};
}

void give_back(SpellPool& pool, const MonsterRecord& kind) {
    for (std::size_t school = 0; school < pool.size(); ++school) {
        pool.at(school) = static_cast<std::uint16_t>(std::min(pool.at(school) + 1, int{kind.magic.at(school)}));
    }
}

bool can_pay(const SpellPool& pool, const Spell& spell) {
    return pool.at(static_cast<std::size_t>(spell.school)) >= spell.level;
}

void pay(SpellPool& pool, const Spell& spell) {
    auto& left = pool.at(static_cast<std::size_t>(spell.school));
    left = static_cast<std::uint16_t>(std::max(left - spell.level, 0));
}

bool has_shared_cooldown(std::uint16_t spell) { return is_one_of(spell, {31, 33, 34, 35, 39, 51, 77, 122}); }

namespace {


bool can_cast(const Spell* spell, const SpellPool& pool, const SpellSituation& situation) {
    const bool must_wait = situation.steam_version && situation.on_shared_cooldown;
    return spell != nullptr && can_pay(pool, *spell) && !(must_wait && has_shared_cooldown(spell->number));
}

// 1.5C `004194a0`, Steam `00426b00`.
std::optional<ChosenSpell> drawn_spell(const MonsterRecord& kind, const data::SpellTable& spells,
                                       const SpellPool& pool, const SpellSituation& situation,
                                       std::minstd_rand& random) {
    enum class On : std::uint8_t { Target, WhoIsHurt, Nobody };
    if (situation.silenced) {
        return std::nullopt;
    }
    const auto count = static_cast<int>(kind.spells.size());
    const Spell* drawn = nullptr;
    // A later draw can change this and then be turned down: the spell drawn before it then goes to the new one.
    On on = On::Target;
    for (int tries = 0; tries < count; ++tries) {
        if (drawn != nullptr && below(random, 3) == 0) {
            break;
        }
        const auto number = kind.spells.at(static_cast<std::size_t>(below(random, count)));
        if (drawn != nullptr && below(random, 3) != 0) {
            continue;
        }
        const Spell* const spell = spells.find(number);
        if (!can_cast(spell, pool, situation)) {
            continue;
        }
        if (spell->purpose == Spell::Attacks || spell->purpose == Spell::Summons) {
            on = On::Target;
        } else if (spell->purpose == Spell::Heals) {
            on = situation.someone_is_hurt ? On::WhoIsHurt : On::Nobody;
        }
        if (on != On::Nobody && (!spell->needs_clear_line || situation.clear_line)) {
            drawn = spell;
        }
    }
    if (drawn == nullptr || on == On::Nobody) {
        return std::nullopt;
    }
    return ChosenSpell{drawn->number, on == On::WhoIsHurt};
}

bool casts_from_here(const MonsterRecord& kind, const SpellSituation& situation, std::minstd_rand& random) {
    constexpr std::size_t keeps_away = 744;
    constexpr float max_distance = 32768.0F;
    const float distance = situation.distance;
    if (distance >= max_distance) {
        return false;
    }
    if (situation.kind == keeps_away) {
        return distance >= 2048.0F || below(random, 2) == 1;
    }
    if (kind.body_type == 0x43) {
        return distance >= 1536.0F && distance <= 5192.0F;
    }
    return distance >= (is_one_of(kind.body_type, {0x25, 0x34, 0x45, 0x4A, 0x53, 0x7C}) ? 2048.0F : 3072.0F);
}

} // namespace

std::optional<ChosenSpell> next_spell(const MonsterRecord& kind, const data::SpellTable& spells, const SpellPool& pool,
                                      const SpellSituation& situation, std::minstd_rand& random) {
    const auto comes_up = [&](std::int8_t chance) { return below(random, 100) < chance; };
    // 1.5C `00429ad0`, Steam `004264c0`.
    const auto has_enough_summoned = [&](std::uint16_t number) {
        const Spell* const spell = spells.find(number);
        const bool can_have_two = kind.hit_points.count > 12;
        return spell != nullptr && spell->purpose == Spell::Summons && situation.summoned > (can_have_two ? 1 : 0);
    };
    for (const auto& near : kind.near_spells) {
        constexpr float anywhere = 32768.0F;
        const float range = near.range == 0 ? anywhere : static_cast<float>(near.range);
        if (comes_up(near.chance) && situation.distance < range && !has_enough_summoned(near.spell)) {
            return can_cast(spells.find(near.spell), pool, situation) ? std::optional(ChosenSpell{near.spell})
                                                                      : std::nullopt;
        }
    }
    if (!comes_up(kind.chances.cast)) {
        return std::nullopt;
    }
    if (situation.kind == blessed_spirit) {
        constexpr std::uint16_t heal = 4;
        return situation.someone_is_hurt ? std::optional(ChosenSpell{heal, true}) : std::nullopt;
    }
    if (!casts_from_here(kind, situation, random)) {
        return std::nullopt;
    }
    const auto drawn = drawn_spell(kind, spells, pool, situation, random);
    return drawn && !has_enough_summoned(drawn->spell) ? drawn : std::nullopt;
}

float need_of_healing(int hit_points, int max_hit_points) {
    return hit_points <= 0 || hit_points >= max_hit_points
               ? 0.0F
               : static_cast<float>(max_hit_points) / static_cast<float>(hit_points) +
                     static_cast<float>(100 / hit_points);
}

std::set<std::size_t> cast_actions_of_a_player() {
    return {0x28, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x35, 0x36, 0x37, 0x3A, 0x3B, 0x44, 0x7E, 0xA1};
}

std::set<std::size_t> cast_actions_of(const MonsterRecord& kind, const data::SpellTable& spells, Caster creature) {
    std::set<std::size_t> actions;
    std::minstd_rand random;
    const auto add = [&](std::uint16_t number) {
        const auto* spell = spells.find(number);
        for (const bool flies : {false, true}) {
            creature.flies = flies;
            if (const auto action = spell != nullptr ? cast_of(*spell, creature, random).action : std::nullopt) {
                actions.insert(*action);
            }
        }
    };
    std::ranges::for_each(kind.spells, add);
    std::ranges::for_each(kind.near_spells, add, &MonsterRecord::NearSpell::spell);
    return actions;
}

} // namespace odl::rules
