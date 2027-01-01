#include "engine/ui/character_page.h"

#include "engine/ui/collectors_canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string_view>

namespace odl::ui {

namespace {

// The height of the screen that the Collector's Edition lays its interface out on. The places below are in pixels of
// that layout: those of the left half from the left edge of the screen, those of the right half from its bitmap.
constexpr float layout_height = 600.0F;
constexpr float left_x = 8.0F;
constexpr float left_y = 68.0F;
constexpr float right_y = 8.0F;
constexpr float right_margin = 8.0F;

constexpr float row_step = 23.0F;
constexpr float attribute_y = 115.0F;
constexpr float number_y = 385.0F;
constexpr Rect attribute_row{23.0F, 111.0F, 160.0F, 19.0F};
constexpr std::size_t shown_heraldries = 10;
constexpr std::size_t heraldries_in_a_row = 5;
constexpr Rect corner{0.0F, 0.0F, 176.0F, 60.0F};
// Where its description is.
constexpr float corner_x = 12.0F;
constexpr float corner_y = 202.0F;

constexpr float group_step = 58.0F;
constexpr Rect cross{373.0F, 25.0F, 23.0F, 22.0F};

constexpr float glow_seconds = 0.066F;
// By how many bitmaps the glow is ahead of that of the attribute, or of the skill in the order, before it.
constexpr std::size_t attribute_glow_ahead = 3;
constexpr std::size_t skill_glow_ahead = 6;

constexpr float burst_seconds = 0.2F;
constexpr float spark_seconds = 0.02F;
constexpr int sparks_at_once = 48;

std::string file_of(const char* format, std::size_t number) {
    std::array<char, 48> name{};
    std::snprintf(name.data(), name.size(), format, number);
    return name.data();
}

float half(float length) { return std::trunc(length / 2.0F); }

// The scale of the layout on the screen, and the left edge of the right half in pixels of the layout.
struct Placed {
    float scale;
    float right_x;
};
Placed placed(const Texture& right, float screen_width, float screen_height) {
    const float scale = screen_height / layout_height;
    return {scale, std::trunc(screen_width / scale) - right.width - right_margin};
}

float row_y(float first, std::size_t row) { return first + row_step * static_cast<float>(row); }

// Calls `use` with the number of each heraldry that the page shows, and with its place.
template <typename Use>
void each_heraldry(const CharacterPage& page, const CharacterPage::State& state, Use use) {
    std::size_t shown = 0;
    for (std::size_t number = 0; number < page.heraldry_icons.size() && shown < shown_heraldries; ++number) {
        if ((state.heraldries >> number & 1U) != 0) {
            const auto& icon = page.heraldry_icons[number].source;
            const auto column = static_cast<float>(shown % heraldries_in_a_row);
            const auto row = static_cast<float>(shown / heraldries_in_a_row);
            use(number, Rect{29.0F + 31.0F * column, 281.0F + 40.0F * row, icon.width, icon.height});
            ++shown;
        }
    }
}

// The same for each class, whose number is below 0 while its quest is open.
template <typename Use>
void each_class(const CharacterPage& page, const CharacterPage::State& state, float right_x, Use use) {
    for (std::size_t place = 0; place < state.classes.size(); ++place) {
        const int number = state.classes[place];
        const auto known = static_cast<std::size_t>(std::abs(number));
        if (number != 0 && known <= page.class_icons.size()) {
            const auto& icon = page.class_icons[known - 1].coloured.source;
            use(number, Rect{right_x + 88.0F + 47.0F * static_cast<float>(place), 68.0F, icon.width, icon.height});
        }
    }
}

template <typename Use>
void each_skill(const CharacterPage& page, const CharacterPage::State& state, float right_x, Use use) {
    std::array<std::size_t, CharacterPage::group_count> in_group{};
    for (const auto& skill : state.skills) {
        if (skill.group < in_group.size() && skill.number < page.skill_icons.size()) {
            const auto& icon = page.skill_icons[skill.number].coloured.source;
            use(skill, Rect{right_x + 20.0F + 37.0F * static_cast<float>(in_group[skill.group]++),
                            146.0F + group_step * static_cast<float>(skill.group), icon.width, icon.height});
        }
    }
}

std::string with_sign(int number) { return (number >= 0 ? "+" : "") + std::to_string(number); }

} // namespace

std::string CharacterPage::attribute_glow_file(std::size_t frame) {
    return file_of("interface/intf_efx/att_efxa%02zu.bmp", frame);
}

std::string CharacterPage::skill_glow_file(std::size_t frame) {
    return file_of("interface/intf_efx/skill_efxa%02zu.bmp", frame);
}

std::optional<CharacterPage::Spot> CharacterPage::under(const State& state, float x, float y, float screen_width,
                                                        float screen_height) const {
    const auto [scale, right_x] = placed(right, screen_width, screen_height);
    const float across = x / scale;
    const float down = y / scale;
    std::optional<Spot> found;
    const auto look = [&](Spot::Kind kind, std::size_t number, const Rect& place) {
        if (!found && contains(place, across, down)) {
            found = Spot{kind, number};
        }
    };
    for (std::size_t i = 0; i < attribute_count; ++i) {
        look(Spot::Kind::Attribute, i,
             {attribute_row.x, row_y(attribute_row.y, i), attribute_row.width, attribute_row.height});
    }
    each_heraldry(*this, state,
                  [&](std::size_t number, const Rect& place) { look(Spot::Kind::Heraldry, number, place); });
    each_class(*this, state, right_x, [&](int number, const Rect& place) {
        look(Spot::Kind::Class, static_cast<std::size_t>(std::abs(number)), place);
    });
    each_skill(*this, state, right_x,
               [&](const State::Skill& skill, const Rect& place) { look(Spot::Kind::Skill, skill.number, place); });
    look(Spot::Kind::Cross, 0, {right_x + cross.x, cross.y, cross.width, cross.height});
    look(Spot::Kind::Corner, 0, corner);
    return found;
}

std::optional<CharacterPage::Spot> CharacterPage::pressed(const State& state, float x, float y, float screen_width,
                                                          float screen_height) const {
    const auto spot = under(state, x, y, screen_width, screen_height);
    const bool asks =
        spot && (spot->kind == Spot::Kind::Cross ||
                 (spot->kind == Spot::Kind::Attribute && state.attributes[spot->number].can_raise) ||
                 (spot->kind == Spot::Kind::Skill && std::ranges::any_of(state.skills, [&](const State::Skill& skill) {
                      return skill.number == spot->number && skill.can_raise;
                  })));
    return asks ? spot : std::nullopt;
}

void CharacterPage::add(std::vector<Sprite>& sprites, const State& state, const ItemFrame& description, float x,
                        float y, float screen_width, float screen_height) const {
    add_halves(sprites, state, screen_width, screen_height);
    if (const auto spot = under(state, x, y, screen_width, screen_height)) {
        describe(sprites, *spot, state, description, screen_width, screen_height);
    }
    add_sparks(sprites, screen_height);
}

void CharacterPage::add_halves(std::vector<Sprite>& sprites, const State& state, float screen_width,
                               float screen_height) const {
    const auto [scale, right_x] = placed(right, screen_width, screen_height);
    const auto filter = scale == std::floor(scale) ? Filter::Nearest : Filter::Linear;
    const auto put_region = [&](const Region& region, float left_edge, float top) {
        sprites.push_back({region.texture,
                           region.source,
                           {left_edge * scale, top * scale, region.source.width * scale, region.source.height * scale},
                           filter});
    };
    const auto put = [&](const Texture& texture, float left_edge, float top) {
        put_region({texture.number, {0.0F, 0.0F, texture.width, texture.height}}, left_edge, top);
    };
    const auto write = [&](const Font& font, std::string_view text, float left_edge, float top) {
        add_text(sprites, font, text, left_edge * scale, top * scale, {1.0F, 1.0F, 1.0F, 1.0F}, {scale, scale});
    };
    const auto centred = [&](const Font& font, std::string_view text, float middle, float top) {
        write(font, text, middle - half(width_of(font, text)), top);
    };
    const auto frame = glow_frame();

    put(left, left_x, left_y);
    const auto& race = races[std::min(state.race, race_count - 1)];
    centred(value_font, with_ascii_capitals(race + ' ' + sexes[state.is_female ? 1 : 0]), 104.0F, 77.0F);
    for (std::size_t i = 0; i < attribute_count; ++i) {
        const auto& attribute = state.attributes[i];
        const float top = row_y(attribute_y, i);
        write(label_font, attributes[i], 31.0F, top);
        centred(value_font, std::to_string(attribute.in_use), 115.0F, top);
        centred(value_font, std::to_string(attribute.own), 148.0F, top);
        if (attribute.can_raise) {
            put(plus, 166.0F, top - 2.0F);
            put(attribute_glow[(frame + attribute_glow_ahead * i) % attribute_glow.size()], 20.0F, top - 6.0F);
        }
    }
    centred(value_font, words[Heraldry], 57.0F, 263.0F);
    each_heraldry(*this, state, [&](std::size_t number, const Rect& place) {
        put_region(heraldry_icons[number], place.x, place.y);
    });
    for (std::size_t i = 0; i < number_count; ++i) {
        const float top = row_y(number_y, i);
        const auto text_of = [&](int number) {
            return i == Damage || i == Speed ? with_sign(number) : std::to_string(number);
        };
        write(label_font, numbers[i], 31.0F, top);
        centred(value_font, text_of(state.numbers[i].first), 119.0F, top);
        centred(value_font, text_of(state.numbers[i].second), 160.0F, top);
    }

    put(right, right_x, right_y);
    const auto captioned = [&](Word word, const std::string& value, float middle, float value_middle, float top) {
        centred(label_font, words[word], right_x + middle, top);
        centred(value_font, value, right_x + value_middle, top + 17.0F);
    };
    captioned(Level, std::to_string(state.level), 71.0F, 71.0F, 24.0F);
    captioned(Experience, std::to_string(state.experience), 335.0F, 334.0F, 24.0F);
    captioned(Points, std::to_string(state.points), 45.0F, 45.0F, 74.0F);
    captioned(NextLevel, '+' + std::to_string(state.experience_to_next_level), 361.0F, 361.0F, 74.0F);
    centred(value_font, words[Specializations], right_x + 203.0F, 41.0F);
    each_class(*this, state, right_x, [&](int number, const Rect& place) {
        const auto& icon = class_icons[static_cast<std::size_t>(std::abs(number)) - 1];
        put_region(number > 0 ? icon.coloured : icon.grey, place.x, place.y);
    });
    for (std::size_t group = 0; group < group_count; ++group) {
        centred(value_font, groups[group], right_x + 55.0F, 130.0F + group_step * static_cast<float>(group));
    }
    each_skill(*this, state, right_x, [&](const State::Skill& skill, const Rect& place) {
        const auto& icon = skill_icons[skill.number];
        put_region(skill.level > 0 ? icon.coloured : icon.grey, place.x, place.y);
        if (skill.level > 0) {
            const auto level = std::to_string(skill.level);
            write(value_font, level, place.x + place.width - width_of(value_font, level) - 8.0F,
                  place.y + place.height - 18.0F);
        }
        if (skill.can_raise) {
            put(skill_glow[(frame + skill_glow_ahead * skill.place) % skill_glow.size()], place.x - 2.0F,
                place.y - 2.0F);
        } else if (skill.favoured) {
            put_region(gold_frame, place.x, place.y);
        }
    });
}

void CharacterPage::describe(std::vector<Sprite>& sprites, const Spot& spot, const State& state,
                             const ItemFrame& description, float screen_width, float screen_height) const {
    const float right_x = placed(right, screen_width, screen_height).right_x;
    const auto write = [&](std::span<const std::string> texts, float left_edge, float top, int cost = 0) {
        std::vector<FrameLine> lines;
        for (const auto& text : texts) {
            lines.push_back({text});
        }
        description.add(sprites, lines, left_edge, top, screen_width, screen_height, cost);
    };
    const auto about = [](const std::vector<std::vector<std::string>>& texts, std::size_t number) {
        return number < texts.size() ? std::span(texts[number]) : std::span<const std::string>{};
    };
    const float beside_the_left = left.width + 18.0F;
    const float in_the_right = right_x + right_margin + 18.0F;
    const float below_the_right = right.height + 20.0F;
    const auto number = spot.number;
    switch (spot.kind) {
    case Spot::Kind::Attribute:
        write(about(about_attributes, number), beside_the_left, row_y(attribute_row.y, number),
              state.attributes[number].price);
        break;
    case Spot::Kind::Heraldry:
        each_heraldry(*this, state, [&](std::size_t shown, const Rect& place) {
            if (shown == number) {
                write(about(about_heraldries, number), beside_the_left, place.y);
            }
        });
        break;
    case Spot::Kind::Class: write(about(about_classes, number), in_the_right, below_the_right); break;
    case Spot::Kind::Skill:
        write(about(about_skills, number), in_the_right, below_the_right,
              std::ranges::find(state.skills, number, &State::Skill::number)->price);
        break;
    case Spot::Kind::Cross:
        CollectorsCanvas(sprites, CollectorsLayout(screen_width, screen_height))
            .put(lit_cross, right_x + cross.x + 1.0F, cross.y + 1.0F);
        break;
    case Spot::Kind::Corner: {
        // 1.5C `004e14d0`.
        std::vector<std::string> texts{words[PersonalStats]};
        for (std::size_t i = 0; i < resistance_count; ++i) {
            const auto& [bare, geared] = state.resistances[i];
            texts.push_back(resistances[i] + ": " + std::to_string(geared) + "% (" + std::to_string(bare) + "%)");
        }
        write(texts, corner_x, corner_y);
        break;
    }
    }
}

void CharacterPage::add_sparks(std::vector<Sprite>& sprites, float screen_height) const {
    const float scale = screen_height / layout_height;
    const auto filter = scale == std::floor(scale) ? Filter::Nearest : Filter::Linear;
    for (const auto& spark : flying_) {
        const auto& texture = sparks[spark.left[0] > 0.0F ? 0 : 1];
        sprites.push_back({texture.number,
                           {0.0F, 0.0F, texture.width, texture.height},
                           {std::trunc(spark.x) * scale, std::trunc(spark.y) * scale, texture.width * scale,
                            texture.height * scale},
                           filter,
                           {1.0F, 1.0F, 1.0F, spark.alpha}});
    }
}

void CharacterPage::throw_sparks(const Spot& raised, const State& state, float screen_width, float screen_height) {
    if (raised.kind == Spot::Kind::Attribute) {
        throw_sparks_from_a_row(101.0F, row_y(116.0F, raised.number));
        return;
    }
    from_a_row_ = false;
    each_skill(*this, state, placed(right, screen_width, screen_height).right_x,
               [&](const State::Skill& skill, const Rect& place) {
                   if (raised == Spot{Spot::Kind::Skill, skill.number}) {
                       source_x_ = place.x + 11.0F;
                       source_y_ = place.y + 13.0F;
                   }
               });
    start_the_burst();
}

void CharacterPage::throw_sparks_from_a_row(float x, float y) {
    from_a_row_ = true;
    source_x_ = x;
    source_y_ = y;
    start_the_burst();
}

void CharacterPage::start_the_burst() {
    flying_.clear();
    throws_for_ = burst_seconds;
    since_the_last_ = 0.0F;
    for (int i = 0; i < sparks_at_once; ++i) {
        throw_one_spark();
    }
}

// 1.5C `0052a320`.
void CharacterPage::throw_one_spark() {
    const auto between = [&](float from, float to) { return std::uniform_real_distribution(from, to)(random_); };
    Spark spark{.across = between(-2.0F, 2.0F), .down = between(-3.2F, 0.8F)};
    spark.x = source_x_ + spark.across / 2.0F;
    spark.y = source_y_ + spark.down / 2.0F;
    if (from_a_row_) {
        spark.x += between(-83.0F, 83.0F);
        spark.y = source_y_ + spark.down / 5.0F;
        spark.down = between(-2.2F, -0.2F);
    }
    spark.gravity = between(1.75F, 2.75F);
    spark.alpha = between(207.0F, 255.0F) / 255.0F;
    spark.left = {between(0.2F, 0.4F), between(0.4F, 0.8F)};
    flying_.push_back(spark);
}

std::size_t CharacterPage::glow_frame() const { return static_cast<std::size_t>(glow_clock_ / glow_seconds); }

// 1.5C `0052a5d0`.
void CharacterPage::advance(float seconds) {
    constexpr float cycle = glow_seconds * static_cast<float>(attribute_glow_frames * skill_glow_frames);
    glow_clock_ = std::fmod(glow_clock_ + seconds, cycle);

    since_the_last_ += std::min(seconds, throws_for_);
    throws_for_ = std::max(throws_for_ - seconds, 0.0F);
    for (; since_the_last_ >= spark_seconds; since_the_last_ -= spark_seconds) {
        throw_one_spark();
    }
    for (auto& spark : flying_) {
        spark.left[spark.left[0] > 0.0F ? 0 : 1] -= seconds;
        spark.x += 60.0F * seconds * spark.across;
        spark.y += 60.0F * seconds * spark.down;
        const float kept = std::max(1.0F - 5.0F * seconds, 0.0F);
        spark.across *= kept;
        spark.down *= kept;
        spark.fall += seconds * spark.gravity;
        spark.y += spark.fall * spark.fall * seconds * 96.0F;
    }
    std::erase_if(flying_, [](const Spark& spark) { return spark.left[1] <= 0.0F; });
}

} // namespace odl::ui
