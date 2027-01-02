#include "engine/rules/ambience.h"

#include "engine/rules/dice.h"

#include <span>

namespace odl::rules {

namespace {

using Cues = std::span<const std::int32_t>;
using Lists = std::array<Cues, Ambience::slots>;

constexpr std::array list_a{530, 531, 532, 536, 537, 538, 533, 534, 535};
constexpr std::array list_b{530, 531, 532, 536, 537, 538};
constexpr std::array list_c{530, 531, 532, 536, 537, 538, 550, 551, 552, 553};
constexpr std::array list_d{554, 555, 556, 557, 558};
constexpr std::array list_e{543, 544, 545, 539, 540};
constexpr std::array list_f{546, 547, 548, 541, 542};
constexpr std::array list_g{543, 544, 545, 546, 547, 548, 549};
constexpr std::array list_h{539, 540, 541, 542};
constexpr std::array list_i{542, 538, 543, 544, 545, 547, 549, 538};
constexpr std::array list_j{559, 560, 561};
constexpr std::array list_k{562, 563, 564};
constexpr std::array list_l{508, 509, 510, 511, 512, 513};

constexpr std::array at_dawn_or_dusk{505};
constexpr std::array also_at_dawn_or_dusk{503, 506};
constexpr std::array by_day{500, 501, 502};
constexpr std::array also_by_day{504, 506};
constexpr std::array by_night{507};

Lists lists_of_segment(std::size_t segment) {
    switch (segment) {
    case 9:
    case 11:
    case 36:
    case 37:
    case 40:
    case 41:
    case 42: return {list_b};
    case 35: return {list_a};
    case 12: return {list_b, list_f};
    case 38:
    case 43:
    case 48: return {list_a, list_e};
    case 46: return {list_b, list_h};
    case 50: return {list_c, list_f};
    case 44: return {list_a, list_d, list_j};
    case 45: return {list_b, list_f, list_j};
    case 47: return {list_c, list_g, list_j};
    case 49: return {list_b, {}, list_j};
    default: return {};
    }
}

Lists lists_of_overworld(bool red_sky, float hour, std::minstd_rand& random) {
    if (red_sky) {
        return {below(random, 2) == 0 ? Cues(list_k) : Cues(list_d), list_i};
    }
    if (hour >= 9 && hour < 18) {
        return {by_day, also_by_day};
    }
    if (hour >= 6 && hour < 20) {
        return {at_dawn_or_dusk, also_at_dawn_or_dusk};
    }
    return {by_night, list_l};
}

// It is always on the same side of the view, towards the high end of each axis (1.5C `00441470`).
formats::Vec3 random_sound_position(std::minstd_rand& random) {
    constexpr float step = 768;
    const int steps = 6 + below(random, 3);
    const auto along = [&] { return step * static_cast<float>(steps + below(random, steps)); };
    const float x = along();
    const float y = along();
    return {x, y, along()};
}

} // namespace

std::vector<Ambience::Sound> Ambience::advance(float seconds, const Surroundings& here,
                                               const std::array<bool, slots>& playing, std::minstd_rand& random) {
    std::vector<Sound> started;
    for (std::size_t slot = 0; slot < slots; ++slot) {
        auto& left = seconds_left_.at(slot);
        if (seconds < left) {
            left -= seconds;
            continue;
        }
        left = 3 + static_cast<float>(below(random, 3000)) / 1000;
        if (playing.at(slot)) {
            continue;
        }
        const auto cues = (here.segment ? lists_of_segment(*here.segment)
                                        : lists_of_overworld(here.red_sky, here.hour, random)).at(slot);
        if (!cues.empty()) {
            const auto number = cues[static_cast<std::size_t>(below(random, static_cast<int>(cues.size())))];
            started.push_back({slot, number, random_sound_position(random)});
        }
    }
    return started;
}

} // namespace odl::rules
