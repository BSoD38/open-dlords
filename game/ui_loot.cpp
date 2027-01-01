#include "ui.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

using namespace odl;

namespace {

// A find is rolled once the player takes it, so on the body it has no grade to multiply its price (steam `0050ce40`).
data::Character::Carried not_rolled_yet(std::uint16_t number, const data::ItemRecord& item) {
    return {.item = number,
            .amount = item.has(data::ItemRecord::Stackable) ? static_cast<std::int32_t>(item.quantity) : 1,
            .make = data::ItemMake{static_cast<std::int16_t>(item.quality), 0, {}},
            .identified = !item.needs_identifying()};
}

} // namespace

void Ui::load_loot_window(const Game& game) {
    using ui::SteamLootWindow;
    steam_loot_window_.reset();
    if (skin_of(Role::Loot) != data::UiSkin::Steam) {
        return;
    }
    steam_loot_window_ =
        SteamLootWindow{.texture = art(game, SteamLootWindow::texture_file, ui::Transparency::Alpha),
                        .highlight = art(game, ui::SteamBags::highlight_file, ui::Transparency::Alpha),
                        .title_font = atlas_font(game, SteamLootWindow::title_font_number, false),
                        .name_font = atlas_font(game, SteamLootWindow::name_font_number, false),
                        .value_font = atlas_font(game, SteamLootWindow::value_font_number, false),
                        .gold_word = name_of(strings_, SteamLootWindow::gold_string),
                        .take_all_word = name_of(strings_, SteamLootWindow::take_all_string)};
}

ui::SteamLootWindow::State Ui::shown_loot(const Play& play) const {
    const auto& body = *play.searched();
    ui::SteamLootWindow::State shown{.name = name_of_creature(body.creature.kind), .rows = {}, .page = loot_page_};
    for (const auto number : body.holds) {
        auto& row = shown.rows.emplace_back();
        if (number != 0) {
            const auto& item = item_table_->item(number);
            row = {.icon = item_icon(number),
                   .name = descriptions_.name(not_rolled_yet(number, item)),
                   .value = item.category != data::ItemRecord::Gold ? std::optional(item.value) : std::nullopt};
        }
    }
    return shown;
}

void Ui::add_loot_window(const Play& play, float width, float height) {
    using ui::SteamLootWindow;
    const auto shown = shown_loot(play);
    const auto lit = SteamLootWindow::pressed(shown, pointer_.x, pointer_.y, width, height);
    steam_loot_window_->add(sprites_, shown, lit, width, height);
    if (lit && lit->kind == SteamLootWindow::Spot::Kind::Item) {
        const auto number = play.searched()->holds[lit->row];
        const auto place = SteamLootWindow::item_place(lit->row % SteamLootWindow::rows_on_a_page);
        add_description(play.character(), not_rolled_yet(number, item_table_->item(number)), place.x + place.width,
                        -place.y, width, height);
    }
}

// Steam `00453d80`.
bool Ui::press_the_loot_window(const Pointer& pointer, Play& play) {
    using Kind = ui::SteamLootWindow::Spot::Kind;
    if (pointer.pressed != Pointer::Button::Left) {
        return false;
    }
    const auto shown = shown_loot(play);
    const auto press = ui::SteamLootWindow::pressed(shown, pointer.x, pointer.y, static_cast<float>(drawn_on_.width),
                                                    static_cast<float>(drawn_on_.height));
    if (!press) {
        return false;
    }
    switch (press->kind) {
    case Kind::Window: break;
    case Kind::Cross: play.end_search(); break;
    case Kind::PageBack: loot_page_ -= loot_page_ > 0 ? 1 : 0; break;
    case Kind::PageOn:
        loot_page_ += loot_page_ + 1 < ui::SteamLootWindow::page_count(shown.rows.size()) ? 1 : 0;
        break;
    case Kind::TakeAll: play.take_all_from_the_body(); break;
    case Kind::Item: play.take_from_the_body(press->row); break;
    }
    return true;
}

std::optional<ui::SteamBags::Press> Ui::pressed_bag(const Play& play, float x, float y, float width,
                                                    float height) const {
    const bool is_covered =
        shows_loot_window(play) && ui::SteamLootWindow::pressed(shown_loot(play), x, y, width, height);
    return !is_covered ? ui::SteamBags::pressed(windows_.bags(), x, y, width, height) : std::nullopt;
}
