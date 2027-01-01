#include "ui.h"

#include "engine/formats/io.h"
#include "engine/formats/text.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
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
constexpr std::uint32_t steam_delete_string = 5279;
constexpr std::uint32_t steam_overwrite_string = 5280;
constexpr std::uint32_t steam_leave_string = 5281;
constexpr std::uint32_t saved_string = 3042;
constexpr std::uint32_t not_saved_string = 3043;
constexpr std::uint32_t autosave_string = 3050;
constexpr std::uint32_t quick_save_string = 4059;
constexpr std::uint32_t first_place_string = 1700;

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

std::string_view trimmed(std::string_view text) {
    const auto first = text.find_first_not_of(' ');
    return first == std::string_view::npos ? std::string_view()
                                           : text.substr(first, text.find_last_not_of(' ') - first + 1);
}

std::string time_of(const data::SaveSummary& save, const std::map<std::uint32_t, std::string>& strings) {
    const int minutes = static_cast<int>(save.hour * 60.0F) % (24 * 60);
    const int hour = minutes / 60;
    return formats::filled(name_of(strings, 3044),
                           {std::to_string(save.day), std::to_string(hour % 12 == 0 ? 12 : hour % 12),
                            std::to_string(minutes % 60), name_of(strings, hour < 12 ? 3040 : 3041)});
}

} // namespace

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

// The game takes the texts of a row out of the name of its file, as in "Save %d - %s - %s - Lvl %d": the name, the
// time, and after the second dash the hero.
ui::SteamGameMenu::Row row_of(const data::SaveSummary& save, const std::map<std::uint32_t, std::string>& strings) {
    const auto untagged = name_of(strings, 3045);
    const auto named = save.name.empty() ? untagged : name_of(strings, 3049);
    const auto name = trimmed(std::string_view(named).substr(0, named.find('-')));
    const auto hero = trimmed(std::string_view(untagged).substr(untagged.find('-', untagged.find('-') + 1) + 1));
    const auto& player = save.players.front();
    ui::SteamGameMenu::Row row{.name = {},
                               .time = time_of(save, strings),
                               .hero = formats::filled(hero, {player.name, std::to_string(player.level)})};
    using Kind = data::SaveSlot::Kind;
    switch (save.slot.kind) {
    case Kind::Quick: row.name = ui::PlayerFrame::shown_name(name_of(strings, quick_save_string)); break;
    case Kind::Autosave: row.name = name_of(strings, autosave_string); break;
    case Kind::Numbered: row.name = formats::filled(name, {std::to_string(save.slot.number), save.name}); break;
    }
    return row;
}

ui::SteamGameMenu::Preview preview_of(const data::SaveSummary& save, bool is_new,
                                      const std::map<std::uint32_t, std::string>& strings) {
    ui::SteamGameMenu::Preview preview;
    preview.name = is_new ? formats::filled(name_of(strings, save.name.empty() ? 3047 : 3048),
                                            {std::to_string(save.slot.number), save.name})
                          : row_of(save, strings).name;
    preview.time = time_of(save, strings);
    preview.place = ui::PlayerFrame::shown_name(
        name_of(strings, first_place_string + static_cast<std::uint32_t>(save.segment)));
    for (const auto& player : save.players) {
        preview.party.push_back(
            formats::filled(name_of(strings, 3046), {player.name, std::to_string(player.level)}));
    }
    return preview;
}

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
        windows_.go_back();
    }
    menu_ = {};
    using ui::NameBox;
    using ui::Transparency;
    const auto skin = skin_of(Role::SavedGames);
    if (skin == data::UiSkin::Collectors) {
        using ui::GameMenu;
        GameMenu menu;
        for (std::size_t i = 0; i < GameMenu::button_count; ++i) {
            menu.buttons[i] = art(game, GameMenu::button_files[i], Transparency::GreenKey);
            menu.words[i] = name_of(strings_, GameMenu::word_strings[i]);
        }
        menu.white = texture({1, 1, false, std::vector(4, std::byte{255})});
        menu.word_font = bitmap_font(game, GameMenu::word_font_slot);
        menu.text_font = bitmap_font(game, ui::SaveSlots::font_slot);
        menu_.collectors = Menu::Collectors{.menu = std::move(menu),
                                            .box = {.box = art(game, NameBox::box_file, Transparency::GreenKey),
                                                    .font = bitmap_font(game, NameBox::font_slot),
                                                    .title = name_of(strings_, NameBox::title_string)}};
    }
    if (skin == data::UiSkin::Steam) {
        using ui::SteamGameMenu;
        using ui::SteamNameBox;
        SteamGameMenu menu;
        menu.texture = art(game, SteamGameMenu::texture_file, Transparency::Alpha);
        menu.button_texture = art(game, SteamGameMenu::button_file, Transparency::Alpha);
        menu.backdrop = art(game, SteamGameMenu::backdrop_file, Transparency::Opaque);
        menu.title_font = atlas_font(game, SteamGameMenu::title_font_number, false);
        menu.name_font = atlas_font(game, SteamGameMenu::name_font_number, true);
        menu.text_font = atlas_font(game, SteamGameMenu::text_font_number, true);
        menu.party_font = atlas_font(game, SteamGameMenu::party_font_number, true);
        menu.word_font = atlas_font(game, SteamGameMenu::word_font_number, false);
        menu.lit_word_font = atlas_font(game, SteamGameMenu::lit_word_font_number, false);
        const auto word_of = [this](std::uint32_t string) { return name_of(strings_, string); };
        std::ranges::transform(SteamGameMenu::title_strings, menu.titles.begin(), word_of);
        std::ranges::transform(SteamGameMenu::hint_strings, menu.hints.begin(), word_of);
        std::ranges::transform(SteamGameMenu::word_strings, menu.words.begin(), word_of);
        menu_.steam = Menu::Steam{.menu = std::move(menu),
                                  .box = {.texture = art(game, SteamNameBox::texture_file, Transparency::Alpha),
                                          .frame = art(game, SteamNameBox::frame_file, Transparency::Alpha),
                                          .white = texture({1, 1, false, std::vector(4, std::byte{255})}),
                                          .title_font = atlas_font(game, SteamNameBox::title_font_number, false),
                                          .name_font = atlas_font(game, SteamNameBox::name_font_number, true),
                                          .title = word_of(NameBox::title_string)}};
    }
    if (ui_skin_of(Role::SavedGames, skins_, steam_version_, has_both_versions_, load_screen_parts) ==
        data::UiSkin::Collectors) {
        read_load_screen(game);
    }
}

void Ui::read_load_screen(const Game& game) {
    using ui::LoadScreen;
    using ui::Transparency;
    LoadScreen screen;
    screen.backdrop = art(game, LoadScreen::backdrop_file, Transparency::Opaque);
    screen.white = texture({1, 1, false, std::vector(4, std::byte{255})});
    screen.title_font = bitmap_font(game, LoadScreen::title_font_slot);
    screen.label_font = bitmap_font(game, LoadScreen::label_font_slot);
    screen.word_font = bitmap_font(game, LoadScreen::word_font_slot);
    screen.text_font = bitmap_font(game, ui::SaveSlots::font_slot);
    for (std::size_t i = 0; i < LoadScreen::button_count; ++i) {
        screen.buttons[i] = art(game, LoadScreen::button_files[i], Transparency::GreenKey);
        screen.words[i] = name_of(strings_, LoadScreen::word_strings[i]);
    }
    std::ranges::transform(LoadScreen::line_strings, screen.lines.begin(),
                           [this](std::uint32_t string) { return name_of(strings_, string); });
    menu_.load_screen = Menu::LoadScreen{.screen = std::move(screen)};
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
    windows_.open(Role::NewCharacter);
    if (!new_character_) {
        load_new_character(*game_);
    }
    if (new_character_) {
        begin_a_new_hero();
        show_the_last_hero();
    } else {
        choice_ = {};
    }
}

void Ui::choose_a_save(std::size_t page) {
    read_saves();
    windows_.open(Role::SavedGames, page);
    if (menu_.load_screen) {
        menu_.load_screen->state = {.page_count = ui::LoadScreen::pages_of(saves_.size())};
        list_the_page();
    }
    if (menu_.steam) {
        menu_.steam->state = {.in_play = false};
        list_rows();
        if (!saves_.empty()) {
            menu_.steam->state.chosen = 0;
        }
    }
}

void Ui::open_menu(Play& play) {
    play.end_talk();
    play.end_search();
    windows_.close_text();
    windows_.escape();
    menu_.screenshot = take_screenshot(play);
    read_saves();
    windows_.open(Role::SavedGames, OpenWindows::menu_in_play);
    if (menu_.collectors) {
        list_slots(play.character().id);
    }
    if (menu_.steam) {
        const auto& character = play.character();
        const auto* level = play.level();
        menu_.steam->next = {.slot = {character.id},
                             .name = {},
                             .saved_at = {},
                             .day = play.day(),
                             .hour = play.hour(),
                             .segment = level != nullptr && level->place ? level->place->segment : 0,
                             .players = {{character.name, character.level}}};
        menu_.steam->state = {};
        list_rows();
    }
}

void Ui::list_rows() {
    auto& [menu, box, state, next, previewed, picture] = *menu_.steam;
    state.rows.clear();
    std::ranges::transform(saves_, std::back_inserter(state.rows),
                           [this](const data::SaveSummary& save) { return row_of(save, strings_with_places_); });
    state.scroll(0);
    state.preview.reset();
    next.slot = data::next_slot(saves_folder_, next.slot.character_id);
}

void Ui::show_preview() {
    if (shows_load_screen()) {
        return;
    }
    auto& [menu, box, state, next, previewed, picture] = *menu_.steam;
    const auto row = ui::SteamGameMenu::previewed(state, lit_in_the_menu());
    if (!row && !state.in_play) {
        state.preview.reset();
        return;
    }
    const auto& save = row ? saves_[*row] : next;
    if (state.preview && previewed == save.slot) {
        return;
    }
    previewed = save.slot;
    state.preview = preview_of(save, !row, strings_with_places_);
    if (const auto screenshot = row ? data::screenshot_of(saves_folder_, save.slot) : menu_.screenshot) {
        show_image(picture, *screenshot);
        state.preview->picture = picture;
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
    const bool is_autosave = slot.kind == data::SaveSlot::Kind::Autosave;
    std::optional<data::Save> save;
    try {
        save = play.save();
    } catch (const std::exception& refusal) {
        report_save_(refusal.what());
        if (!is_autosave) {
            ask({.text = refusal.what()});
        }
        return false;
    }
    save->name = std::move(name);
    slot.character_id = play.character().id;
    const bool saved = attempt([&] { data::write_save(saves_folder_, slot, std::move(*save), screenshot); });
    if (!saved && !is_autosave) {
        tell_not_saved(data::save_file(saves_folder_, slot));
    }
    if (steam_version_) {
        using Kind = ui::SteamNotices::Kind;
        tell(saved ? Kind::Everyday : Kind::Failure, name_of(strings_, saved ? saved_string : not_saved_string));
    }
    return saved;
}

// Steam `0050b690`.
bool Ui::autosave(Play& play) {
    return !steam_version_ || play.player().dead() ||
           save(play, {.character_id = {}, .kind = data::SaveSlot::Kind::Autosave},
                name_of(strings_, autosave_string), take_screenshot(play));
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
        state.slots[slot.number] = in_a_slot(save, pictures[slot.number]);
    }
}

ui::SaveSlots::SavedGame Ui::in_a_slot(const data::SaveSummary& save, ui::Texture& picture) {
    const auto time = local_time(save.saved_at);
    ui::SaveSlots::SavedGame shown{.name = save.name, .date = time ? date_of(*time, strings_with_places_) : "?"};
    if (const auto screenshot = data::screenshot_of(saves_folder_, save.slot)) {
        show_image(picture, *screenshot);
        shown.picture = picture;
    }
    return shown;
}

void Ui::list_the_page() {
    constexpr std::uint32_t name_and_level = 5094;
    auto& [screen, state, pictures] = *menu_.load_screen;
    state.games = {};
    const auto first = state.page * ui::SaveSlots::count;
    for (std::size_t slot = 0; slot < ui::SaveSlots::count && first + slot < saves_.size(); ++slot) {
        const auto& save = saves_[first + slot];
        auto& shown = state.games.slots[slot].emplace(in_a_slot(save, pictures[slot]));
        if (steam_version_) {
            shown.name = row_of(save, strings_with_places_).name;
        } else if (save.slot.kind == data::SaveSlot::Kind::Quick) {
            shown.name = name_of(strings_, quick_save_string);
        }
        const auto& hero = save.players.front();
        shown.hero = formats::filled(name_of(strings_with_places_, name_and_level),
                                     {hero.name, std::to_string(hero.level)});
    }
}

// 1.5C `0052c860`.
void Ui::use_the_load_screen(const Pointer& pointer) {
    auto& state = menu_.load_screen->state;
    if (state.turn(-pointer.wheel)) {
        list_the_page();
    }
    const auto press = pointer.pressed == Pointer::Button::Left
                           ? ui::LoadScreen::pressed(pointer.x, pointer.y, static_cast<float>(drawn_on_.width),
                                                     static_cast<float>(drawn_on_.height))
                           : std::nullopt;
    if (!press) {
        return;
    }
    sounds_.play(ui::LoadScreen::click_sound);
    using On = ui::LoadScreen::Press::On;
    auto& [slots, chosen] = state.games;
    if (press->on == On::MainMenu) {
        // Back to the game when the key for the quick save has opened the screen over it.
        windows_.go_back();
    } else if (press->on == On::Slot && press->slot != chosen) {
        chosen = press->slot;
    } else if (slots[chosen]) {
        chosen_save_ = data::save_file(saves_folder_, saves_[state.page * ui::SaveSlots::count + chosen].slot);
    }
}

std::optional<ui::SteamGameMenu::Press> Ui::lit_in_the_menu() const {
    return windows_.box() != nullptr
               ? std::nullopt
               : ui::SteamGameMenu::pressed(menu_.steam->state, pointer_.x, pointer_.y,
                                            static_cast<float>(drawn_on_.width), static_cast<float>(drawn_on_.height));
}

void Ui::add_menu(float width, float height) {
    if (shows_load_screen()) {
        menu_.load_screen->screen.add(sprites_, menu_.load_screen->state, width, height);
        return;
    }
    if (menu_.steam) {
        const auto& steam = *menu_.steam;
        if (menu_.typed) {
            steam.box.add(sprites_, *menu_.typed, width, height);
            return;
        }
        if (!steam.state.in_play) {
            // The backdrop is 4:3.
            sprites_.push_back({.texture = steam.box.white.number,
                                .source = {0.0F, 0.0F, 1.0F, 1.0F},
                                .target = {0.0F, 0.0F, width, height},
                                .colour = {0.0F, 0.0F, 0.0F, 1.0F}});
        }
        steam.menu.add(sprites_, steam.state, lit_in_the_menu(), width, height);
        return;
    }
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

void Ui::ask_to_quit(Play& play) {
    ask_in_the_menu(name_of(strings_with_places_, steam_version_ ? steam_quit_string : quit_string),
                    [this, &play] {
                        const bool saved = autosave(play);
                        open_main_menu();
                        if (!saved) {
                            tell_not_saved(data::save_file(
                                saves_folder_, {play.character().id, data::SaveSlot::Kind::Autosave}));
                        }
                    });
}

std::string Ui::about_the_chosen(std::uint32_t string) const {
    const auto& state = menu_.steam->state;
    return formats::filled(name_of(strings_with_places_, string), {"\"", state.rows[*state.chosen].name, "\""});
}

// The new file is written first, and the old one goes once that is done.
void Ui::save_in_a_new_file(Play& play) {
    const auto& [menu, box, state, next, previewed, picture] = *menu_.steam;
    const auto replaced = state.chosen ? std::optional(saves_[*state.chosen].slot) : std::nullopt;
    if (save(play, data::next_slot(saves_folder_, play.character().id), next.name, menu_.screenshot) && replaced) {
        attempt([&] { data::delete_save(saves_folder_, *replaced); });
    }
    windows_.close();
}

void Ui::delete_the_chosen_save() {
    auto& state = menu_.steam->state;
    attempt([&] { data::delete_save(saves_folder_, saves_[*state.chosen].slot); });
    state.chosen.reset();
    read_saves();
    list_rows();
}

// Steam `0050b8a0`.
void Ui::use_the_steam_menu(const Pointer& pointer, Play& play) {
    auto& state = menu_.steam->state;
    const auto width = static_cast<float>(drawn_on_.width);
    const auto height = static_cast<float>(drawn_on_.height);
    if (state.held_thumb) {
        pointer.held ? state.hold_thumb(pointer.y, height) : state.held_thumb.reset();
        return;
    }
    state.scroll(-pointer.wheel);
    const auto press = ui::SteamGameMenu::pressed(state, pointer.x, pointer.y, width, height);
    if (!press || !pointer.pressed) {
        return;
    }
    using On = ui::SteamGameMenu::Press::On;
    if (pointer.pressed == Pointer::Button::Right) {
        if (press->on == On::Row) {
            state.chosen = press->row;
            ask_in_the_menu(about_the_chosen(steam_delete_string), [this] { delete_the_chosen_save(); });
        }
        return;
    }
    switch (press->on) {
    case On::Row:
        if (state.chosen != press->row) {
            state.chosen = press->row;
        } else if (state.in_play) {
            state.chosen.reset();
        } else {
            chosen_save_ = data::save_file(saves_folder_, saves_[press->row].slot);
        }
        break;
    case On::Save:
        if (state.chosen) {
            ask_in_the_menu(about_the_chosen(steam_overwrite_string), [this, &play] { save_in_a_new_file(play); });
        } else {
            save_in_a_new_file(play);
        }
        break;
    case On::Load:
        ask_in_the_menu(name_of(strings_with_places_, steam_leave_string), [this] {
            forget_the_game();
            choose_a_save(OpenWindows::list_before_a_game);
        });
        break;
    // MAIN MENU, which goes back to the game when the key for the quick save has opened the screen over it.
    case On::Close: windows_.go_back(); break;
    case On::Quit: ask_to_quit(play); break;
    case On::Tag: menu_.typed = ui::TypedName{.name = menu_.steam->next.name}; break;
    case On::Up: state.scroll(-1); break;
    case On::Down: state.scroll(1); break;
    case On::Thumb: state.hold_thumb(pointer.y, height); break;
    }
}

void Ui::use_the_menu(const Pointer& pointer, Play& play) {
    if (shows_load_screen()) {
        use_the_load_screen(pointer);
        return;
    }
    if (menu_.steam && !menu_.typed) {
        use_the_steam_menu(pointer, play);
        return;
    }
    if (menu_.typed || pointer.pressed != Pointer::Button::Left) {
        return;
    }
    auto& state = menu_.collectors->state;
    const auto press = ui::GameMenu::pressed(pointer.x, pointer.y, static_cast<float>(drawn_on_.width),
                                             static_cast<float>(drawn_on_.height));
    if (!press) {
        return;
    }
    using On = ui::GameMenu::Press::On;
    switch (press->on) {
    case On::Slot: state.chosen = press->slot; break;
    case On::Resume: windows_.close(); break;
    case On::Quit: ask_to_quit(play); break;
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
        const auto key = event.type == SDL_EVENT_KEY_DOWN ? event.key.scancode : SDL_SCANCODE_UNKNOWN;
        if (!menu_.steam || !shows_menu() || (key != SDL_SCANCODE_UP && key != SDL_SCANCODE_DOWN)) {
            return false;
        }
        menu_.steam->state.scroll(key == SDL_SCANCODE_UP ? -1 : 1);
        return true;
    }
    if (event.type == SDL_EVENT_TEXT_INPUT) {
        menu_.steam ? menu_.steam->box.type(*menu_.typed, event.text.text)
                    : menu_.collectors->box.type(*menu_.typed, event.text.text);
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

// 1.5C `004e92c0`, steam `0050b8a0`.
void Ui::close_the_name_box(ui::TypedName::Answer answer, Play& play) {
    auto name = std::exchange(menu_.typed, std::nullopt)->name;
    if (menu_.steam) {
        // Escape keeps the tag too.
        if (ui::SteamNameBox::takes(name)) {
            menu_.steam->next.name = std::move(name);
            menu_.steam->state.preview.reset();
        } else {
            sounds_.refused_a_tag();
        }
        return;
    }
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
        if (ImGui::Button("Main menu")) {
            ask_to_quit(play);
        }
        ImGui::Separator();
    }
    if (saves_.empty()) {
        ImGui::TextDisabled("No character has a saved game yet.");
    }
    if (!open) {
        windows_.go_back();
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
