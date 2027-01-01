#include "engine/ui/steam_new_character.h"

#include "engine/ui/steam_canvas.h"

#include <algorithm>

namespace odl::ui {

namespace {

using State = SteamNewCharacter::State;
using Step = State::Step;
using Spot = SteamNewCharacter::Spot;
using Kind = Spot::Kind;

// The pieces in texels of their textures, and the places in pixels of Steam's layout.
constexpr Rect panel{0.0F, 0.0F, 455.0F, 757.0F};
constexpr float panel_place = 15.0F;
constexpr Rect class_frame{142.0F, 63.0F, 50.0F, 50.0F};
constexpr Rect button_piece{256.0F, 43.0F, 169.0F, 52.0F};
constexpr Rect lit_button{436.0F, 43.0F, 169.0F, 52.0F};
constexpr Rect lit_down{61.0F, 976.0F, 30.0F, 25.0F};
constexpr Rect lit_up{125.0F, 976.0F, 30.0F, 25.0F};
constexpr Rect lit_previous{193.0F, 980.0F, 24.0F, 19.0F};
constexpr Rect lit_next{253.0F, 980.0F, 24.0F, 19.0F};
constexpr float chosen_heraldry_y = 184.0F;

constexpr float panel_middle = 241.0F;
constexpr float heading_x = 122.0F;
constexpr float label_x = 68.0F;
constexpr float row_step = 18.0F;
constexpr std::size_t heads_in_a_row = 5;

// Where a description ends, to the right and below.
constexpr float description_right = 1260.0F;
constexpr float description_bottom = 924.0F;

Rect class_place(std::size_t place) { return {72.0F + 96.0F * static_cast<float>(place), 113.0F, 52.0F, 52.0F}; }

Rect heraldry_place(std::size_t place) {
    return {160.0F + 34.0F * static_cast<float>(place % 8), 365.0F + 43.0F * static_cast<float>(place / 8), 35.0F,
            44.0F};
}

// Of a head, from the place or the piece of the first one.
Rect head(std::size_t figure, float x, float y, float row_height) {
    const bool is_below = figure >= heads_in_a_row;
    const auto column = static_cast<float>(figure % heads_in_a_row);
    return {x + 78.0F * column + (is_below ? 38.0F : 0.0F), y + (is_below ? row_height : 0.0F), 70.0F, 77.0F};
}
Rect head_piece(std::size_t figure) { return head(figure, 38.0F, 788.0F, 80.0F); }
Rect head_place(std::size_t figure) { return head(figure, 52.0F, 455.0F, 80.0F); }

Rect in_row(const Rect& first, std::size_t row) {
    return {first.x, first.y + row_step * static_cast<float>(row), first.width, first.height};
}
Rect down_place(std::size_t attribute) { return in_row({245.0F, 236.0F, 30.0F, 25.0F}, attribute); }
Rect up_place(std::size_t attribute) { return in_row({309.0F, 236.0F, 30.0F, 25.0F}, attribute); }
Rect previous_place(std::size_t look) { return in_row({193.0F, 664.0F, 24.0F, 19.0F}, look); }
Rect next_place(std::size_t look) { return in_row({401.0F, 664.0F, 24.0F, 19.0F}, look); }

// Calls `use` with each button that the step has: its kind, its text and its place (steam `004f7eb0`).
template <typename Use>
void each_button(Step step, Use use) {
    const auto place = [](float x) { return Rect{x, 948.0F, button_piece.width, button_piece.height}; };
    if (step == Step::Hero) {
        use(Kind::NewHero, SteamNewCharacter::NewHero, place(16.0F));
    } else if (step == Step::Making) {
        use(Kind::Done, SteamNewCharacter::Done, place(16.0F));
    }
    use(Kind::Exit, SteamNewCharacter::Exit, place(1095.0F));
    if (step == Step::Hero) {
        use(Kind::Play, SteamNewCharacter::Play, place(910.0F));
    }
}

} // namespace

// Steam `004f7990`.
Sprite SteamNewCharacter::backdrop(float screen_width, float screen_height) const {
    const bool is_wide = SteamLayout(screen_width, screen_height).margin > 0.0F;
    const auto& image = backdrops[is_wide ? 1 : 0];
    return {image.number, {0.0F, 0.0F, image.width, image.height}, {0.0F, 0.0F, screen_width, screen_height},
            Filter::Linear};
}

void SteamNewCharacter::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
                            float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    const auto& worded = PlayerFrame::shown_name;
    const bool is_made = state.step == Step::Hero;
    const auto is_lit = [&](Kind kind, std::size_t number) { return lit == Spot{kind, number}; };
    const auto line_of = [](float first, std::size_t row) { return first + row_step * static_cast<float>(row); };

    canvas.put(texture.number, panel, panel_place, panel_place);
    if (is_made) {
        canvas.write(fonts[Name], state.heading[0], heading_x, 50.0F);
        canvas.write(fonts[SmallTitle], state.heading[1], heading_x, 67.0F);
    } else {
        canvas.write_centred(fonts[Name], worded(texts[NewHeroTitle]), panel_middle, 50.0F);
        canvas.write_centred(fonts[SmallTitle], worded(texts[NewHeroHint]), panel_middle, 67.0F);
    }

    const auto add_class = [&](std::size_t number, std::size_t place) {
        const auto at = class_place(place);
        const bool is_chosen = number == state.first_class;
        canvas.put(class_icons.number, PlayerFrame::class_icon(number), at.x, at.y);
        if (is_chosen && !is_made) {
            canvas.put(highlight.number, class_frame, at.x + 1.0F, at.y + 1.0F);
        }
        const auto name = worded(classes.at(number - 1));
        canvas.write_centred(fonts[is_chosen ? LitWord : Word], name, at.x + 26.0F, is_chosen ? 189.0F : 198.0F);
        if (is_chosen) {
            canvas.write_centred(fonts[LitWord], worded(texts[ClassWord]), at.x + 26.0F, 207.0F);
        }
    };
    if (is_made) {
        add_class(state.first_class, 0);
    } else {
        for (std::size_t place = 0; place < class_count; ++place) {
            add_class(place + 1, place);
        }
    }

    for (std::size_t i = 0; i < attribute_count; ++i) {
        canvas.write(fonts[Label], worded(attributes[i]), label_x, line_of(251.0F, i));
        const bool is_raised = !is_made && state.put_in[i] > 0;
        canvas.write_centred(fonts[is_raised ? RaisedValue : Value], std::to_string(state.attributes[i]), 291.0F,
                             line_of(251.0F, i));
        if (is_lit(Kind::ArrowDown, i)) {
            canvas.put(texture.number, lit_down, down_place(i).x, down_place(i).y);
        } else if (is_lit(Kind::ArrowUp, i)) {
            canvas.put(texture.number, lit_up, up_place(i).x, up_place(i).y);
        }
    }
    canvas.write_centred(fonts[SmallTitle], worded(texts[BonusPoints]), 386.0F, 269.0F);
    canvas.write_centred(fonts[Value], std::to_string(state.points), 384.0F, 297.0F);

    canvas.write_centred(fonts[Title], worded(texts[Heraldry]), 94.0F, 389.0F);
    for (std::size_t place = 0; place < state.heraldries.size(); ++place) {
        const auto number = state.heraldries[place];
        auto icon = SteamClasses::heraldry_icon(number);
        if (!is_made && number == state.heraldry) {
            icon.y += chosen_heraldry_y;
        }
        canvas.put(heraldry_icons.number, icon, heraldry_place(place).x, heraldry_place(place).y);
    }

    for (std::size_t i = 0; i < figure_count; ++i) {
        canvas.put(texture.number, head_piece(i), head_place(i).x, head_place(i).y);
    }
    const auto& chosen = figures.at(state.figure);
    const float head_middle = head_place(state.figure).x + 32.0F;
    const float race_line = state.figure < heads_in_a_row ? 432.0F : 624.0F;
    canvas.write_centred(fonts[Name], worded(races[chosen.race]), head_middle, race_line);
    canvas.write_centred(fonts[Name], worded(sexes[chosen.is_female ? 1 : 0]), head_middle, race_line + 15.0F);

    for (std::size_t i = 0; i < look_count; ++i) {
        const auto choice = state.looks[i];
        const auto value = i == Hand ? texts[choice == 0 ? LeftHanded : RightHanded]
                                     : look_values[i - 1] + ' ' + static_cast<char>('A' + choice);
        canvas.write(fonts[Label], worded(looks[i]), label_x, line_of(677.0F, i));
        canvas.write_centred(fonts[Value], worded(value), 309.0F, line_of(677.0F, i));
        if (is_lit(Kind::Previous, i)) {
            canvas.put(texture.number, lit_previous, previous_place(i).x, previous_place(i).y);
        } else if (is_lit(Kind::Next, i)) {
            canvas.put(texture.number, lit_next, next_place(i).x, next_place(i).y);
        }
    }

    each_button(state.step, [&](Kind kind, Text text, const Rect& place) {
        canvas.put(button.number, is_lit(kind, 0) ? lit_button : button_piece, place.x, place.y);
        canvas.write_centred(fonts[is_lit(kind, 0) ? LitWord : Word], worded(texts[text]), place.x + 83.0F,
                             place.y + 26.0F);
    });
}

// Steam `004f8f40`, `004f90a0`, `004f9150` and `004f8d00`.
void SteamNewCharacter::describe(std::vector<Sprite>& sprites, const Spot& spot, const SteamItemFrame& frame,
                                 float screen_width, float screen_height) const {
    const auto* about = [&]() -> const std::vector<std::string>* {
        switch (spot.kind) {
        case Kind::ArrowDown:
        case Kind::ArrowUp: return &about_attributes.at(spot.number);
        case Kind::Class: return &about_classes.at(spot.number - 1);
        case Kind::Head: return &about_races.at(figures.at(spot.number).race);
        case Kind::Heraldry: return &about_heraldries.at(spot.number);
        default: return nullptr;
        }
    }();
    if (about == nullptr || about->empty()) {
        return;
    }
    const bool is_heraldry = spot.kind == Kind::Heraldry;
    std::vector<FrameLine> lines;
    for (const auto& line : *about) {
        lines.push_back({line, lines.empty() ? (is_heraldry ? FrameLine::GoldTitle : FrameLine::Title)
                                             : (is_heraldry ? FrameLine::Plain : FrameLine::Gold)});
    }
    frame.add(sprites, lines, -description_right, -description_bottom, screen_width, screen_height);
}

// The arrows of two rows of attributes overlap, and the upper one answers.
std::optional<SteamNewCharacter::Spot> SteamNewCharacter::pressed(const State& state, float x, float y,
                                                                  float screen_width, float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    std::optional<Spot> found;
    const auto look = [&](Kind kind, std::size_t number, const Rect& place) {
        if (!found && contains(place, across, down)) {
            found = Spot{kind, number};
        }
    };
    each_button(state.step, [&](Kind kind, Text, const Rect& place) { look(kind, 0, place); });
    if (state.step != Step::Making) {
        return found;
    }
    for (std::size_t place = 0; place < class_count; ++place) {
        look(Kind::Class, place + 1, class_place(place));
    }
    for (std::size_t i = 0; i < attribute_count; ++i) {
        if (state.put_in[i] > 0) {
            look(Kind::ArrowDown, i, down_place(i));
        }
        if (state.points > 0) {
            look(Kind::ArrowUp, i, up_place(i));
        }
    }
    for (std::size_t place = 0; place < state.heraldries.size(); ++place) {
        look(Kind::Heraldry, state.heraldries[place], heraldry_place(place));
    }
    for (std::size_t i = 0; i < figure_count; ++i) {
        look(Kind::Head, i, head_place(i));
    }
    for (std::size_t i = 0; i < (state.has_hair ? look_count : HairStyle); ++i) {
        look(Kind::Previous, i, previous_place(i));
        look(Kind::Next, i, next_place(i));
    }
    return found;
}

} // namespace odl::ui
