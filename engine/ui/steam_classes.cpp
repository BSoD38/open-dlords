#include "engine/ui/steam_classes.h"

#include "engine/formats/text.h"
#include "engine/ui/steam_canvas.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace odl::ui {

namespace {

// The pieces in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect window{0.0F, 0.0F, 562.0F, 635.0F};
constexpr float window_x = 16.0F;
constexpr float window_y = 152.0F;
constexpr Rect lit_cross{612.0F, 285.0F, 17.0F, 17.0F};
constexpr Rect cross{522.0F, 184.0F, 17.0F, 17.0F};
constexpr Rect points_box{895.0F, 256.0F, 36.0F, 28.0F};
constexpr Rect skill_box{946.0F, 256.0F, 37.0F, 41.0F};
constexpr Rect skill_bar{950.0F, 301.0F, 29.0F, 2.0F};
// The icon in the box, and how far the bar is from the top of the box.
constexpr float icon_inset = 4.0F;
constexpr float icon_side = 29.0F;
constexpr float bar_y = 36.0F;

constexpr float class_step = 96.0F;
constexpr float group_step = 50.0F;
constexpr std::size_t shown_heraldries = 22;
constexpr std::size_t heraldries_per_row = 11;
constexpr std::size_t heraldry_count = 40;

// Where a description ends, to the right and below.
constexpr float description_right = 1260.0F;
constexpr float description_bottom = 899.0F;

Rect cell(std::size_t number, std::size_t per_row, const Rect& first, float step_x, float step_y) {
    return {first.x + step_x * static_cast<float>(number % per_row),
            first.y + step_y * static_cast<float>(number / per_row), first.width, first.height};
}

Rect skill_icon(std::size_t number) { return cell(number, 11, {614.0F, 4.0F, icon_side, icon_side}, 37.0F, 37.0F); }

// Calls `use` with the number of each class, which is below 0 while its quest is open, and with the place of its icon.
template <typename Use>
void each_class(const SteamClasses::State& state, Use use) {
    for (std::size_t place = 0; place < state.classes.size(); ++place) {
        if (const int number = state.classes[place]; number != 0) {
            use(number, Rect{77.0F + class_step * static_cast<float>(place), 259.0F, 52.0F, 52.0F});
        }
    }
}

// The same for each skill, with the place of its box.
template <typename Use>
void each_skill(const SteamClasses::State& state, Use use) {
    std::array<std::size_t, SteamClasses::group_count> in_group{};
    std::array<std::size_t, SteamClasses::class_places> class_counts{};
    for (const auto& skill : state.skills) {
        const bool is_class_skill = skill.group == SteamClasses::group_count;
        const auto before = static_cast<float>(is_class_skill ? class_counts.at(skill.class_place)++
                                                              : in_group.at(skill.group)++);
        use(skill, is_class_skill
                       ? Rect{65.0F + class_step * static_cast<float>(skill.class_place) + 40.0F * before, 321.0F,
                              skill_box.width, skill_box.height}
                       : Rect{157.0F + 37.0F * before, 420.0F + group_step * static_cast<float>(skill.group),
                              skill_box.width, skill_box.height});
    }
}

template <typename Use>
void each_heraldry(const SteamClasses::State& state, Use use) {
    std::size_t shown = 0;
    for (std::size_t number = 0; number < heraldry_count && shown < shown_heraldries; ++number) {
        if ((state.heraldries >> number & 1U) != 0) {
            use(number, cell(shown++, heraldries_per_row, {157.0F, 680.0F, 35.0F, 44.0F}, 34.0F, 43.0F));
        }
    }
}

// How much of the next level `experience` is, in percent.
float percent_of(int experience, int for_next_level) {
    return std::clamp(100.0F * static_cast<float>(experience) / static_cast<float>(for_next_level), 0.0F, 100.0F);
}

} // namespace

Rect SteamClasses::heraldry_icon(std::size_t number) {
    return cell(number, 14, {2.0F, 2.0F, 35.0F, 44.0F}, 36.0F, 46.0F);
}

void SteamClasses::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
                       float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    const auto& worded = PlayerFrame::shown_name;

    canvas.put(texture.number, window, window_x, window_y);
    const float heading_x = 122.0F - SteamCanvas::half_of(name_font, state.heading[0]);
    canvas.write(name_font, state.heading[0], heading_x, 186.0F);
    canvas.write(label_font, state.heading[1], heading_x, 203.0F);
    if (lit && lit->kind == Spot::Kind::Cross) {
        canvas.put(texture.number, lit_cross, cross.x, cross.y);
    }

    each_class(state, [&](int number, const Rect& place) {
        const auto known = static_cast<std::size_t>(std::abs(number));
        canvas.write_centred(title_font, worded(classes.at(known)), place.x + 24.0F, 245.0F);
        canvas.put((number > 0 ? texture : grey).number, PlayerFrame::class_icon(known), place.x, place.y);
    });
    canvas.write_centred(label_font, worded(words[SkillPoints]), 202.0F, 398.0F);
    canvas.put(texture.number, points_box, 254.0F, 380.0F);
    canvas.write_centred(points_font, std::to_string(state.points), 270.0F, 397.0F);

    for (std::size_t group = 0; group < groups.size(); ++group) {
        canvas.write(title_font, worded(groups[group]), 56.0F, 445.0F + group_step * static_cast<float>(group));
    }
    each_skill(state, [&](const State::Skill& skill, const Rect& place) {
        canvas.put(texture.number, skill_box, place.x, place.y);
        canvas.put(texture.number, skill_icon(skill.number), place.x + icon_inset, place.y + icon_inset);
        const auto level = std::to_string(skill.level);
        canvas.write(level_font, level, place.x + icon_side - width_of(level_font, level), place.y + icon_side);
        if (skill.experience > 0) {
            auto bar = skill_bar;
            const float share = percent_of(skill.experience, skill.experience_for_next_level) / 100.0F;
            bar.width = std::min(std::trunc(share * bar.width + 1.0F), bar.width);
            canvas.put(texture.number, bar, place.x + icon_inset, place.y + bar_y);
        }
    });

    canvas.write(title_font, worded(words[Heraldry]), 56.0F, 723.0F);
    each_heraldry(state, [&](std::size_t number, const Rect& place) {
        canvas.put(heraldry_icons.number, heraldry_icon(number), place.x, place.y);
    });
}

// Steam `004f8e40`, `00508b80` and `004f8d00`.
void SteamClasses::describe(std::vector<Sprite>& sprites, const State& state, const Spot& spot,
                            const SteamItemFrame& frame, float screen_width, float screen_height) const {
    using formats::filled;
    // A string of the game names the colour of its line at its first %c.
    constexpr const char* no_colour = "";
    std::vector<FrameLine> lines;
    const auto show = [&] {
        frame.add(sprites, lines, -description_right, -description_bottom, screen_width, screen_height);
    };
    switch (spot.kind) {
    case Spot::Kind::Cross: return;
    case Spot::Kind::Class: {
        const bool has_open_quest = std::ranges::any_of(
            state.classes, [&](int number) { return number == -static_cast<int>(spot.number); });
        const auto title = filled(words[has_open_quest ? QuestTitle : ClassTitle], {classes.at(spot.number)});
        lines = {{title, FrameLine::Title}};
        return show();
    }
    case Spot::Kind::Heraldry:
        lines = {{heraldries.at(spot.number), FrameLine::GoldTitle}};
        for (const auto& line : about_heraldries.at(spot.number)) {
            lines.push_back({line});
        }
        return show();
    case Spot::Kind::Skill: break;
    }
    const auto skill = std::ranges::find(state.skills, spot.number, &State::Skill::number);
    if (skill == state.skills.end()) {
        return;
    }
    // Of `experience`, as in "50/200 (25%)".
    const auto progress = [&](Word word, int experience) {
        const int percent = static_cast<int>(percent_of(experience, skill->experience_for_next_level));
        return filled(words[word], {no_colour, std::to_string(experience), "/",
                                    std::to_string(skill->experience_for_next_level), std::to_string(percent), "%"});
    };
    constexpr int experience_per_point = 100;
    const int raised_experience = skill->experience + experience_per_point;
    const auto title = filled(words[SkillTitle], {no_colour, skills.at(spot.number)});
    const auto level = filled(words[Level], {std::to_string(skill->level)});
    const auto now = progress(Progress, skill->experience);
    const auto next = raised_experience > skill->experience_for_next_level
                          ? filled(words[ImprovesTo], {no_colour, std::to_string(skill->level + 1)})
                          : progress(IncreasesTo, raised_experience);
    lines = {{title, FrameLine::Title}};
    for (const auto& line : about_skills.at(spot.number)) {
        lines.push_back({line, FrameLine::Gold, true});
    }
    lines.insert(lines.end(), {{""}, {level}, {now, FrameLine::Gold}, {next, FrameLine::Green}});
    show();
}

std::optional<SteamClasses::Spot> SteamClasses::pressed(const State& state, float x, float y, float screen_width,
                                                        float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    std::optional<Spot> found;
    const auto look = [&](Spot::Kind kind, std::size_t number, const Rect& place) {
        if (!found && contains(place, across, down)) {
            found = Spot{kind, number};
        }
    };
    look(Spot::Kind::Cross, 0, cross);
    each_class(state, [&](int number, const Rect& place) {
        look(Spot::Kind::Class, static_cast<std::size_t>(std::abs(number)), place);
    });
    each_skill(state, [&](const State::Skill& skill, const Rect& place) {
        look(Spot::Kind::Skill, skill.number, place);
    });
    each_heraldry(state, [&](std::size_t number, const Rect& place) { look(Spot::Kind::Heraldry, number, place); });
    return found;
}

} // namespace odl::ui
