#include "ui.h"

#include "engine/rules/growth.h"
#include "engine/rules/making.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace odl;
using ui::NewCharacterPages;
using ui::SteamNewCharacter;
using Step = NewCharacterPages::Step;

namespace {

constexpr std::size_t max_characters_of_a_name = 32;

// A race without females has one figure, whatever the sex.
template <typename Figures>
std::size_t figure_of(const Figures& figures, const rules::Choice& choice) {
    const auto figure = std::ranges::find_if(figures, [&](const auto& each) {
        return data::player_body_type(each.race, each.is_female) ==
               data::player_body_type(choice.race, choice.is_female);
    });
    return static_cast<std::size_t>(figure - figures.begin());
}

// `step` further among `count` choices, and round at the ends.
std::uint8_t gone_round(std::size_t choice, int step, std::size_t count) {
    const auto choices = static_cast<int>(count);
    return static_cast<std::uint8_t>((static_cast<int>(choice) + step + choices) % choices);
}

} // namespace

void Ui::load_new_character(const Game& game) {
    new_character_.reset();
    const auto skin = skin_of(Role::NewCharacter);
    if (!in_the_menu() || skin == data::UiSkin::Plain) {
        return;
    }
    auto& making = new_character_.emplace(game, *device_, render_pass_);
    if (skin == data::UiSkin::Collectors) {
        making.collectors = read_new_character_pages(game);
        making.backdrop.set_texture(0, {1, 1, false, {std::byte{0}, std::byte{0}, std::byte{0}, std::byte{255}}});
        show_the_last_hero();
        return;
    }
    making.steam = read_steam_new_character(game);
    // The plain window leaves the roll to `rules::new_character`.
    if (!choice_.points) {
        choice_.points = rules::rolled_attribute_points(random_);
    }
}

NewCharacterPages Ui::read_new_character_pages(const Game& game) {
    using ui::Transparency;
    NewCharacterPages pages;
    pages.page = character_page_ ? *character_page_ : read_character_page(game);
    pages.status_bar = status_bar_ ? *status_bar_ : read_status_bar(game);
    pages.middle = art(game, NewCharacterPages::middle_file, Transparency::GreenKey);
    pages.button = art(game, NewCharacterPages::button_file, Transparency::GreenKey);
    pages.left_arrow = art(game, NewCharacterPages::left_arrow_file, Transparency::Opaque);
    pages.right_arrow = art(game, NewCharacterPages::right_arrow_file, Transparency::Opaque);
    for (std::size_t frame = 0; frame < pages.arrow_glow.size(); ++frame) {
        pages.arrow_glow[frame] = art(game, NewCharacterPages::arrow_glow_file(frame), Transparency::GreenKey);
    }
    pages.white = texture({1, 1, false, std::vector(4, std::byte{255})});
    const auto word_of = [this](std::uint32_t string) { return name_of(strings_, string); };
    std::ranges::transform(NewCharacterPages::button_strings, pages.buttons.begin(), word_of);
    std::ranges::transform(NewCharacterPages::row_strings, pages.rows.begin(), word_of);
    pages.right_handed = word_of(NewCharacterPages::right_handed_string);
    for (std::size_t step = 1; step < pages.help.size(); ++step) {
        pages.help[step] = texts_from(strings_with_places_, NewCharacterPages::help_strings[step]);
    }
    return pages;
}

NewCharacter::Steam Ui::read_steam_new_character(const Game& game) {
    using ui::SteamNameBox;
    using ui::Transparency;
    NewCharacter::Steam steam;
    auto& [screen, box] = steam;
    auto& backdrop = new_character_->backdrop;
    screen.texture = art(game, SteamNewCharacter::texture_file, Transparency::Alpha);
    screen.class_icons = art(game, SteamNewCharacter::class_icons_file, Transparency::Alpha);
    screen.highlight = art(game, SteamNewCharacter::highlight_file, Transparency::Alpha);
    screen.heraldry_icons = art(game, SteamNewCharacter::heraldry_file, Transparency::Alpha);
    screen.button = art(game, SteamNewCharacter::button_file, Transparency::Alpha);
    for (std::uint32_t i = 0; i < screen.backdrops.size(); ++i) {
        const auto image = ui::read_art(game.read(SteamNewCharacter::backdrop_files[i]), Transparency::Opaque);
        backdrop.set_texture(i, image);
        screen.backdrops[i] = {i, static_cast<float>(image.width), static_cast<float>(image.height)};
    }
    for (std::size_t style = 0; style < screen.fonts.size(); ++style) {
        screen.fonts[style] =
            atlas_font(game, SteamNewCharacter::font_numbers[style], style == SteamNewCharacter::Name);
    }

    const auto read_names = [this](std::span<std::string> names, std::uint32_t first) {
        for (auto& name : names) {
            name = name_of(strings_, first++);
        }
    };
    std::ranges::transform(SteamNewCharacter::text_strings, screen.texts.begin(),
                           [this](std::uint32_t string) { return name_of(strings_, string); });
    read_names(screen.attributes, SteamNewCharacter::first_attribute_string);
    read_names(screen.races, SteamNewCharacter::first_race_string);
    read_names(screen.sexes, SteamNewCharacter::first_sex_string);
    read_names(screen.classes, SteamNewCharacter::first_class_string + 1);
    read_names(screen.looks, SteamNewCharacter::first_look_string);
    read_names(screen.look_values, SteamNewCharacter::first_look_value_string);
    for (std::uint32_t i = 0; i < screen.about_attributes.size(); ++i) {
        screen.about_attributes[i] =
            texts_from(strings_with_places_, SteamNewCharacter::first_attribute_description + 5 * i);
    }
    for (std::uint32_t race = 0; race < screen.about_races.size(); ++race) {
        screen.about_races[race] =
            texts_from(strings_with_places_, SteamNewCharacter::first_race_description + 5 * race);
    }
    std::ranges::transform(SteamNewCharacter::class_descriptions, screen.about_classes.begin(),
                           [this](std::uint32_t first) { return texts_from(strings_with_places_, first); });
    for (std::uint32_t heraldry = 0; heraldry < data::Character::heraldry_count; ++heraldry) {
        screen.about_heraldries.push_back(about_heraldry(heraldry));
    }

    box = {.texture = art(game, SteamNameBox::texture_file, Transparency::Alpha),
           .frame = art(game, SteamNameBox::frame_file, Transparency::Alpha),
           .white = texture({1, 1, false, std::vector(4, std::byte{255})}),
           .title_font = atlas_font(game, SteamNameBox::title_font_number, false),
           .name_font = atlas_font(game, SteamNameBox::name_font_number, true),
           .title = name_of(strings_, SteamNewCharacter::name_title_string)};
    return steam;
}

void Ui::begin_a_new_hero() {
    choice_ = {};
    choice_.look = rules::first_look(choice_.race, choice_.is_female);
    if (new_character_->steam) {
        choice_.points = rules::rolled_attribute_points(random_);
    }
    new_character_->typed.reset();
}

void Ui::show_the_last_hero() {
    if (!new_character_->collectors) {
        return;
    }
    if (finished_hero_) {
        choice_ = *finished_hero_;
    } else {
        choice_ = {.name = {},
                   .race = choice_.race,
                   .is_female = choice_.is_female,
                   .first_class = choice_.first_class,
                   .look = rules::first_look(choice_.race, choice_.is_female)};
    }
    go_to_step(Step::LastHero);
}

bool Ui::shows_a_finished_hero() const { return new_character_->step == Step::LastHero && finished_hero_; }

data::Character Ui::new_hero() const {
    // Nothing is drawn by lot for a hero of the Collector's Edition.
    std::minstd_rand unused;
    const auto make = shows_a_finished_hero() ? rules::new_character : rules::unfinished_character;
    auto hero = make(*character_rules_, *item_table_, steam_version_, choice_, unused);
    if (new_character_->step < Step::Name && !shows_a_finished_hero()) {
        hero.heraldries = 0;
    }
    return hero;
}

NewCharacterPages::State Ui::shown_new_character(const data::Character& hero) const {
    const auto& typed = new_character_->typed;
    return {.step = new_character_->step,
            .has_last_hero = finished_hero_.has_value(),
            .hero = shown_character(hero),
            .bar = shown_status(hero),
            .is_right_handed = hero.is_right_handed,
            .has_hair = rules::hair_styles_of(hero.race, hero.is_female) > 0,
            .heraldries = rules::offered_heraldries({}, 0),
            .typed = typed ? &*typed : nullptr};
}

SteamNewCharacter::State Ui::shown_steam_new_character() const {
    using SteamStep = SteamNewCharacter::State::Step;
    // Nothing is rolled for a character whose points are known.
    std::minstd_rand unused;
    const auto hero = rules::new_character(*character_rules_, *item_table_, steam_version_, choice_, unused);
    const auto& look = choice_.look;
    SteamNewCharacter::State shown{
        .step = new_character_->typed ? SteamStep::Naming : choice_.name.empty() ? SteamStep::Making : SteamStep::Hero,
        .heading = steam_heading(hero, strings_),
        .first_class = choice_.first_class,
        .figure = figure_of(SteamNewCharacter::figures, choice_),
        .points = hero.attribute_points,
        .heraldry = choice_.heraldry,
        .looks = {choice_.is_right_handed ? 1U : 0U, look.skin, look.hair_style, look.hair_colour},
        .has_hair = rules::hair_styles_of(choice_.race, choice_.is_female) > 0};
    std::ranges::copy(hero.attributes, shown.attributes.begin());
    std::ranges::copy(choice_.put_in, shown.put_in.begin());
    shown.heraldries =
        shown.step == SteamStep::Hero ? std::vector{choice_.heraldry} : rules::offered_heraldries({}, 0);
    return shown;
}

void Ui::draw_new_character(VkCommandBuffer commands, VkExtent2D extent) {
    const auto width = static_cast<float>(extent.width);
    const auto height = static_cast<float>(extent.height);
    auto& [steam, collectors, step, figure, backdrop, typed] = *new_character_;
    const ui::CollectorsLayout layout(width, height);
    const auto under_the_hero = steam ? steam->screen.backdrop(width, height)
                                      : ui::Sprite{0, {0.0F, 0.0F, 1.0F, 1.0F}, {0.0F, 0.0F, width, height}};
    backdrop.draw(commands, extent, {&under_the_hero, 1});
    figure.draw(commands, extent,
                steam ? scene::steam_hero(width, height)
                      : scene::collectors_hero(data::player_body_type(choice_.race, choice_.is_female), layout.width,
                                               ui::CollectorsLayout::height));

    const bool answers = windows_.box() == nullptr;
    if (collectors) {
        const auto hero = new_hero();
        const auto shown = shown_new_character(hero);
        const auto lit = answers ? collectors->under(shown, pointer_.x, pointer_.y, width, height) : std::nullopt;
        collectors->add(sprites_, shown, lit, *item_frame_, static_cast<double>(SDL_GetTicksNS()) * 1e-9, width,
                        height);
        return;
    }
    const auto shown = shown_steam_new_character();
    const auto lit =
        answers ? SteamNewCharacter::pressed(shown, pointer_.x, pointer_.y, width, height) : std::nullopt;
    steam->screen.add(sprites_, shown, lit, width, height);
    if (lit) {
        steam->screen.describe(sprites_, *lit, *steam_item_frame_, width, height);
    }
    if (typed) {
        steam->box.add(sprites_, *typed, width, height);
    }
}

void Ui::press_the_new_character(float x, float y, Play& play) {
    auto& collectors = new_character_->collectors;
    if (!collectors) {
        press_the_steam_new_character(x, y, play);
        return;
    }
    const auto width = static_cast<float>(drawn_on_.width);
    const auto height = static_cast<float>(drawn_on_.height);
    const auto hero = new_hero();
    const auto shown = shown_new_character(hero);
    const auto spot = collectors->pressed(shown, x, y, width, height);
    if (!spot) {
        return;
    }
    using Kind = NewCharacterPages::Spot::Kind;
    switch (spot->kind) {
    case Kind::Button: press_a_button_of_the_new_character(spot->number, play); break;
    case Kind::Heraldry:
        choice_.heraldry = static_cast<std::uint8_t>(spot->number);
        go_to_step(Step::Name);
        break;
    case Kind::Previous:
    case Kind::Next: {
        const int step = spot->kind == Kind::Next ? 1 : -1;
        if (spot->number == NewCharacterPages::Race) {
            const auto& figures = NewCharacterPages::figures;
            const auto& [race, is_female] = figures[gone_round(figure_of(figures, choice_), step, figures.size())];
            choose_the_figure(race, is_female);
        } else if (spot->number == NewCharacterPages::Class) {
            constexpr std::size_t classes_offered = 4;
            choice_.first_class =
                static_cast<std::uint8_t>(1 + gone_round(choice_.first_class - 1U, step, classes_offered));
        } else {
            change_the_look(spot->number - NewCharacterPages::Hand, step);
        }
        sounds_.chose(true);
        collectors->throw_sparks(*spot, shown, width, height);
        break;
    }
    case Kind::Page:
        if (spot->on_page.kind == ui::CharacterPage::Spot::Kind::Cross) {
            leave_the_new_character();
        } else {
            raise_for_the_new_hero(spot->on_page);
            collectors->throw_sparks(*spot, shown, width, height);
        }
        break;
    }
}

void Ui::press_a_button_of_the_new_character(std::size_t button, Play& play) {
    const auto step = new_character_->step;
    if (step == Step::Name && !take_the_typed_name()) {
        return;
    }
    switch (static_cast<NewCharacterPages::Button>(button)) {
    case NewCharacterPages::GoBack:
        if (step == Step::Looks) {
            show_the_last_hero();
            break;
        }
        if (step == Step::Points || step == Step::Heraldry) {
            forget_what_was_bought();
        }
        go_to_step(static_cast<Step>(static_cast<int>(step) - 1));
        break;
    case NewCharacterPages::Continue: go_to_step(static_cast<Step>(static_cast<int>(step) + 1)); break;
    case NewCharacterPages::Play: play_the_new_hero(play); break;
    case NewCharacterPages::MakeNew:
        begin_a_new_hero();
        go_to_step(Step::Looks);
        break;
    case NewCharacterPages::Exit: leave_the_new_character(); break;
    }
}

void Ui::go_to_step(Step step) {
    new_character_->step = step;
    if (step == Step::Name) {
        type_the_name();
    } else {
        new_character_->typed.reset();
    }
}

void Ui::raise_for_the_new_hero(const ui::CharacterPage::Spot& raised) {
    const rules::Growth growth(steam_version_, *character_rules_);
    auto hero = new_hero();
    if (raised.kind == ui::CharacterPage::Spot::Kind::Attribute) {
        growth.raise(hero, static_cast<data::Attribute>(raised.number));
        ++choice_.put_in[raised.number];
    } else {
        growth.raise_skill(hero, raised.number);
    }
    choice_.points = hero.points;
    choice_.skills = hero.skills;
    sounds_.raised(true);
}

void Ui::forget_what_was_bought() {
    choice_.points.reset();
    choice_.put_in = {};
    choice_.skills.clear();
}

void Ui::press_the_steam_new_character(float x, float y, Play& play) {
    const auto spot =
        SteamNewCharacter::pressed(shown_steam_new_character(), x, y, static_cast<float>(drawn_on_.width),
                                   static_cast<float>(drawn_on_.height));
    if (!spot) {
        return;
    }
    using Kind = SteamNewCharacter::Spot::Kind;
    const auto number = spot->number;
    switch (spot->kind) {
    case Kind::NewHero: begin_a_new_hero(); break;
    case Kind::Done: type_the_name(); break;
    case Kind::Exit: leave_the_new_character(); break;
    case Kind::Play: play_the_new_hero(play); break;
    case Kind::Class: choice_.first_class = static_cast<std::uint8_t>(number); break;
    case Kind::ArrowDown:
        --choice_.put_in[number];
        ++*choice_.points;
        break;
    case Kind::ArrowUp:
        ++choice_.put_in[number];
        --*choice_.points;
        break;
    case Kind::Heraldry: choice_.heraldry = static_cast<std::uint8_t>(number); break;
    case Kind::Head: {
        const auto& [race, is_female] = SteamNewCharacter::figures[number];
        choose_the_figure(race, is_female);
        break;
    }
    case Kind::Previous: change_the_look(number, -1); break;
    case Kind::Next: change_the_look(number, 1); break;
    }
}

// 1.5C `004d7f10`, steam `004f3db0`.
void Ui::choose_the_figure(std::uint8_t race, bool is_female) {
    if (race != choice_.race || is_female != choice_.is_female) {
        choice_.race = race;
        choice_.is_female = is_female;
        choice_.look = rules::first_look(race, is_female);
        choice_.is_right_handed = false;
    }
}

void Ui::change_the_look(std::size_t row, int step) {
    const auto go_round = [step](std::uint8_t& choice, std::size_t count) { choice = gone_round(choice, step, count); };
    auto& look = choice_.look;
    switch (static_cast<SteamNewCharacter::Look>(row)) {
    case SteamNewCharacter::Hand: choice_.is_right_handed = !choice_.is_right_handed; break;
    case SteamNewCharacter::Skin: go_round(look.skin, data::Look::skins); break;
    case SteamNewCharacter::HairStyle:
        go_round(look.hair_style, rules::hair_styles_of(choice_.race, choice_.is_female));
        break;
    case SteamNewCharacter::HairColour: go_round(look.hair_colour, data::Look::hair_colours); break;
    }
}

void Ui::type_the_name() { new_character_->typed.emplace().name = choice_.name; }

bool Ui::take_the_typed_name() {
    auto& typed = new_character_->typed;
    if (typed->name.empty()) {
        return false;
    }
    choice_.name = std::move(typed->name);
    typed.reset();
    return true;
}

bool Ui::use_a_key_for_the_new_character(const SDL_Event& event) {
    if (!shows_new_character()) {
        return false;
    }
    auto& typed = new_character_->typed;
    if (typed && event.type == SDL_EVENT_TEXT_INPUT) {
        const auto& steam = new_character_->steam;
        typed->type(steam ? steam->box.name_font : new_character_->collectors->status_bar.name_font, event.text.text,
                    max_characters_of_a_name,
                    steam ? ui::SteamNameBox::max_width : NewCharacterPages::max_name_width);
        return true;
    }
    if (event.type != SDL_EVENT_KEY_DOWN) {
        return false;
    }
    if (!typed) {
        const bool leaves = event.key.scancode == SDL_SCANCODE_ESCAPE && !event.key.repeat && !settings_open_;
        if (leaves) {
            leave_the_new_character();
        }
        return leaves;
    }
    // Enter and Escape both end the typing, once there is a name.
    const auto key = name_key_of(event.key);
    if (key && typed->press(*key) && take_the_typed_name() && new_character_->collectors) {
        go_to_step(Step::Result);
    }
    return true;
}

void Ui::play_the_new_hero(Play& play) {
    finished_hero_ = choice_;
    before_a_new_game_();
    play.play_as(choice_);
    windows_.close();
}

// shortcut: the game goes back to its main menu, and without a saved game the play goes on as the character that it
// began with; open the main menu once there is one.
void Ui::leave_the_new_character() {
    new_character_->typed.reset();
    show_the_last_hero();
    choose_a_save(OpenWindows::list_before_a_game);
    if (saves_.empty()) {
        windows_.close();
    }
}
