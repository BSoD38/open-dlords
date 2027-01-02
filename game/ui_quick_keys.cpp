#include "ui.h"

#include "engine/rules/pack_list.h"
#include "engine/rules/quick_slots.h"

#include <cstddef>
#include <optional>
#include <vector>

using namespace odl;

void Ui::load_quick_keys(const Game& game) {
    using data::IconTable;
    using ui::MessageBar;
    using ui::QuickKeys;
    using ui::Transparency;
    quick_keys_ = QuickKeys{.panel = art(game, QuickKeys::panel_file, Transparency::GreenKey),
                            .plate = art(game, MessageBar::plate_file, Transparency::GreenKey),
                            .divider = art(game, MessageBar::divider_file, Transparency::Opaque),
                            .white = texture({1, 1, false, std::vector(4, std::byte{255})}),
                            .font = bitmap_font(game, QuickKeys::font_slot)};
    std::vector<formats::Image> icons;
    for (const auto* names : {&game.tables.icons.small_icons, &game.tables.icons.grey_small_icons}) {
        for (const auto& name : *names) {
            icons.push_back(ui::read_art(
                game.install.read(IconTable::bitmap_of(IconTable::small_icon_folder, name)), Transparency::Opaque));
        }
    }
    small_icons_ = in_one_texture(icons);
}

ui::QuickKeys::State Ui::shown_quick_keys(const Play& play) const {
    const auto& character = play.character();
    const std::size_t icon_count = small_icons_.size() / 2;
    ui::QuickKeys::State shown;
    for (std::size_t key = 0; icon_count > 0 && key < shown.keys.size(); ++key) {
        const auto place = rules::quick_slot_index(character, key, *item_table_, steam_version_);
        if (!place) {
            continue;
        }
        const auto& item = item_table_->item(static_cast<std::size_t>(character.carried[*place].item));
        const int count =
            rules::quick_slot_amount(character, key, *item_table_, *spells_, steam_version_).value_or(0);
        // 1.5C `004dc7f0`.
        const bool is_grey = item.quantity > 0 && count < 1;
        const std::size_t icon = item.small_icon < icon_count ? item.small_icon : 0;
        shown.keys[key] = {.icon = small_icons_[is_grey ? icon_count + icon : icon], .count = count};
    }
    if (const auto place = play.ready_spell_index()) {
        const auto& carried = character.carried[*place];
        const auto& book = play.spell_book();
        shown.large = {.icon = pack_icon(carried),
                       .name = descriptions_.name(carried),
                       .count = book.remaining_casts(character, carried, *book.spell_of(carried)).value_or(0)};
    }
    return shown;
}

bool Ui::has_pack_quick_keys() const {
    return quick_keys_ && is_pack_open() && pack_.tab != static_cast<std::size_t>(rules::PackTab::Equip);
}

std::optional<std::size_t> Ui::quick_key_hover(const Play& play, float width, float height) const {
    using ui::QuickKeys;
    if (!has_pack_quick_keys()) {
        return std::nullopt;
    }
    const auto key = QuickKeys::under(shown_quick_keys(play), pointer_.x, pointer_.y, width, height);
    if (key == QuickKeys::large_field) {
        return play.ready_spell_index();
    }
    return key ? rules::quick_slot_index(play.character(), *key, *item_table_, steam_version_) : std::nullopt;
}

void Ui::add_quick_keys(const Play& play, float width, float height) {
    if (has_pack_quick_keys() || (play.has_ready_spell() && !has_keyboard_focus())) {
        quick_keys_->add(sprites_, shown_quick_keys(play), width, height);
    }
}

void Ui::describe_quick_key(const Play& play, float width, float height) {
    constexpr float panel_left_edge = 293.0F;
    constexpr float top = 504.0F;
    if (const auto place = quick_key_hover(play, width, height)) {
        add_description(play.character(), play.character().carried[*place],
                        panel_left_edge - ui::CollectorsLayout(width, height).width, top, width, height);
    }
}

// 1.5C `004dda86`.
void Ui::assign_quick_key(std::size_t key, Play& play) {
    sync_pack(play);
    if (key >= ui::QuickKeys::key_count || !has_pack_quick_keys() || drawn_extent_.height == 0) {
        return;
    }
    auto shown = shown_pack(play);
    // The quantity box keeps the pointer from the items, and not the keys.
    shown.state.is_covered = false;
    const auto spot =
        pack_pages_->pack.under(shown.state, pointer_.x, pointer_.y, static_cast<float>(drawn_extent_.width),
                                static_cast<float>(drawn_extent_.height));
    const bool is_over_item = spot && spot->kind == ui::PackPage::Spot::Kind::Icon;
    const bool accepts_quick_keys = pack_.tab >= static_cast<std::size_t>(rules::PackTab::Arcane);
    sounds_.tried(is_over_item && accepts_quick_keys && play.put_on_quick_slot(key, shown.places[spot->index]));
}
