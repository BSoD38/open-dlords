#include "ui.h"

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

std::vector<std::string> Ui::about_heraldry(std::uint32_t heraldry) const {
    using ui::CharacterPage;
    std::vector lines{name_of(strings_, CharacterPage::first_heraldry_string + heraldry)};
    for (std::uint32_t line = 0; line < 3; ++line) {
        const auto text = strings_with_places_.find(CharacterPage::first_heraldry_description + 3 * heraldry + line);
        if (text != strings_with_places_.end() && !text->second.empty()) {
            lines.push_back(text->second);
        }
    }
    return lines;
}

void Ui::load_heraldries(const Game& game) {
    using data::IconTable;
    using ui::SteamHeraldryWindow;
    using ui::Transparency;
    heraldry_page_.reset();
    steam_heraldry_window_.reset();
    const auto skin = skin_of(Role::Conversation);
    if (skin == data::UiSkin::Plain) {
        return;
    }
    std::vector<std::vector<std::string>> about;
    for (std::uint32_t heraldry = 0; heraldry < data::Character::heraldry_count; ++heraldry) {
        about.push_back(about_heraldry(heraldry));
    }
    // Only the program of the Collector's Edition names the icons of its page. A game of Steam without the folder of
    // that version has its own window in any skin.
    const auto& tables = steam_version_ && has_both_versions_ ? game.other_version->tables : game.tables;
    const auto& names = tables.icons.heraldry_icons;
    if (skin == data::UiSkin::Collectors && !names.empty()) {
        std::vector<formats::Image> icons;
        for (const auto& name : names) {
            icons.push_back(ui::read_art(game.read(IconTable::bitmap_of(IconTable::heraldry_icon_folder, name)),
                                         Transparency::GreenKey));
        }
        heraldry_page_ = ui::HeraldryPage{.icons = in_one_texture(icons), .about = std::move(about)};
        return;
    }
    steam_heraldry_window_ =
        SteamHeraldryWindow{.texture = art(game, SteamHeraldryWindow::texture_file, Transparency::Alpha),
                            .icons = art(game, SteamHeraldryWindow::icons_file, Transparency::Alpha),
                            .button = art(game, SteamHeraldryWindow::button_file, Transparency::Alpha),
                            .title_font = atlas_font(game, SteamHeraldryWindow::title_font_number, false),
                            .title = name_of(steam_strings_, SteamHeraldryWindow::title_string),
                            .hint = name_of(steam_strings_, SteamHeraldryWindow::hint_string),
                            .done_word = name_of(steam_strings_, SteamHeraldryWindow::done_string),
                            .about = std::move(about)};
}

void Ui::keep_the_heraldries_in_step(const Play& play) {
    offered_heraldries_ = play.offered_heraldries();
    if (!offered_heraldries_.empty() && std::ranges::count(offered_heraldries_, chosen_heraldry_) == 0) {
        chosen_heraldry_ = offered_heraldries_.front();
    }
}

void Ui::add_heraldries(float width, float height) {
    if (heraldry_page_) {
        const ui::HeraldryPage::State shown{offered_heraldries_};
        const auto lit = heraldry_page_->pressed(shown, pointer_.x, pointer_.y, width, height);
        heraldry_page_->add(sprites_, shown, lit, *item_frame_, width, height);
    } else if (steam_heraldry_window_) {
        const ui::SteamHeraldryWindow::State shown{offered_heraldries_, chosen_heraldry_};
        const auto lit = ui::SteamHeraldryWindow::pressed(shown, pointer_.x, pointer_.y, width, height);
        steam_heraldry_window_->add(sprites_, shown, lit, *steam_item_frame_, width, height);
    }
}

// 1.5C `004e8380`, Steam `00453d80`.
bool Ui::press_the_heraldries(const Pointer& pointer, Play& play) {
    using Kind = ui::SteamHeraldryWindow::Spot::Kind;
    const auto width = static_cast<float>(drawn_on_.width);
    const auto height = static_cast<float>(drawn_on_.height);
    const bool is_a_press = pointer.pressed == Pointer::Button::Left;
    if (heraldry_page_) {
        const auto press = heraldry_page_->pressed({offered_heraldries_}, pointer.x, pointer.y, width, height);
        if (is_a_press && press) {
            take_heraldry(*press, play);
        }
        return true;
    }
    const auto press = is_a_press && steam_heraldry_window_
                           ? ui::SteamHeraldryWindow::pressed({offered_heraldries_, chosen_heraldry_}, pointer.x,
                                                              pointer.y, width, height)
                           : std::nullopt;
    if (!press) {
        return false;
    }
    if (press->kind == Kind::Heraldry) {
        chosen_heraldry_ = press->number;
    } else if (press->kind == Kind::Done) {
        take_heraldry(chosen_heraldry_, play);
    }
    return true;
}

void Ui::take_heraldry(std::uint8_t number, Play& play) {
    play.take_heraldry(number);
    offered_heraldries_.clear();
}

void Ui::show_heraldries(Play& play) {
    const auto& display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y / 4.0F}, ImGuiCond_Always, {0.5F, 0.5F});
    ImGui::Begin("A new heraldry", nullptr,
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize);
    std::optional<std::uint8_t> taken;
    for (const auto number : offered_heraldries_) {
        const auto about = about_heraldry(number);
        if (ImGui::Button(about.front().c_str())) {
            taken = number;
        }
        for (std::size_t line = 1; line < about.size(); ++line) {
            ImGui::SameLine();
            ImGui::TextUnformatted(about[line].c_str());
        }
    }
    ImGui::End();
    if (taken) {
        take_heraldry(*taken, play);
    }
}
