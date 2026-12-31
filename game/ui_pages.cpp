#include "ui.h"

#include "engine/ui/atlas.h"
#include "engine/ui/item_icons.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

namespace {

using SymbolsToFind = std::array<ui::LockScreen::ToFind, rules::LockAttempt::max_to_find>;

} // namespace

std::optional<Pointer> pointer_after(Pointer pointer, const SDL_Event& event, bool over_a_plain_window) {
    // An event has the place in the units of the window, which a display can have several pixels to.
    const auto move_to = [&pointer](SDL_WindowID id, float x, float y) {
        auto* window = SDL_GetWindowFromID(id);
        const float density = window != nullptr ? std::max(SDL_GetWindowPixelDensity(window), 1.0F) : 1.0F;
        pointer.x = x * density;
        pointer.y = y * density;
    };
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        move_to(event.motion.windowID, event.motion.x, event.motion.y);
        return pointer;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        const bool down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        const bool left = event.button.button == SDL_BUTTON_LEFT;
        if ((!left && event.button.button != SDL_BUTTON_RIGHT) || (down && over_a_plain_window)) {
            return std::nullopt;
        }
        move_to(event.button.windowID, event.button.x, event.button.y);
        const auto button = left ? Pointer::Button::Left : Pointer::Button::Right;
        down ? pointer.press(button) : pointer.release(button);
        return pointer;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        if (over_a_plain_window) {
            return std::nullopt;
        }
        move_to(event.wheel.windowID, event.wheel.mouse_x, event.wheel.mouse_y);
        pointer.wheel = event.wheel.integer_y;
        return pointer;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        pointer.held = false;
        return pointer;
    default:
        return std::nullopt;
    }
}

void Ui::load_pages(const Game& game) {
    const auto by_steam = [this](Role role) {
        return ui_skin_of(role, skins_, steam_version_) == data::UiSkin::Steam;
    };
    windows_.set_steam_parts(by_steam(Role::Inventory), by_steam(Role::Character));
    item_icons_.clear();
    load_lock_screen(game);
    if (lock_screen_ || steam_lock_screen_) {
        load_item_icons(game);
    }
}

void Ui::add_pages(const Play& play, float width, float height) {
    if (shows_lock_screen(play)) {
        add_lock_screen(play, width, height);
    }
}

void Ui::use_pointer(const Pointer& pointer, Play& play) {
    if (shows_lock_screen(play) && drawn_on_.height != 0 && pointer.pressed == Pointer::Button::Left) {
        press_the_lock_screen(pointer.x, pointer.y, play);
    }
}

void Ui::load_lock_screen(const Game& game) {
    lock_screen_.reset();
    steam_lock_screen_.reset();
    if (ui_skin_of(Role::Lock, skins_, steam_version_) == data::UiSkin::Collectors) {
        using ui::LockScreen;
        using ui::Transparency;
        LockScreen screen;
        screen.frame = art(game, LockScreen::frame_file, Transparency::GreenKey);
        screen.button = art(game, LockScreen::button_file, Transparency::GreenKey);
        screen.grey_frame = art(game, LockScreen::grey_frame_file, Transparency::GreenKey);
        screen.gold_frame = art(game, LockScreen::gold_frame_file, Transparency::GreenKey);
        for (std::size_t i = 0; i < screen.countdown.size(); ++i) {
            screen.countdown[i] = art(game, LockScreen::countdown_files[i], Transparency::GreenKey);
        }
        for (std::size_t symbol = 0; symbol < LockScreen::symbol_count; ++symbol) {
            screen.plain_symbols[symbol] = art(game, LockScreen::plain_symbol_file(symbol), Transparency::Opaque);
            screen.coloured_symbols[symbol] =
                art(game, LockScreen::coloured_symbol_file(symbol), Transparency::Opaque);
        }
        screen.white = texture({1, 1, false, std::vector(4, std::byte{255})});
        screen.label_font = bitmap_font(game, LockScreen::label_font_slot);
        screen.value_font = bitmap_font(game, LockScreen::value_font_slot);
        screen.hint_font = bitmap_font(game, LockScreen::hint_font_slot);
        for (std::size_t word = 0; word < LockScreen::word_count; ++word) {
            screen.words[word] = name_of(strings_, LockScreen::word_strings[word]);
        }
        for (std::size_t effect = 0; effect < LockScreen::effect_count; ++effect) {
            screen.effects[effect] =
                name_of(strings_, LockScreen::first_effect_string + static_cast<std::uint32_t>(effect));
        }
        lock_screen_ = std::move(screen);
    }
    if (ui_skin_of(Role::Lock, skins_, steam_version_) == data::UiSkin::Steam) {
        using ui::SteamLockScreen;
        SteamLockScreen screen;
        screen.texture = art(game, SteamLockScreen::texture_file, ui::Transparency::Alpha);
        screen.highlight = art(game, SteamLockScreen::highlight_file, ui::Transparency::Alpha);
        screen.white = texture({1, 1, false, std::vector(4, std::byte{255})});
        screen.title_font = atlas_font(game, SteamLockScreen::title_font_number, false);
        screen.label_font = atlas_font(game, SteamLockScreen::label_font_number, false);
        screen.value_font = atlas_font(game, SteamLockScreen::value_font_number, false);
        screen.caption_font = atlas_font(game, SteamLockScreen::caption_font_number, false);
        screen.countdown_font = atlas_font(game, SteamLockScreen::countdown_font_number, false);
        for (std::size_t word = 0; word < SteamLockScreen::word_count; ++word) {
            screen.words[word] = name_of(strings_, SteamLockScreen::word_strings[word]);
        }
        for (std::size_t effect = 0; effect < ui::LockScreen::effect_count; ++effect) {
            screen.effects[effect] =
                name_of(strings_, ui::LockScreen::first_effect_string + static_cast<std::uint32_t>(effect));
        }
        steam_lock_screen_ = std::move(screen);
    }
}

void Ui::add_lock_screen(const Play& play, float width, float height) {
    SymbolsToFind to_find;
    const auto attempt = shown_attempt(play, to_find);
    if (lock_screen_) {
        lock_screen_->add(sprites_, attempt, width, height);
    } else {
        const auto under_the_mouse = steam_lock_screen_->pressed(attempt, pointer_.x, pointer_.y, width, height);
        steam_lock_screen_->add(sprites_, attempt, under_the_mouse, width, height);
    }
}

void Ui::press_the_lock_screen(float x, float y, Play& play) {
    using Action = ui::LockScreen::Action;
    SymbolsToFind to_find;
    const auto attempt = shown_attempt(play, to_find);
    const auto width = static_cast<float>(drawn_on_.width);
    const auto height = static_cast<float>(drawn_on_.height);
    const auto press = lock_screen_ ? lock_screen_->pressed(attempt, x, y, width, height)
                                    : steam_lock_screen_->pressed(attempt, x, y, width, height);
    if (!press) {
        return;
    }
    switch (press->action) {
    case Action::Start: play.start_lock(); break;
    case Action::Bash: play.bash_lock(); break;
    case Action::Inventory: windows_.open(Role::Inventory, OpenWindows::keys_tab); break;
    case Action::Leave:
    case Action::Close: play.leave_lock(); break;
    case Action::Pick: play.pick_symbol(press->index); break;
    case Action::Choose: {
        // A press on the lockpick that is chosen puts it back.
        const auto& carried = play.character().carried;
        const auto lockpick = std::ranges::find(carried, ui::SteamLockScreen::lockpick_items[press->index],
                                                &data::Character::Carried::item);
        const bool chosen = attempt.chosen_lockpick == press->index || lockpick == carried.end();
        play.choose_for_lock(chosen ? std::nullopt
                                    : std::optional(static_cast<std::size_t>(lockpick - carried.begin())));
        break;
    }
    }
}

void Ui::load_item_icons(const Game& game) {
    using data::IconTable;
    if (steam_version_) {
        using ui::SteamItemIcons;
        std::array<std::uint32_t, SteamItemIcons::page_count> pages{};
        for (std::size_t page = 0; page < pages.size(); ++page) {
            pages[page] = art(game, SteamItemIcons::page_file(page), ui::Transparency::GreenKey).number;
        }
        for (std::size_t icon = 0; icon < SteamItemIcons::icon_count; ++icon) {
            const auto place = SteamItemIcons::place(icon);
            item_icons_.push_back({pages[place.page], place.source});
        }
        return;
    }
    std::vector<formats::Image> icons;
    for (const auto& file : game.tables.icons.item_icons) {
        icons.push_back(ui::read_art(game.install.read(std::string(IconTable::item_icon_folder) + '/' + file),
                                     ui::Transparency::GreenKey));
    }
    if (icons.empty()) {
        return;
    }
    const auto atlas = ui::pack(icons);
    const auto number = texture(atlas.image).number;
    for (const auto& place : atlas.places) {
        item_icons_.push_back({number, place});
    }
}

// 1.5C `0043f3f6`, Steam `0044dc56`. Steam's atlases have no icon of an item that is worn, and Steam shows icon 0
// for a number that it does not have.
std::optional<ui::Region> Ui::lock_screen_icon(std::int32_t item) const {
    if (item <= 0 || static_cast<std::size_t>(item) > item_table_->count() || item_icons_.empty()) {
        return std::nullopt;
    }
    const auto& record = item_table_->item(static_cast<std::size_t>(item));
    const std::size_t icon = !steam_version_ && record.worn_icon != 0 ? record.worn_icon : record.icon;
    const std::size_t unknown = steam_version_ ? 0 : data::IconTable::unknown_item_icon;
    const std::size_t shown = icon < item_icons_.size() ? icon : unknown;
    return shown < item_icons_.size() ? std::optional(item_icons_[shown]) : std::nullopt;
}

ui::LockScreen::Attempt Ui::shown_attempt(const Play& play, std::span<ui::LockScreen::ToFind> to_find) const {
    const auto& lock = *play.lock();
    const auto& attempt = lock.attempt;
    const auto wanted = attempt.to_find();
    std::ranges::transform(wanted, to_find.begin(), [](const rules::LockAttempt::ToFind& symbol) {
        return ui::LockScreen::ToFind{symbol.symbol, symbol.found};
    });
    ui::LockScreen::Attempt shown{.effect = lock.at.effect,
                                  .level = lock.at.level,
                                  .jammed = attempt.jammed(),
                                  .chance = attempt.chance(),
                                  .inspect_chance = attempt.inspect_chance(),
                                  .ring = attempt.ring(),
                                  .to_find = to_find.first(wanted.size()),
                                  .countdown = attempt.countdown(),
                                  .running = attempt.running(),
                                  .automatic = attempt.automatic(),
                                  .position = attempt.position(),
                                  .chosen_item = lock_screen_icon(lock.helper),
                                  .bash_progress = attempt.bash_progress(),
                                  .bash_chance = attempt.bash_chance()};
    const auto& lockpicks = ui::SteamLockScreen::lockpick_items;
    for (std::size_t place = 0; place < lockpicks.size(); ++place) {
        if (play.character().carries(lockpicks[place])) {
            shown.lockpicks[place] = lock_screen_icon(lockpicks[place]);
            if (lock.helper == lockpicks[place]) {
                shown.chosen_lockpick = place;
            }
        }
    }
    return shown;
}
