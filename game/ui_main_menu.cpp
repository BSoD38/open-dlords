#include "ui.h"

#include <imgui.h>

using namespace odl;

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

void Ui::show_main_menu() {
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
