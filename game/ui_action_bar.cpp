#include "ui.h"

#include "engine/rules/casting.h"
#include "engine/rules/inventory.h"
#include "engine/rules/quick_slots.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

using namespace odl;

namespace {

using On = ui::SteamActionBar::Press::On;

constexpr float used_seconds = 0.1F;

struct WindowOfAButton {
    data::UiRole role;
    std::size_t page = 0;
};
// shortcut: the buttons after these, of the map and the menu, do nothing; add their windows once they are built.
constexpr std::array windows_of_the_buttons{
    WindowOfAButton{data::UiRole::Character, OpenWindows::equipment}, WindowOfAButton{data::UiRole::Spells},
    WindowOfAButton{data::UiRole::Character, OpenWindows::classes_and_skills}, WindowOfAButton{data::UiRole::Quests}};

} // namespace

void Ui::load_action_bar(const Game& game) {
    using ui::SteamActionBar;
    using ui::Transparency;
    steam_action_bar_ = SteamActionBar{.bar = art(game, SteamActionBar::bar_file, Transparency::Alpha),
                                       .buttons = art(game, SteamActionBar::buttons_file, Transparency::Alpha),
                                       .highlight = art(game, SteamActionBar::highlight_file, Transparency::Alpha),
                                       .shade = art(game, SteamActionBar::shade_file, Transparency::GreenKey),
                                       .font = atlas_font(game, SteamActionBar::font_number, false),
                                       .red_font = atlas_font(game, SteamActionBar::red_font_number, false),
                                       .window_keys = {"C", "B", "V", "L", "M", "*"}};
}

ui::SteamActionBar::State Ui::shown_action_bar(const Play& play) const {
    const auto& character = play.character();
    const auto now = play.simulation().state_of_the_caster();
    const auto spells = play.spells();
    const float left_of_the_last_cast = play.player().casting().steady_for() / rules::steady_after_a_launch;
    const auto* weapon = rules::carried_in_hand(character, *item_table_);
    ui::SteamActionBar::State shown{.weapon = weapon != nullptr ? item_icon(weapon->item) : std::nullopt,
                                    .used = used_slot_ ? std::optional(used_slot_->slot) : std::nullopt,
                                    .seconds = static_cast<float>(static_cast<double>(SDL_GetTicksNS()) * 1e-9)};
    for (std::size_t slot = 0; slot < shown.slots.size(); ++slot) {
        const auto item = rules::item_on_quick_slot(character, slot, *item_table_, steam_version_);
        if (item == 0) {
            continue;
        }
        const auto state = rules::state_of_quick_slot(character, slot, *item_table_, spells, now);
        shown.slots[slot] = {
            .icon = item_icon(item),
            .count = rules::count_on_quick_slot(character, slot, *item_table_, *spells_, steam_version_),
            .wait = std::max(state.wait, left_of_the_last_cast),
            .is_usable = state.is_usable,
            .has_red_key = state.is_out_of_place};
    }
    const std::array has_news{character.attribute_points > 0, has_new_spell_, character.points > 0, false};
    for (std::size_t button = 0; button < windows_of_the_buttons.size(); ++button) {
        const auto& [role, page] = windows_of_the_buttons[button];
        const bool is_open = windows_.window() == role && (windows_.page() == page || plain(role));
        shown.windows[button] = {.is_open = is_open, .has_news = has_news[button]};
    }
    for (std::size_t bag = 0; bag < shown.open_bags.size(); ++bag) {
        shown.open_bags[bag] =
            steam_bags_ ? std::ranges::count(windows_.bags(), bag) != 0 : windows_.window() == Role::Inventory;
    }
    return shown;
}

void Ui::add_action_bar(const Play& play, float width, float height) {
    const auto shown = shown_action_bar(play);
    const auto lit = action_bar_answers()
                         ? ui::SteamActionBar::pressed(shown, pointer_.x, pointer_.y, width, height)
                         : std::nullopt;
    steam_action_bar_->add(sprites_, shown, lit, width, height);
}

void Ui::describe_action_bar(const Play& play, float width, float height) {
    if (!action_bar_answers()) {
        return;
    }
    const auto lit =
        ui::SteamActionBar::pressed(shown_action_bar(play), pointer_.x, pointer_.y, width, height);
    const auto& character = play.character();
    if (lit && lit->on == On::Weapon) {
        add_description(character, *rules::carried_in_hand(character, *item_table_), 308.0F, -966.0F, width, height);
    } else if (lit && lit->on == On::Slot) {
        const auto place = rules::place_of_quick_slot(character, lit->number, *item_table_, steam_version_);
        const data::Character::Carried gone{.item = rules::item_on_quick_slot(character, lit->number, *item_table_,
                                                                              steam_version_)};
        if (gone.item != 0) {
            add_description(character, place ? character.carried[*place] : gone, -1260.0F, -899.0F, width, height);
        }
    }
}

// Steam `00453d80`.
bool Ui::use_action_bar(const Pointer& pointer, Play& play) {
    if (pointer.pressed != Pointer::Button::Left || !action_bar_answers()) {
        return false;
    }
    const auto pressed = ui::SteamActionBar::pressed(shown_action_bar(play), pointer.x, pointer.y,
                                                     static_cast<float>(drawn_on_.width),
                                                     static_cast<float>(drawn_on_.height));
    if (!pressed) {
        return false;
    }
    const auto number = pressed->number;
    switch (pressed->on) {
    case On::Weapon: play.swap_weapons(); break;
    case On::Slot:
        if (rules::place_of_quick_slot(play.character(), number, *item_table_, steam_version_)) {
            play.press_quick_slot(number);
            used_slot_ = {number, used_seconds};
        }
        break;
    case On::Window:
        if (number < windows_of_the_buttons.size()) {
            const auto& [role, page] = windows_of_the_buttons[number];
            windows_.toggle(role, plain(role) ? 0 : page);
        }
        break;
    case On::Bag:
        if (steam_bags_) {
            windows_.toggle_bag(number);
        } else {
            windows_.toggle(Role::Inventory);
        }
        break;
    // shortcut: the player has neither the shield block mode nor the point-and-click mode; switch them here once it
    // has.
    case On::BlockMode:
    case On::PointerMode: break;
    }
    return true;
}
