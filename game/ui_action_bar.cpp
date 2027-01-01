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
// shortcut: the button after these, of the map, does nothing; add its window once it is built.
constexpr std::array windows_of_the_buttons{
    WindowOfAButton{data::UiRole::Character, OpenWindows::equipment}, WindowOfAButton{data::UiRole::Spells},
    WindowOfAButton{data::UiRole::Character, OpenWindows::classes_and_skills}, WindowOfAButton{data::UiRole::Quests}};
constexpr std::size_t menu_button = 5;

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
                                    .shows_empty_slots = held_for_a_quick_slot(play).has_value(),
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
        const bool is_open = windows_.window() == role && (windows_.page() == page || !windows_.has(role, page));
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
        const auto& shown = place ? character.carried[*place] : gone;
        if (gone.item != 0 && !add_spell_description(character, shown, rules::SpellDescriptions::On::ActionBar, width,
                                                     height)) {
            add_description(character, shown, -1260.0F, -899.0F, width, height);
        }
    }
}

// Steam `00453d80`.
bool Ui::use_action_bar(const Pointer& pointer, Play& play) {
    if ((!pointer.pressed && !pointer.released) || !action_bar_answers()) {
        return false;
    }
    const auto pressed = ui::SteamActionBar::pressed(shown_action_bar(play), pointer.x, pointer.y,
                                                     static_cast<float>(drawn_on_.width),
                                                     static_cast<float>(drawn_on_.height));
    if (pressed && pressed->on == On::Slot) {
        return use_slot_of_the_bar(pointer, pressed->number, play);
    }
    if (!pressed || pointer.pressed != Pointer::Button::Left) {
        return false;
    }
    const auto number = pressed->number;
    switch (pressed->on) {
    case On::Slot: break;
    case On::Weapon: play.swap_weapons(); break;
    case On::Window:
        if (number < windows_of_the_buttons.size()) {
            const auto& [role, page] = windows_of_the_buttons[number];
            toggle(role, windows_.has(role, page) ? page : 0, play);
        } else if (number == menu_button) {
            open_menu(play);
        }
        break;
    case On::Bag:
        if (steam_bags_) {
            windows_.toggle_bag(number);
        } else {
            toggle(Role::Inventory, 0, play);
        }
        break;
    // shortcut: the player has neither the shield block mode nor the point-and-click mode; switch them here once it
    // has.
    case On::BlockMode:
    case On::PointerMode: break;
    }
    return true;
}

bool Ui::use_slot_of_the_bar(const Pointer& pointer, std::size_t slot, Play& play) {
    const auto& character = play.character();
    held_item_.check(character);
    const auto there = rules::place_of_quick_slot(character, slot, *item_table_, steam_version_);
    const auto held = held_for_a_quick_slot(play);
    if (held_item_.puts_down(pointer) && held) {
        const auto was_there = there ? character.carried[*there].item : 0;
        play.put_on_quick_slot(slot, *held);
        held_item_.take_quick_item(was_there);
        return true;
    }
    if (pointer.pressed == Pointer::Button::Left) {
        if (held_item_.kit()) {
            sounds_.tried(false);
        } else if (there) {
            play.press_quick_slot(slot);
            used_slot_ = {slot, used_seconds};
        }
        return true;
    }
    if (pointer.pressed == Pointer::Button::Right && held_item_.is_empty() && there) {
        held_item_.take_quick_item(character.carried[*there].item);
        play.empty_quick_slot(slot);
        return true;
    }
    return false;
}

std::optional<std::size_t> Ui::held_for_a_quick_slot(const Play& play) const {
    const auto& carried = play.character().carried;
    const auto is_held = [this, slot = held_item_.item()](const data::Character::Carried& each) {
        return slot ? each.slot == slot : each.item == held_item_.quick_item();
    };
    const auto found = std::ranges::find_if(carried, [&](const auto& each) {
        return is_held(each) && rules::fits_a_quick_slot(each, *item_table_, steam_version_);
    });
    return found != carried.end() ? std::optional(static_cast<std::size_t>(found - carried.begin())) : std::nullopt;
}
