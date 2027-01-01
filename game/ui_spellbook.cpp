#include "ui.h"

#include "engine/rules/inventory.h"
#include "engine/rules/spell_book.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>

using namespace odl;

namespace {

using ui::SteamSpellbook;

// The name of spell 0 in D6STRING.DAT, and the first reagent in the item table.
constexpr std::uint32_t first_spell_string = 9000;
constexpr std::int32_t first_reagent = 30;

// A tab shows the spells of the `data::SpellSchool` with its number. Those of `Creatures` are the abilities of the
// player's classes.
static_assert(static_cast<std::size_t>(data::SpellSchool::Creatures) == SteamSpellbook::general_tab);

bool teaches(const data::ItemRecord& item, const data::Spell& spell) {
    const bool is_of_the_school = spell.school == data::SpellSchool::Creatures
                                      ? item.category == data::ItemRecord::ClassAbility
                                      : rules::school_of(item) == spell.school;
    return is_of_the_school && item.use_parameter == spell.number;
}

// The place on a page of a school, as in `SteamSpellbook::State::spells`. Nothing for a spell that is not on it.
std::optional<std::size_t> place_on_the_page(const data::Spell& spell, std::size_t page) {
    const std::size_t first_level = SteamSpellbook::column_count * page + 1;
    if (spell.place >= SteamSpellbook::rows_in_a_column || spell.level < first_level ||
        spell.level >= first_level + SteamSpellbook::column_count) {
        return std::nullopt;
    }
    return (spell.level - first_level) * SteamSpellbook::rows_in_a_column + spell.place;
}

} // namespace

void Ui::load_steam_spellbook(const Game& game) {
    steam_spellbook_.reset();
    if (skin_of(Role::Spells) != data::UiSkin::Steam) {
        return;
    }
    steam_spellbook_ =
        SteamSpellbook{.texture = art(game, SteamSpellbook::texture_file, ui::Transparency::Alpha),
                       .highlight = art(game, ui::SteamBags::highlight_file, ui::Transparency::Alpha),
                       .name_font = atlas_font(game, SteamSpellbook::name_font_number, true),
                       .player_level_font = atlas_font(game, SteamSpellbook::player_level_font_number, false),
                       .title_font = atlas_font(game, SteamSpellbook::title_font_number, false),
                       .level_font = atlas_font(game, SteamSpellbook::level_font_number, false),
                       .spell_font = atlas_font(game, SteamSpellbook::spell_font_number, false),
                       .unknown_spell_font = atlas_font(game, SteamSpellbook::unknown_spell_font_number, false),
                       .count_font = atlas_font(game, SteamSpellbook::count_font_number, false),
                       .titles = {},
                       .level_words = name_of(strings_with_places_, SteamSpellbook::level_string)};
    for (std::uint32_t tab = 0; tab < SteamSpellbook::tab_count; ++tab) {
        steam_spellbook_->titles[tab] = name_of(strings_, SteamSpellbook::first_title_string + tab);
    }
    // Steam `0050d2e0`.
    for (const auto& spell : spells_->spells) {
        const auto& items = item_table_->items;
        const auto item = std::ranges::find_if(items, [&](const auto& each) { return teaches(each, spell); });
        if (item != items.end()) {
            items_that_teach_[spell.number] = static_cast<std::int32_t>(std::distance(items.begin(), item)) + 1;
        }
    }
}

// Steam `005008c0`.
void Ui::leave_an_empty_school(const Play& play) {
    const auto has_a_level_in = [&](std::size_t tab) {
        const auto skill = play.spell_book().skill_for({.school = static_cast<data::SpellSchool>(tab)});
        return rules::skill_of(play.character(), skill) > 0;
    };
    while (spellbook_tab_ < SteamSpellbook::school_count && !has_a_level_in(spellbook_tab_)) {
        ++spellbook_tab_;
    }
}

Ui::ShownSpellbook Ui::shown_spellbook(const Play& play) const {
    using data::PackSlot;
    const auto& character = play.character();
    ShownSpellbook shown;
    auto& state = shown.state;
    state.heading = steam_heading(character, strings_);
    state.tab = spellbook_tab_;
    state.page = spellbook_page_;
    if (state.tab == SteamSpellbook::reagents_tab) {
        for (std::size_t i = 0; i < state.reagents.size(); ++i) {
            state.reagents[i].icon = item_icon(first_reagent + static_cast<std::int32_t>(i));
        }
        // Of several stacks of a kind the last one counts, as in the game.
        for (std::uint16_t slot = PackSlot::Reagents; slot < PackSlot::Runes; ++slot) {
            const auto place = character.place_in(slot);
            const auto number = place ? character.carried[*place].item - first_reagent : -1;
            if (number >= 0 && static_cast<std::size_t>(number) < state.reagents.size()) {
                state.reagents[static_cast<std::size_t>(number)].count = character.carried[*place].amount;
            }
        }
        return shown;
    }
    std::size_t abilities = 0;
    for (const auto& spell : spells_->spells) {
        const auto taught_by = items_that_teach_.find(spell.number);
        if (static_cast<std::size_t>(spell.school) != state.tab || taught_by == items_that_teach_.end()) {
            continue;
        }
        const auto item = taught_by->second;
        const auto known = std::ranges::find_if(
            character.carried, [&](const auto& carried) { return carried.learned && carried.item == item; });
        const bool is_known = known != character.carried.end();
        std::optional<std::size_t> at;
        if (state.tab != SteamSpellbook::general_tab) {
            at = place_on_the_page(spell, state.page);
        } else if (is_known && spell.level == 0 && abilities < state.spells.size()) {
            at = abilities++;
        }
        if (at) {
            state.spells[*at] = {.icon = is_known ? item_icon(item) : grey_item_icon(item),
                                 .name = name_of(strings_, first_spell_string + spell.number),
                                 .is_known = is_known};
            shown.places[*at] = static_cast<std::size_t>(std::distance(character.carried.begin(), known));
        }
    }
    return shown;
}

std::optional<SteamSpellbook::Spot> Ui::lit_in_the_spellbook(const Play& play, const SteamSpellbook::State& state,
                                                             float width, float height) const {
    return !pressed_bag(play, pointer_.x, pointer_.y, width, height)
               ? SteamSpellbook::pressed(state, pointer_.x, pointer_.y, width, height)
               : std::nullopt;
}

void Ui::add_steam_spellbook(const Play& play, float width, float height) {
    const auto shown = shown_spellbook(play).state;
    steam_spellbook_->add(sprites_, shown, lit_in_the_spellbook(play, shown, width, height), width, height);
}

void Ui::describe_steam_spellbook(const Play& play, float width, float height) {
    using Kind = SteamSpellbook::Spot::Kind;
    const auto shown = shown_spellbook(play);
    const auto lit = lit_in_the_spellbook(play, shown.state, width, height);
    if (lit && lit->kind == Kind::Spell) {
        const auto& character = play.character();
        add_spell_description(character, character.carried[shown.places[lit->number]],
                              rules::SpellDescriptions::On::SpellBook, width, height);
    } else if (lit && lit->kind == Kind::Reagent) {
        // Steam `00507fc0`.
        const std::array name{descriptions_.title({.item = first_reagent + static_cast<std::int32_t>(lit->number)})};
        const auto place = SteamSpellbook::reagent_place(lit->number);
        steam_item_frame_->add(sprites_, frame_lines(name), place.x + 52.0F, -place.y, width, height);
    }
}

// Steam `00453d80`.
void Ui::press_the_steam_spellbook(const Pointer& pointer, bool is_empty_handed, Play& play) {
    using Kind = SteamSpellbook::Spot::Kind;
    const auto shown = shown_spellbook(play);
    const auto press = SteamSpellbook::pressed(shown.state, pointer.x, pointer.y, static_cast<float>(drawn_on_.width),
                                               static_cast<float>(drawn_on_.height));
    if (!press) {
        return;
    }
    if (pointer.pressed == Pointer::Button::Right) {
        if (press->kind == Kind::Spell && is_empty_handed) {
            const auto refusal = play.use_or_cast(shown.places[press->number]);
            sounds_.cast(refusal);
            tell_why_not(refusal);
        }
        return;
    }
    if (pointer.pressed != Pointer::Button::Left) {
        return;
    }
    const bool has_pages = spellbook_tab_ < SteamSpellbook::school_count;
    switch (press->kind) {
    case Kind::Cross: windows_.close(); break;
    case Kind::PageBack: spellbook_page_ -= has_pages && spellbook_page_ > 0 ? 1 : 0; break;
    case Kind::PageOn:
        spellbook_page_ += has_pages && spellbook_page_ + 1 < SteamSpellbook::page_count ? 1 : 0;
        break;
    case Kind::Tab:
        if (press->number != spellbook_tab_) {
            spellbook_tab_ = press->number;
            spellbook_page_ = 0;
        }
        break;
    case Kind::Spell:
        if (held_item_.item() || held_item_.kit()) {
            sounds_.tried(false);
        } else {
            held_item_.take_quick_item(play.character().carried[shown.places[press->number]].item, true);
        }
        break;
    case Kind::Reagent: break;
    }
}
