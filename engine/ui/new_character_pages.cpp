#include "engine/ui/new_character_pages.h"

#include "engine/ui/collectors_canvas.h"

#include <cstdio>

namespace odl::ui {

namespace {

using Step = NewCharacterPages::Step;
using OnPage = CharacterPage::Spot::Kind;

// In pixels of the layout.
constexpr float middle_x = 205.0F;
constexpr float middle_y = 37.0F;
constexpr float label_x = 294.0F;
constexpr float label_y = 385.0F;
constexpr float left_arrow_x = 216.0F;
constexpr float right_arrow_x = 358.0F;
constexpr float arrow_y = 383.0F;
constexpr float arrow_glow_x = 212.0F;
constexpr float row_step = 23.0F;
constexpr Rect heraldry_frame{208.0F, 373.0F, 143.0F, 118.0F};
constexpr std::size_t heraldries_in_a_row = 5;
constexpr float about_heraldry_x = 201.0F;
constexpr float about_heraldry_y = 300.0F;
constexpr Rect name_place{54.0F, 6.0F, 120.0F, 10.0F};
constexpr float help_width = 365.0F;
constexpr float help_height = 81.0F;
constexpr Colour black{0.0F, 0.0F, 0.0F, 1.0F};
// 0xd5ee of 5, 6 and 5 bits.
constexpr Colour gold{26.0F / 31.0F, 47.0F / 63.0F, 14.0F / 31.0F, 1.0F};
// The glow of each row is ahead of that of the row above.
constexpr std::size_t glow_frames_ahead = 3;

float row_y(float first, std::size_t row) { return first + row_step * static_cast<float>(row); }

bool offers(const NewCharacterPages::State& state, std::size_t button) {
    switch (button) {
    case NewCharacterPages::GoBack: return state.step != Step::LastHero;
    case NewCharacterPages::Continue:
        return state.step == Step::Looks || state.step == Step::Points || state.step == Step::Name;
    case NewCharacterPages::Play:
        return state.step == Step::Result || (state.step == Step::LastHero && state.has_last_hero);
    default: return state.step == Step::LastHero;
    }
}

bool answers(const NewCharacterPages::State& state, std::size_t row) {
    return state.has_hair || row < NewCharacterPages::HairStyle;
}

bool is_lit(Step step, OnPage spot) {
    switch (spot) {
    case OnPage::Attribute:
    case OnPage::Skill: return step == Step::Points;
    case OnPage::Class: return step == Step::Looks;
    case OnPage::Cross: return step != Step::Name;
    default: return false;
    }
}

// Calls `use` with each button that the step has, and with its place.
template <typename Use>
void each_button(const NewCharacterPages& pages, const NewCharacterPages::State& state, Use use) {
    float x = 16.0F;
    for (std::size_t button = 0; button < NewCharacterPages::button_count; ++button) {
        if (offers(state, button)) {
            use(button, Rect{x, CollectorsLayout::height - 50.0F, pages.button.width, pages.button.height});
            x += 192.0F;
        }
    }
}

// Calls `use` with the number of each heraldry, and with the place of its icon.
template <typename Use>
void each_heraldry(const NewCharacterPages& pages, const NewCharacterPages::State& state, Use use) {
    for (std::size_t i = 0; i < state.heraldries.size(); ++i) {
        const auto& icon = pages.page.heraldry_icons.at(state.heraldries[i]).source;
        use(state.heraldries[i],
            Rect{heraldry_frame.x + 16.0F + 31.0F * static_cast<float>(i % heraldries_in_a_row),
                 heraldry_frame.y + 15.0F + 40.0F * static_cast<float>(i / heraldries_in_a_row), icon.width,
                 icon.height});
    }
}

// What the two halves tell of the spot.
std::optional<CharacterPage::Spot> told_by_the_page(const NewCharacterPages::State& state,
                                                    const std::optional<NewCharacterPages::Spot>& spot) {
    using Kind = NewCharacterPages::Spot::Kind;
    if (!spot) {
        return std::nullopt;
    }
    if (spot->kind == Kind::Page) {
        return spot->on_page;
    }
    if ((spot->kind == Kind::Previous || spot->kind == Kind::Next) && spot->number == NewCharacterPages::Class) {
        return CharacterPage::Spot{OnPage::Class, static_cast<std::size_t>(state.hero.classes.front())};
    }
    return std::nullopt;
}

} // namespace

std::string NewCharacterPages::arrow_glow_file(std::size_t frame) {
    std::array<char, 48> name{};
    std::snprintf(name.data(), name.size(), "interface/intf_efx/prof_efxa%02zu.bmp", frame);
    return name.data();
}

std::optional<NewCharacterPages::Spot> NewCharacterPages::under(const State& state, float x, float y,
                                                                float screen_width, float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const float across = x / layout.scale;
    const float down = y / layout.scale;
    std::optional<Spot> found;
    each_button(*this, state, [&](std::size_t number, const Rect& place) {
        if (contains(place, across, down)) {
            found = Spot{Spot::Kind::Button, number};
        }
    });
    for (std::size_t row = 0; state.step == Step::Looks && row < row_count; ++row) {
        const float top = row_y(arrow_y, row);
        if (!answers(state, row)) {
            break;
        }
        if (contains({left_arrow_x, top, left_arrow.width, left_arrow.height}, across, down)) {
            found = Spot{Spot::Kind::Previous, row};
        }
        if (contains({right_arrow_x, top, right_arrow.width, right_arrow.height}, across, down)) {
            found = Spot{Spot::Kind::Next, row};
        }
    }
    if (state.step == Step::Heraldry) {
        each_heraldry(*this, state, [&](std::size_t number, const Rect& place) {
            if (contains(place, across, down)) {
                found = Spot{Spot::Kind::Heraldry, number};
            }
        });
    }
    if (const auto on_page = page.under(state.hero, x, y, screen_width, screen_height);
        !found && on_page && is_lit(state.step, on_page->kind)) {
        found = Spot{Spot::Kind::Page, 0, *on_page};
    }
    return found;
}

std::optional<NewCharacterPages::Spot> NewCharacterPages::pressed(const State& state, float x, float y,
                                                                  float screen_width, float screen_height) const {
    const auto spot = under(state, x, y, screen_width, screen_height);
    const bool answers = spot && (spot->kind != Spot::Kind::Page ||
                                  page.pressed(state.hero, x, y, screen_width, screen_height).has_value());
    return answers ? spot : std::nullopt;
}

void NewCharacterPages::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
                            const ItemFrame& frame, double seconds, float screen_width, float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);

    auto hero = state.hero;
    if (state.step != Step::Points) {
        for (auto& attribute : hero.attributes) {
            attribute.can_raise = false;
        }
        for (auto& skill : hero.skills) {
            skill.can_raise = false;
        }
    }
    page.add_halves(sprites, hero, screen_width, screen_height);

    canvas.put(middle, middle_x, middle_y);
    for (std::size_t row = 0; row < row_count; ++row) {
        if (answers(state, row)) {
            canvas.write_centred(page.label_font, row == Hand && state.is_right_handed ? right_handed : rows[row],
                                 label_x, row_y(label_y, row));
        }
        if (state.step == Step::Looks) {
            const float top = row_y(arrow_y, row);
            canvas.put(left_arrow, left_arrow_x, top);
            canvas.put(right_arrow, right_arrow_x, top);
            if (answers(state, row)) {
                canvas.put(arrow_glow[(page.glow_frame() + glow_frames_ahead * row) % arrow_glow.size()], arrow_glow_x,
                           top - 4.0F);
            }
        }
    }

    status_bar.add(sprites, state.bar, seconds, screen_height);
    each_button(*this, state, [&](std::size_t number, const Rect& place) {
        canvas.put(button, place.x, place.y);
        canvas.write_centred(page.label_font, buttons[number], place.x + place.width / 2.0F, place.y + 5.0F);
    });
    if (state.step == Step::Heraldry) {
        frame.add_frame(canvas, heraldry_frame, {}, 1.0F);
        each_heraldry(*this, state, [&](std::size_t number, const Rect& place) {
            canvas.put(page.heraldry_icons[number], place.x, place.y);
        });
    }

    const auto told = told_by_the_page(state, lit);
    if (told) {
        page.describe(sprites, *told, state.hero, frame, screen_width, screen_height);
    }
    if (lit && lit->kind == Spot::Kind::Heraldry) {
        std::vector<FrameLine> lines;
        for (const auto& text : page.about_heraldries.at(lit->number)) {
            lines.push_back({text});
        }
        frame.add(sprites, lines, about_heraldry_x, about_heraldry_y, screen_width, screen_height);
    }
    // The text about a class or a skill takes the place of the help.
    const bool hides_the_help = told && (told->kind == OnPage::Class || told->kind == OnPage::Skill);
    if (const auto& lines = help[static_cast<std::size_t>(state.step)]; !lines.empty() && !hides_the_help) {
        canvas.outline(white, {layout.width - 387.0F, CollectorsLayout::height - 102.0F, help_width, help_height},
                       2.0F, gold);
        float top = CollectorsLayout::height - 86.0F;
        for (const auto& line : lines) {
            canvas.write_centred(page.value_font, line, layout.width - 205.0F, top);
            top += 12.0F;
        }
    }
    if (state.typed != nullptr) {
        canvas.fill(white, name_place, black);
        canvas.write_typed(status_bar.name_font, state.typed->name, state.typed->shows_cursor,
                           name_place.x + name_place.width / 2.0F, name_place.y);
    }
    page.add_sparks(sprites, screen_height);
}

void NewCharacterPages::throw_sparks(const Spot& pressed, const State& state, float screen_width,
                                     float screen_height) {
    if (pressed.kind == Spot::Kind::Page) {
        page.throw_sparks(pressed.on_page, state.hero, screen_width, screen_height);
    } else {
        page.throw_sparks_from_a_row(290.0F, row_y(arrow_y, pressed.number) + (pressed.number == Race ? 7.0F : 5.0F));
    }
}

} // namespace odl::ui
