#include "engine/rules/names_ahead.h"

#include "engine/rules/inventory.h"

#include <algorithm>
#include <array>

namespace odl::rules {

namespace {

enum class While : std::uint8_t { NotSet, Set, Always };

struct Change {
    std::size_t segment = 0;
    std::uint32_t first_prop = 0;
    std::uint32_t last_prop = 0;
    std::int32_t flag = 0;
    While applies = While::NotSet;
    // From 1 in `SceneRules::other_strings_of_passages`, or one of the two below.
    std::size_t other = 0;
};

constexpr std::size_t name_of_its_kind = 0;
constexpr std::size_t no_name = 99;

constexpr std::size_t scout_of_steam = 33;

// Loose books and bricks.
bool is_hidden(std::size_t kind) {
    constexpr std::array<std::size_t, 4> hidden{149, 292, 302, 418};
    return std::ranges::find(hidden, kind) != hidden.end();
}

constexpr std::array changes{
    Change{0, 421, 421, 33, While::NotSet, no_name},
    Change{0, 121, 121, 1, While::NotSet, name_of_its_kind},
    Change{0, 201, 201, 2, While::NotSet, 1},
    Change{0, 202, 202, 3, While::NotSet, 2},
    Change{0, 212, 212, 5, While::NotSet, 3},
    Change{6, 100005, 100010, 21, While::NotSet, 6},
    Change{16, 100002, 100002, 37, While::NotSet, 4},
    Change{43, 100004, 100004, 0, While::Always, 5},
    Change{49, 100001, 100001, 67, While::Set, 1},
};

} // namespace

std::optional<std::uint16_t> string_of_a_prop(const data::SceneRules& rules, std::size_t segment,
                                              formats::SceneObjectId prop,
                                              const std::function<std::int32_t(std::int32_t flag)>& flag_of) {
    const auto passage = std::ranges::find_if(rules.passages, [&](const data::Passage& each) {
        return each.segment == segment && each.prop == prop;
    });
    if (passage == rules.passages.end()) {
        return std::uint16_t{0};
    }
    const auto change = std::ranges::find_if(changes, [&](const Change& each) {
        return each.segment == segment && prop.value >= each.first_prop && prop.value <= each.last_prop &&
               (each.applies == While::Always || flag_of(each.flag) == (each.applies == While::Set ? 1 : 0));
    });
    if (change == changes.end()) {
        return passage->string;
    }
    if (change->other == no_name) {
        return std::nullopt;
    }
    return change->other == name_of_its_kind ? std::uint16_t{0}
                                             : rules.other_strings_of_passages.at(change->other - 1);
}

bool makes_out_a_prop(const data::Character& character, bool steam_version, std::size_t kind, float distance,
                      std::size_t segment) {
    constexpr float farthest = 1024.0F;
    if (!is_hidden(kind)) {
        return true;
    }
    const int scout = skill_of(character, steam_version ? scout_of_steam : 19);
    const float reach = 4096.0F * static_cast<float>(scout + 1) / (segment == 0 ? 6.0F : 12.0F);
    return scout > 0 && distance <= std::min(reach, farthest);
}

bool makes_out_a_prop_in_the_tooltip(const data::Character& character, std::size_t kind, float distance) {
    const auto reach = static_cast<float>(1152 + 128 * skill_of(character, scout_of_steam));
    return !is_hidden(kind) || distance <= std::clamp(reach, 1024.0F, 2560.0F);
}

} // namespace odl::rules
