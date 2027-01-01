#include "ui.h"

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
using ui::SteamNewCharacter;

namespace {

constexpr std::size_t max_characters_of_a_name = 32;

} // namespace

void Ui::load_new_character(const Game& game) {
    new_character_.reset();
    if (!in_the_menu() || skin_of(Role::NewCharacter) != data::UiSkin::Steam) {
        return;
    }
    using ui::SteamNameBox;
    using ui::Transparency;
    auto& [screen, box, hero, backdrop, typed] = new_character_.emplace(game, *device_, render_pass_);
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
    // The plain window leaves the roll to `rules::new_character`.
    if (!choice_.attribute_points) {
        choice_.attribute_points = rules::rolled_attribute_points(random_);
    }
}

void Ui::begin_a_new_hero() {
    choice_ = {};
    choice_.look = rules::first_look(choice_.race, choice_.is_female);
    choice_.attribute_points = rules::rolled_attribute_points(random_);
    new_character_->typed.reset();
}

SteamNewCharacter::State Ui::shown_new_character() const {
    using Step = SteamNewCharacter::State::Step;
    // Nothing is rolled for a character whose points are known.
    std::minstd_rand unused;
    const auto hero = rules::new_character(*character_rules_, *item_table_, steam_version_, choice_, unused);
    const auto figure = std::ranges::find_if(SteamNewCharacter::figures, [this](const auto& each) {
        return data::player_body_type(each.race, each.is_female) ==
               data::player_body_type(choice_.race, choice_.is_female);
    });
    const auto& look = choice_.look;
    SteamNewCharacter::State shown{
        .step = new_character_->typed ? Step::Naming : choice_.name.empty() ? Step::Making : Step::Hero,
        .heading = steam_heading(hero, strings_),
        .first_class = choice_.first_class,
        .figure = static_cast<std::size_t>(figure - SteamNewCharacter::figures.begin()),
        .points = hero.attribute_points,
        .heraldry = choice_.heraldry,
        .looks = {choice_.is_right_handed ? 1U : 0U, look.skin, look.hair_style, look.hair_colour},
        .has_hair = rules::hair_styles_of(choice_.race, choice_.is_female) > 0};
    std::ranges::copy(hero.attributes, shown.attributes.begin());
    std::ranges::copy(choice_.put_in, shown.put_in.begin());
    shown.heraldries =
        shown.step == Step::Hero ? std::vector{choice_.heraldry} : rules::offered_heraldries({}, 0);
    return shown;
}

void Ui::draw_new_character(VkCommandBuffer commands, VkExtent2D extent) {
    const auto width = static_cast<float>(extent.width);
    const auto height = static_cast<float>(extent.height);
    auto& [screen, box, hero, backdrop, typed] = *new_character_;
    const auto under_the_hero = screen.backdrop(width, height);
    backdrop.draw(commands, extent, {&under_the_hero, 1});
    hero.draw(commands, extent, scene::steam_hero(width, height));

    const auto shown = shown_new_character();
    const auto lit = windows_.box() == nullptr
                         ? SteamNewCharacter::pressed(shown, pointer_.x, pointer_.y, width, height)
                         : std::nullopt;
    screen.add(sprites_, shown, lit, width, height);
    if (lit) {
        screen.describe(sprites_, *lit, *steam_item_frame_, width, height);
    }
    if (typed) {
        box.add(sprites_, *typed, width, height);
    }
}

void Ui::press_the_new_character(float x, float y, Play& play) {
    const auto spot =
        SteamNewCharacter::pressed(shown_new_character(), x, y, static_cast<float>(drawn_on_.width),
                                   static_cast<float>(drawn_on_.height));
    if (!spot) {
        return;
    }
    using Kind = SteamNewCharacter::Spot::Kind;
    const auto number = spot->number;
    switch (spot->kind) {
    case Kind::NewHero: begin_a_new_hero(); break;
    case Kind::Done: new_character_->typed.emplace(); break;
    case Kind::Exit: leave_the_new_character(); break;
    case Kind::Play:
        before_a_new_game_();
        play.play_as(choice_);
        windows_.close();
        break;
    case Kind::Class: choice_.first_class = static_cast<std::uint8_t>(number); break;
    case Kind::ArrowDown:
        --choice_.put_in[number];
        ++*choice_.attribute_points;
        break;
    case Kind::ArrowUp:
        ++choice_.put_in[number];
        --*choice_.attribute_points;
        break;
    case Kind::Heraldry: choice_.heraldry = static_cast<std::uint8_t>(number); break;
    case Kind::Head:
        if (const auto& [race, is_female] = SteamNewCharacter::figures[number];
            race != choice_.race || is_female != choice_.is_female) {
            choice_.race = race;
            choice_.is_female = is_female;
            choice_.look = rules::first_look(race, is_female);
        }
        break;
    case Kind::Previous: change_the_look(number, -1); break;
    case Kind::Next: change_the_look(number, 1); break;
    }
}

void Ui::change_the_look(std::size_t row, int step) {
    const auto go_round = [step](std::uint8_t& choice, std::size_t count) {
        const auto choices = static_cast<int>(count);
        choice = static_cast<std::uint8_t>((choice + step + choices) % choices);
    };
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

bool Ui::use_a_key_for_the_new_character(const SDL_Event& event) {
    if (!shows_new_character()) {
        return false;
    }
    auto& typed = new_character_->typed;
    if (typed && event.type == SDL_EVENT_TEXT_INPUT) {
        typed->type(new_character_->box.name_font, event.text.text, max_characters_of_a_name,
                    ui::SteamNameBox::max_width);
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
    if (key && typed->press(*key) && !typed->name.empty()) {
        choice_.name = std::move(typed->name);
        typed.reset();
    }
    return true;
}

// shortcut: the game goes back to its main menu, and without a saved game the play goes on as the character that it
// began with; open the main menu once there is one.
void Ui::leave_the_new_character() {
    new_character_->typed.reset();
    choose_a_save(OpenWindows::list_before_a_game);
    if (saves_.empty()) {
        windows_.close();
    }
}
