#include "ui.h"

#include "engine/formats/io.h"
#include "engine/formats/text.h"

#include <imgui.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

namespace {

using Answer = OpenWindows::Answer;

constexpr std::uint32_t first_month_string = 1000;
constexpr std::uint32_t overwrite_string = 3008;
// What is asked before the game ends, in the Collector's Edition and in Steam. The Collector's Edition has the text
// and never asks.
constexpr std::uint32_t quit_string = 3017;
constexpr std::uint32_t steam_quit_string = 5282;

std::optional<SDL_DateTime> local_time(std::chrono::sys_seconds at) {
    SDL_DateTime time;
    return SDL_TimeToDateTime(SDL_SECONDS_TO_NS(at.time_since_epoch().count()), &time, true) ? std::optional(time)
                                                                                             : std::nullopt;
}

std::string label_of(const data::SaveSummary& save) {
    std::array<char, 32> saved_at{"?"};
    if (const auto time = local_time(save.saved_at)) {
        std::snprintf(saved_at.data(), saved_at.size(), "%04d-%02d-%02d %02d:%02d", time->year, time->month, time->day,
                      time->hour, time->minute);
    }
    const auto& player = save.players.front();
    return (save.name.empty() ? "" : save.name + ": ") + player.name + ", level " + std::to_string(player.level) +
           ", saved " + saved_at.data();
}

std::optional<ui::TypedName::Key> name_key_of(const SDL_KeyboardEvent& key) {
    using Key = ui::TypedName::Key;
    switch (key.scancode) {
    case SDL_SCANCODE_BACKSPACE: return Key::Backspace;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: return Key::Enter;
    case SDL_SCANCODE_ESCAPE: return Key::Escape;
    case SDL_SCANCODE_CLEAR: return Key::Clear;
    case SDL_SCANCODE_KP_5: return (key.mod & SDL_KMOD_NUM) == 0 ? std::optional(Key::Clear) : std::nullopt;
    default: return std::nullopt;
    }
}

} // namespace

std::string date_of(const SDL_DateTime& time, const std::map<std::uint32_t, std::string>& strings) {
    const auto month = name_of(strings, first_month_string + static_cast<std::uint32_t>(time.month) - 1);
    const auto day = std::to_string(time.day);
    const auto year = std::to_string(time.year);
    const auto minute = std::to_string(time.minute);
    if (time.hour == 0) {
        return formats::filled(name_of(strings, 3004), {month, day, year, minute});
    }
    const std::uint32_t string = time.hour == 12 ? 3005 : time.hour < 12 ? 3007 : 3006;
    const auto hour = std::to_string(time.hour > 12 ? time.hour - 12 : time.hour);
    return formats::filled(name_of(strings, string), {month, day, year, hour, minute});
}

void Ui::load_menu(const Game& game) {
    if (windows_.window() == Role::SavedGames) {
        windows_.close();
    }
    menu_ = {};
    if (ui_skin_of(Role::SavedGames, skins_, steam_version_) == data::UiSkin::Collectors) {
        using ui::GameMenu;
        using ui::NameBox;
        using ui::Transparency;
        GameMenu menu;
        for (std::size_t i = 0; i < GameMenu::button_count; ++i) {
            menu.buttons[i] = art(game, GameMenu::button_files[i], Transparency::GreenKey);
            menu.words[i] = name_of(strings_, GameMenu::word_strings[i]);
        }
        menu.white = texture({1, 1, false, std::vector(4, std::byte{255})});
        menu.word_font = bitmap_font(game, GameMenu::word_font_slot);
        menu.text_font = bitmap_font(game, GameMenu::text_font_slot);
        menu_.collectors = Menu::Collectors{.menu = std::move(menu),
                                            .box = {.box = art(game, NameBox::box_file, Transparency::GreenKey),
                                                    .font = bitmap_font(game, NameBox::font_slot),
                                                    .title = name_of(strings_, NameBox::title_string)}};
    }
}

bool Ui::attempt(const std::function<void()>& work) const {
    try {
        work();
        return true;
    } catch (const std::exception& error) {
        report_save_(error.what());
        return false;
    }
}

void Ui::read_saves() {
    saves_.clear();
    attempt([&] { saves_ = data::saves_in(saves_folder_, report_save_); });
}

void Ui::create_character() {
    read_saves();
    windows_.open(Role::NewCharacter);
}

void Ui::choose_a_save() {
    read_saves();
    windows_.open(Role::SavedGames, OpenWindows::list_to_load);
}

void Ui::open_menu(Play& play) {
    play.end_talk();
    play.end_search();
    windows_.escape();
    menu_.screenshot = take_screenshot(play);
    read_saves();
    windows_.open(Role::SavedGames, OpenWindows::menu_in_play);
    if (menu_.collectors) {
        list_slots(play.character().id);
    }
}

std::optional<formats::Image> Ui::take_screenshot(Play& play) {
    std::optional<formats::Image> screenshot;
    attempt([&] {
        const auto drawn = screenshots_.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { play.draw(commands, extent); }, play.clear_colour());
        // As it comes back from its file, without an alpha.
        screenshot = formats::read_bmp(formats::encode_bmp(drawn));
    });
    return screenshot;
}

bool Ui::save(Play& play, data::SaveSlot slot, std::string name, const std::optional<formats::Image>& screenshot) {
    std::optional<data::Save> save;
    try {
        save = play.save();
    } catch (const std::exception& refusal) {
        report_save_(refusal.what());
        ask({.text = refusal.what()});
        return false;
    }
    save->name = std::move(name);
    slot.character_id = play.character().id;
    if (!attempt([&] { data::write_save(saves_folder_, slot, std::move(*save), screenshot); })) {
        tell_not_saved(data::save_file(saves_folder_, slot));
        return false;
    }
    return true;
}

void Ui::list_slots(std::string_view character_id) {
    auto& [menu, box, state, pictures] = *menu_.collectors;
    state.slots = {};
    for (const auto& save : saves_) {
        const auto& slot = save.slot;
        if (slot.character_id != character_id || slot.kind != data::SaveSlot::Kind::Numbered ||
            slot.number >= ui::GameMenu::slot_count) {
            continue;
        }
        const auto time = local_time(save.saved_at);
        auto& shown = state.slots[slot.number].emplace();
        shown.name = save.name;
        shown.date = time ? date_of(*time, strings_with_places_) : "?";
        if (const auto screenshot = data::screenshot_of(saves_folder_, slot)) {
            show_image(pictures[slot.number], *screenshot);
            shown.picture = pictures[slot.number];
        }
    }
}

void Ui::add_menu(float width, float height) {
    const auto& [menu, box, state, pictures] = *menu_.collectors;
    if (menu_.typed) {
        box.add(sprites_, *menu_.typed, width, height);
    } else {
        menu.add(sprites_, state, width, height);
    }
}

void Ui::ask_in_the_menu(std::string text, std::function<void()> does) {
    ask({.text = std::move(text), .asks = true}, [this, does = std::move(does)](Answer answer) {
        // A change of the skins closes the menu under the box.
        if (answer == Answer::Yes && windows_.window() == Role::SavedGames) {
            does();
        }
    });
}

// shortcut: the game goes back to its main menu; open that once there is one.
void Ui::ask_to_quit() {
    ask_in_the_menu(name_of(strings_with_places_, steam_version_ ? steam_quit_string : quit_string),
                    [this] { quits_ = true; });
}

void Ui::use_the_menu(const Pointer& pointer, const Play& play) {
    if (menu_.typed || pointer.pressed != Pointer::Button::Left) {
        return;
    }
    auto& state = menu_.collectors->state;
    const auto press = menu_.collectors->menu.pressed(pointer.x, pointer.y, static_cast<float>(drawn_on_.width),
                                                      static_cast<float>(drawn_on_.height));
    if (!press) {
        return;
    }
    using On = ui::GameMenu::Press::On;
    switch (press->on) {
    case On::Slot: state.chosen = press->slot; break;
    case On::Resume: windows_.close(); break;
    case On::Quit: ask_to_quit(); break;
    case On::Save: {
        const auto type_a_name = [this] {
            const auto& [slots, chosen] = menu_.collectors->state;
            menu_.typed = ui::TypedName{.name = slots[chosen] ? slots[chosen]->name : std::string()};
        };
        // A slot whose file cannot be read looks empty.
        if (data::has_save(saves_folder_, chosen_slot(play))) {
            ask_in_the_menu(name_of(strings_with_places_, overwrite_string), type_a_name);
        } else {
            type_a_name();
        }
        break;
    }
    }
}

data::SaveSlot Ui::chosen_slot(const Play& play) const {
    return {play.character().id, data::SaveSlot::Kind::Numbered,
            static_cast<std::uint32_t>(menu_.collectors->state.chosen)};
}

bool Ui::use_a_menu_key(const SDL_Event& event, Play& play) {
    if (!menu_.typed) {
        return false;
    }
    if (event.type == SDL_EVENT_TEXT_INPUT) {
        menu_.collectors->box.type(*menu_.typed, event.text.text);
        return true;
    }
    if (event.type != SDL_EVENT_KEY_DOWN) {
        return false;
    }
    const auto key = name_key_of(event.key);
    if (const auto answer = key ? menu_.typed->press(*key) : std::nullopt) {
        close_the_name_box(*answer, play);
    }
    return true;
}

// 1.5C `004e92c0`.
void Ui::close_the_name_box(ui::TypedName::Answer answer, Play& play) {
    auto name = std::exchange(menu_.typed, std::nullopt)->name;
    if (answer == ui::TypedName::Answer::Done) {
        const auto& [slots, chosen] = menu_.collectors->state;
        if (name.empty() && slots[chosen]) {
            name = slots[chosen]->name;
        }
        save(play, chosen_slot(play), std::move(name), menu_.screenshot);
    }
    windows_.close();
}

void Ui::show_saves(Play& play) {
    const auto& display = ImGui::GetIO().DisplaySize;
    bool open = true;
    ImGui::SetNextWindowPos({display.x / 2.0F, display.y / 2.0F}, ImGuiCond_Always, {0.5F, 0.5F});
    ImGui::Begin("Saved games", &open,
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize);
    if (windows_.page() == OpenWindows::menu_in_play) {
        if (ImGui::Button("Go on")) {
            open = false;
        }
        ImGui::SameLine();
        if (ImGui::Button("Quick save")) {
            open = false;
            save(play, {}, {}, menu_.screenshot);
        }
        ImGui::SameLine();
        if (ImGui::Button("Quit")) {
            ask_to_quit();
        }
        ImGui::Separator();
    }
    if (saves_.empty()) {
        ImGui::TextDisabled("No character has a saved game yet.");
    }
    if (!open) {
        windows_.close();
    }
    list_saves();
    ImGui::End();
}

void Ui::list_saves() {
    for (const auto& save : saves_) {
        ImGui::PushID(&save);
        if (ImGui::Button(label_of(save).c_str())) {
            sounds_.chose_a_save();
            chosen_save_ = data::save_file(saves_folder_, save.slot);
        }
        ImGui::PopID();
    }
}
