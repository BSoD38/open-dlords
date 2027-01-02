#include "ui.h"

#include <imgui.h>

#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

void Ui::load_main_menu(const Game& game) {
    main_menu_.reset();
    steam_main_menu_.reset();
    const auto skin = skin_of(Role::MainMenu);
    if (skin == data::UiSkin::Plain) {
        return;
    }
    using ui::MainMenu;
    using ui::SteamMainMenu;
    using ui::Transparency;
    const auto white = texture({1, 1, false, std::vector(4, std::byte{255})});
    const std::string version = "open-dlords " ODL_VERSION;
    ui::MainMenuWords words;
    const auto read_words = [&words](std::span<const ui::MainMenuString> strings, const Names& names) {
        for (const auto& [entry, number] : strings) {
            words[entry] = name_of(names, number);
        }
    };
    if (skin == data::UiSkin::Steam) {
        read_words(SteamMainMenu::strings, steam_strings_);
        const auto* saved_games = menu_.steam ? &menu_.steam->menu : nullptr;
        steam_main_menu_ = SteamMainMenu{
            .backdrop = saved_games != nullptr ? saved_games->backdrop
                                               : art(game, SteamMainMenu::backdrop_file, Transparency::Opaque),
            .texture = saved_games != nullptr ? saved_games->button_texture
                                              : art(game, SteamMainMenu::texture_file, Transparency::Alpha),
            .white = white,
            .word_font = atlas_font(game, SteamMainMenu::word_font_number, false),
            .lit_word_font = atlas_font(game, SteamMainMenu::lit_word_font_number, false),
            .version_font = atlas_font(game, SteamMainMenu::version_font_number, false),
            .words = std::move(words),
            .version = version};
        return;
    }
    read_words(MainMenu::strings, strings_);
    // Steam has some of the words under other numbers.
    if (steam_version_) {
        read_words(SteamMainMenu::strings, strings_);
    }
    main_menu_ = MainMenu{.backdrop = art(game, MainMenu::backdrop_file, Transparency::Opaque),
                          .white = white,
                          .animations = {},
                          .word_font = bitmap_font(game, MainMenu::word_font_slot),
                          .version_font = bitmap_font(game, MainMenu::version_font_slot),
                          .words = std::move(words),
                          .version = version};
    for (std::size_t animation = 0; animation < MainMenu::animation_count; ++animation) {
        std::vector<formats::Image> frames;
        for (std::size_t frame = 0; frame < MainMenu::frame_counts[animation]; ++frame) {
            frames.push_back(ui::read_art(game.read(MainMenu::frame_file(animation, frame)), Transparency::Opaque));
        }
        main_menu_->animations[animation] = in_one_texture(frames);
    }
}

void Ui::advance_the_main_menu(float seconds) {
    if (main_menu_) {
        main_menu_state_.advance(seconds);
        for (const auto sound : std::exchange(main_menu_state_.sounds, {})) {
            sounds_.play(sound);
        }
    }
}

// 1.5C `00448400`, steam `0045a210`.
void Ui::wait_for_the_films(float seconds) {
    if (windows_.window() != Role::MainMenu || windows_.box() != nullptr || settings_open_) {
        seconds_without_a_click_ = 0;
    } else if ((seconds_without_a_click_ += seconds) > (steam_version_ ? 60.0F : 52.0F)) {
        seconds_without_a_click_ = 0;
        films_ = {.films = {Film::Credits, Film::Intro, Film::Story}, .escape_ends_all = true};
    }
}

void Ui::add_main_menu(float width, float height) {
    if (main_menu_) {
        main_menu_->add(sprites_, main_menu_state_, width, height);
        return;
    }
    const auto lit = windows_.box() != nullptr
                         ? std::nullopt
                         : ui::SteamMainMenu::pressed(steam_main_menu_state_, pointer_.x, pointer_.y, width, height);
    steam_main_menu_->add(sprites_, steam_main_menu_state_, lit, width, height);
}

void Ui::press_the_main_menu(float x, float y) {
    const auto press = [&](const auto& menu, auto& state) {
        if (const auto entry = menu.pressed(state, x, y, static_cast<float>(drawn_on_.width),
                                            static_cast<float>(drawn_on_.height))) {
            state.choose(*entry);
        }
    };
    main_menu_ ? press(*main_menu_, main_menu_state_) : press(*steam_main_menu_, steam_main_menu_state_);
}

void Ui::follow_the_main_menu() {
    auto& state = main_menu_state_;
    const auto chosen = std::exchange(main_menu_ ? state.chosen : steam_main_menu_state_.chosen, std::nullopt);
    if (!chosen) {
        if (state.stage == ui::MainMenu::State::Stage::Closed && !settings_open_) {
            state = {.unavailable = std::move(state.unavailable)};
        }
        return;
    }
    using enum ui::MainMenuEntry;
    switch (*chosen) {
    case NewGame: create_character(); break;
    case LoadGame: choose_a_save(OpenWindows::list_before_a_game); break;
    case Options: open_options(); break;
    case Tutorial: films_ = {.films = {Film::Tutorial}}; break;
    case Exit: quit(); break;
    default: break;
    }
}

void Ui::open_main_menu() {
    forget_the_game();
    windows_.open(Role::MainMenu);
}

void Ui::begin_the_game(const rules::Choice& choice, Play& play) {
    before_a_new_game_();
    play.begin_a_game(choice);
    forget_the_game();
    if (!steam_version_) {
        open_help();
    }
}

void Ui::forget_the_game() {
    windows_.close();
    windows_.close_text();
    windows_.close_bags();
    menu_.typed.reset();
    held_item_.let_go();
    used_slot_.reset();
    talks_ = stands_in_a_talk_ = talks_by_steam_ = at_a_lock_ = false;
    searched_.reset();
    offered_heraldries_.clear();
    target_portrait_.reset();
    has_new_spell_ = false;
    quest_page_ = 0;
    spellbook_tab_ = spellbook_page_ = 0;
    notices_.clear();
    if (steam_notices_) {
        steam_notices_->clear();
    }
    if (message_bar_) {
        message_bar_->clear();
    }
    if (breath_meter_) {
        constexpr float long_enough_to_leave = 60.0F;
        breath_meter_->advance(long_enough_to_leave, 1.0F, 1.0F, false);
    }
}

void Ui::show_plain_main_menu() {
    const auto& display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y / 2.0F}, ImGuiCond_Always, {0.5F, 0.5F});
    ImGui::Begin("Dungeon Lords", nullptr,
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize);
    constexpr ImVec2 size{200.0F, 0.0F};
    if (ImGui::Button("New Game", size)) {
        create_character();
    }
    if (ImGui::Button("Load Game", size)) {
        choose_a_save(OpenWindows::list_before_a_game);
    }
    if (ImGui::Button("Options", size)) {
        open_options();
    }
    if (ImGui::Button("Exit", size)) {
        quit();
    }
    ImGui::End();
}
