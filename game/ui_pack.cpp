#include "ui.h"

#include "engine/rules/combat.h"
#include "engine/rules/inventory.h"
#include "engine/rules/pack_list.h"
#include "engine/scene/portrait.h"
#include "engine/ui/art.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

namespace {

// Of the layout, for the descriptions beside the panels at the left (1.5C `004dd550`).
constexpr float beside_the_box = 20.0F;
constexpr float beside_the_mixture = 14.0F;
constexpr float left_of_the_pack = 277.0F;
constexpr float beside_the_gear = 318.0F;

const data::ItemRecord& record_of(const data::ItemTable& items, std::int32_t item) {
    return items.item(static_cast<std::size_t>(item));
}

} // namespace

void Ui::load_pack(const Game& game) {
    using ui::AmountSlider;
    using ui::GearPage;
    using ui::MixturePanel;
    using ui::PackPage;
    using ui::QuantityBox;
    using ui::Transparency;
    pack_pages_.reset();
    if (ui_skin_of(Role::Inventory, skins_, steam_version_) != data::UiSkin::Collectors) {
        return;
    }
    const auto keyed = [&](const char* file) { return art(game, file, Transparency::GreenKey); };
    const auto word = [this](std::uint32_t number) { return name_of(strings_, number); };
    const auto white = texture({1, 1, false, std::vector(4, std::byte{255})});
    const auto button = keyed(QuantityBox::button_file);
    const auto lit_cross = keyed(PackPage::lit_cross_file);
    const AmountSlider::Art slider{keyed(AmountSlider::left_file), keyed(AmountSlider::right_file),
                                   keyed(AmountSlider::skull_file)};
    const auto label_font = bitmap_font(game, PackPage::label_font_slot);
    const auto value_font = bitmap_font(game, PackPage::value_font_slot);
    const auto number_font = bitmap_font(game, GearPage::number_font_slot);
    PackPages pages{.pack = {.page = keyed(PackPage::page_file),
                             .tab = keyed(PackPage::tab_file),
                             .open_tab = keyed(PackPage::open_tab_file),
                             .up = keyed(PackPage::up_file),
                             .down = keyed(PackPage::down_file),
                             .skull = keyed(PackPage::skull_file),
                             .lit_cross = lit_cross,
                             .white = white,
                             .label_font = label_font,
                             .value_font = value_font,
                             .gold_word = word(PackPage::gold_string),
                             .captions = {},
                             .titles = {}},
                    .gear = {.page = keyed(GearPage::page_file),
                             .white = white,
                             .label_font = label_font,
                             .value_font = value_font,
                             .number_font = number_font,
                             .words = {},
                             .penalty_words = name_of(strings_with_places_, GearPage::penalty_string),
                             .figure = {}},
                    .box = {.box = keyed(QuantityBox::box_file),
                            .button = button,
                            .lit_cross = lit_cross,
                            .white = white,
                            .slider = slider,
                            .label_font = label_font,
                            .value_font = value_font,
                            .number_font = number_font,
                            .labels = {},
                            .buttons = {},
                            .value_word = word(QuantityBox::value_string),
                            .drop_word = word(QuantityBox::drop_string)},
                    .mixture = {.panel = keyed(MixturePanel::panel_file),
                                .button = button,
                                .white = white,
                                .slider = slider,
                                .label_font = label_font,
                                .value_font = value_font,
                                .title = word(MixturePanel::title_string),
                                .quantity_word = word(MixturePanel::quantity_string),
                                .clear_word = word(MixturePanel::clear_string),
                                .mix_word = word(MixturePanel::mix_string)}};
    for (std::uint32_t tab = 0; tab < PackPage::tab_count; ++tab) {
        pages.pack.captions[tab] = word(PackPage::first_caption_string + tab);
        pages.pack.titles[tab] = word(PackPage::first_title_string + tab);
    }
    for (std::uint32_t number = 0; number < GearPage::word_count; ++number) {
        pages.gear.words[number] = word(GearPage::first_word_string + number);
    }
    for (std::size_t offer = 0; offer < QuantityBox::offer_count; ++offer) {
        pages.box.labels[offer] = word(QuantityBox::label_strings[offer]);
        pages.box.buttons[offer] = word(QuantityBox::button_strings[offer]);
    }
    pack_pages_ = std::move(pages);
}

bool Ui::shows_gear(const Play& play) const {
    return shows_pack() && windows_.page() == static_cast<std::size_t>(rules::PackTab::Equip) &&
           !windows_.quantity_of() && play.lock() == nullptr;
}

bool Ui::shows_mixture() const {
    return pack_.tab == static_cast<std::size_t>(rules::PackTab::Nether) && !windows_.quantity_of();
}

void Ui::keep_the_pack_in_step(const Play& play) {
    const std::size_t tab = play.lock() != nullptr ? OpenWindows::keys_tab : windows_.page();
    if (tab != pack_.tab) {
        pack_ = {.tab = tab, .scroll = {}, .slider = {}, .reagents = {}};
    }
    const auto& carried = play.character().carried;
    if (const auto place = windows_.quantity_of();
        place && (*place >= carried.size() || carried[*place].item != pack_.in_the_box)) {
        windows_.close_quantity_box();
    }
    std::erase_if(pack_.reagents, [&](std::int32_t item) { return !play.character().carries(item); });
}

// 1.5C `004e1fa0`.
ui::PackIcon Ui::pack_icon(const data::Character::Carried& carried) const {
    using Charge = ui::PackIcon::Charge;
    constexpr std::uint16_t belt = 2;
    const auto& item = record_of(*item_table_, carried.item);
    ui::PackIcon shown{.icon = icon(item.icon).value_or(ui::Region{})};
    shown.charge = item.category == data::ItemRecord::Crystal ? Charge::Crystal
                   : item.category == data::ItemRecord::Rune  ? Charge::Rune
                                                              : Charge::None;
    if (shown.charge != Charge::None) {
        shown.spent = icon(std::size_t{item.icon} + 1U);
        shown.max_charges = carried.amount * static_cast<int>(item.quantity);
        shown.charges = shown.max_charges - carried.spent;
    }
    const bool shows_wear = item.category == data::ItemRecord::Armour || item.category == data::ItemRecord::Shield ||
                            (item.category == data::ItemRecord::Jewellery && item.kind == belt);
    if (shows_wear && item.durability > 0 && carried.condition) {
        // Half a percent is no wear yet.
        const float left = static_cast<float>(*carried.condition) * 100.0F / static_cast<float>(item.durability);
        shown.worn_off = static_cast<int>(100.0F - (left + 0.5F));
    }
    if (carried.worn) {
        shown.frame = icon(data::IconTable::golden_frame_icon);
    }
    return shown;
}

Ui::ShownPack Ui::shown_pack(const Play& play) const {
    const auto& character = play.character();
    const bool for_a_lock = play.lock() != nullptr;
    ShownPack shown;
    shown.places = for_a_lock ? rules::lockpicks_of(character, *item_table_)
                              : rules::listed_in(static_cast<rules::PackTab>(pack_.tab), character, *item_table_);
    std::erase_if(shown.places, [&](std::size_t place) {
        return std::ranges::find(pack_.reagents, character.carried[place].item) != pack_.reagents.end();
    });
    std::ranges::transform(shown.places, std::back_inserter(shown.icons),
                           [&](std::size_t place) { return pack_icon(character.carried[place]); });
    shown.state = {.tab = pack_.tab,
                   .gold = character.gold,
                   .icons = shown.icons,
                   .scroll = pack_.scroll,
                   .for_a_lock = for_a_lock,
                   .is_covered = windows_.quantity_of().has_value()};
    shown.state.scroll.fit(shown.icons.size());
    return shown;
}

Ui::ShownGear Ui::shown_gear(const Play& play) const {
    using ui::GearPage;
    static_assert(rules::GearPlace::Count == GearPage::place_count);
    const auto& character = play.character();
    const rules::CombatRules combat(steam_version_);
    const auto sheet = combat.sheet(character, *item_table_, true);
    ShownGear shown{.places = rules::worn_on_the_page(character, *item_table_), .state = {}};
    for (std::size_t i = 0; i < shown.places.size(); ++i) {
        if (!shown.places[i]) {
            continue;
        }
        const auto& carried = character.carried[*shown.places[i]];
        auto icon_there = pack_icon(carried);
        const auto worn_icon = record_of(*item_table_, carried.item).worn_icon;
        if (rules::shows_the_worn_icon(i) && worn_icon != 0) {
            icon_there.icon = icon(worn_icon).value_or(ui::Region{});
            icon_there.frame.reset();
        }
        shown.state.gear[i] = icon_there;
    }
    shown.state.numbers = {combat.player_fighter(character, *item_table_).armour, sheet.parry, sheet.influence,
                           sheet.strike, sheet.damage_percent, sheet.speed_percent};
    shown.state.penalty = combat.shortfall_of_gear(character, *item_table_);
    return shown;
}

void Ui::take_figure(Play& play, VkExtent2D screen) {
    using ui::GearPage;
    const float scale =
        ui::CollectorsLayout(static_cast<float>(screen.width), static_cast<float>(screen.height)).scale;
    const auto pixels = [scale](float length) { return static_cast<std::uint32_t>(std::ceil(length * scale)); };
    constexpr auto area = GearPage::figure_area;
    const VkExtent2D size{pixels(area.width), pixels(area.height)};
    if (!figure_target_ || figure_target_->extent().width != size.width ||
        figure_target_->extent().height != size.height) {
        figure_target_ = std::make_unique<render::OffscreenTarget>(*device_, size, colour_format_);
    }
    const auto take = scene::figure_in({area.x, area.y, area.width, area.height});
    const auto over = [&](float grey) {
        return figure_target_->render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { play.draw_portrait(commands, extent, take); },
            {grey, grey, grey, 1.0F});
    };
    show_image(pack_pages_->gear.figure, ui::cut_out(over(0.0F), over(1.0F)));
}

Ui::ShownMixture Ui::shown_mixture(const Play& play) const {
    const auto& character = play.character();
    ShownMixture shown;
    for (const auto item : pack_.reagents) {
        const auto carried = std::ranges::find(character.carried, item, &data::Character::Carried::item);
        shown.places.push_back(static_cast<std::size_t>(carried - character.carried.begin()));
        shown.icons.push_back(pack_icon(*carried));
    }
    shown.recipe = play.spell_book().recipe_from(character, pack_.reagents);
    shown.state = {.reagents = shown.icons, .result = {}, .result_name = {}, .slider = pack_.slider};
    if (shown.recipe != nullptr) {
        const data::Character::Carried made{.item = shown.recipe->item};
        shown.state.result = pack_icon(made);
        shown.state.result_name = descriptions_.name(made);
    }
    return shown;
}

ui::QuantityBox::State Ui::shown_box(const Play& play, std::size_t place) const {
    using Offer = ui::QuantityBox::Offer;
    const auto& character = play.character();
    const auto& carried = character.carried[place];
    const auto& inventory = play.inventory();
    const auto offer = !carried.identified                           ? Offer::Identify
                       : inventory.asks_for_mending(character, place) ? Offer::Repair
                                                                      : Offer::Cancel;
    return {.offer = offer,
            .name = descriptions_.name(carried),
            .icon = pack_icon(carried),
            .percent = offer == Offer::Identify ? inventory.identify_chance(character, place)
                                                : inventory.percent_once_mended(character, place),
            .price = inventory.price_of(character, place, pack_.slider.amount),
            .slider = pack_.slider};
}

void Ui::add_pack(const Play& play, float width, float height) {
    keep_the_pack_in_step(play);
    const auto& character = play.character();
    const auto shown = shown_pack(play);
    const auto describe = [&](const data::Character::Carried& carried, float x, float y) {
        add_description(character, carried, x, y, width, height);
    };
    if (const auto place = windows_.quantity_of()) {
        const auto& box = pack_pages_->box;
        const auto state = shown_box(play, *place);
        box.add(sprites_, state, pointer_.x, pointer_.y, width, height);
        pack_pages_->pack.add(sprites_, shown.state, pointer_.x, pointer_.y, width, height);
        if (box.under(state, pointer_.x, pointer_.y, width, height) == ui::QuantityBox::Spot::Icon) {
            describe(character.carried[*place], box.box.width + beside_the_box, ui::QuantityBox::icon_y);
        }
        return;
    }
    pack_pages_->pack.add(sprites_, shown.state, pointer_.x, pointer_.y, width, height);
    if (shows_gear(play)) {
        const auto& page = pack_pages_->gear;
        const auto gear = shown_gear(play);
        page.add(sprites_, gear.state, width, height);
        if (const auto place = page.under(gear.state, pointer_.x, pointer_.y, width, height)) {
            describe(character.carried[*gear.places[*place]], beside_the_gear, ui::GearPage::top_of(*place));
        }
    }
    if (shows_mixture()) {
        using Kind = ui::MixturePanel::Spot::Kind;
        const auto& panel = pack_pages_->mixture;
        const auto mixture = shown_mixture(play);
        panel.add(sprites_, mixture.state, width, height);
        const auto spot = panel.under(mixture.state, pointer_.x, pointer_.y, width, height);
        const float x = panel.panel.width + beside_the_mixture;
        if (spot && spot->kind == Kind::Reagent) {
            describe(character.carried[mixture.places[spot->index]], x, ui::MixturePanel::reagent_y(spot->index));
        } else if (spot && spot->kind == Kind::Result) {
            describe({.item = mixture.recipe->item}, x, ui::MixturePanel::result_y);
        }
    }
    const auto spot = pack_pages_->pack.under(shown.state, pointer_.x, pointer_.y, width, height);
    if (spot && spot->kind == ui::PackPage::Spot::Kind::Icon) {
        describe(character.carried[shown.places[spot->index]],
                 left_of_the_pack - ui::CollectorsLayout(width, height).width,
                 ui::PackPage::place_of(shown.state, spot->index, width, height).y);
    }
}

void Ui::use_the_pack(const Pointer& pointer, Play& play) {
    using Dragged = PackInUse::Dragged;
    keep_the_pack_in_step(play);
    const auto width = static_cast<float>(drawn_on_.width);
    const auto height = static_cast<float>(drawn_on_.height);
    const float scale = ui::CollectorsLayout(width, height).scale;
    const auto shown = shown_pack(play);
    const std::size_t count = shown.places.size();
    pack_.scroll = shown.state.scroll;

    if (const auto box = windows_.quantity_of()) {
        if (pointer.pressed == Pointer::Button::Left) {
            press_the_box(*box, play);
        }
    } else if (pointer.wheel != 0) {
        pack_.scroll.turn_the_wheel(pointer.wheel, count);
    } else if (pointer.pressed) {
        using Kind = ui::PackPage::Spot::Kind;
        const auto spot = pack_pages_->pack.under(shown.state, pointer.x, pointer.y, width, height);
        const bool left = pointer.pressed == Pointer::Button::Left;
        if (spot && spot->kind == Kind::Icon) {
            press_an_item(shown.places[spot->index], *pointer.pressed, play);
        } else if (spot && left) {
            switch (spot->kind) {
            case Kind::Cross: windows_.close(); break;
            case Kind::Up: pack_.scroll.up(count); break;
            case Kind::Down: pack_.scroll.down(count); break;
            case Kind::Skull: pack_.dragged = Dragged::Scroll; break;
            case Kind::Tab: windows_.open(Role::Inventory, spot->index); break;
            case Kind::Icon: break;
            }
        } else if (left && shows_mixture()) {
            press_the_mixture(play);
        } else if (left && shows_gear(play)) {
            const auto gear = shown_gear(play);
            if (const auto place = pack_pages_->gear.under(gear.state, pointer.x, pointer.y, width, height)) {
                play.take_off(*gear.places[*place]);
            }
        }
    }

    if (!pointer.held) {
        pack_.dragged = Dragged::Nothing;
    } else if (pack_.dragged == Dragged::Scroll) {
        pack_.scroll.drag(pointer.y / scale, count);
    } else if (pack_.dragged == Dragged::Slider) {
        pack_.slider.drag(pointer.x / scale, most_of_the_slider(play));
    }
}

int Ui::most_of_the_slider(const Play& play) const {
    const auto& character = play.character();
    if (const auto place = windows_.quantity_of()) {
        return play.inventory().max_drop(character, *place);
    }
    const auto* recipe = play.spell_book().recipe_from(character, pack_.reagents);
    return recipe != nullptr ? play.spell_book().max_mixtures(character, *recipe) : 0;
}

void Ui::press_an_item(std::size_t place, Pointer::Button button, Play& play) {
    using rules::PackTab;
    const auto& character = play.character();
    const auto& carried = character.carried[place];
    if (button == Pointer::Button::Right) {
        if (!carried.worn && play.inventory().can_part_with(character, place)) {
            windows_.open_quantity_box(place);
            pack_.slider = {};
            pack_.in_the_box = carried.item;
        }
        return;
    }
    if (play.lock() != nullptr) {
        play.choose_for_lock(place);
        windows_.close();
        return;
    }
    const auto tab = static_cast<PackTab>(pack_.tab);
    if (tab == PackTab::Equip) {
        play.put_on(place, rules::Inventory::Hand::Main);
    } else if (tab == PackTab::Junk) {
        play.keep_duplicate(place);
    } else if (tab == PackTab::Nether &&
               record_of(*item_table_, carried.item).category == data::ItemRecord::Reagent) {
        if (pack_.reagents.size() < ui::MixturePanel::max_reagents) {
            pack_.reagents.push_back(carried.item);
            pack_.slider = {};
        }
    } else {
        windows_.close();
        if (play.spell_book().spell_of(carried) != nullptr) {
            play.cast(place);
        } else {
            play.use_item(place);
        }
    }
}

void Ui::press_the_box(std::size_t place, Play& play) {
    using Offer = ui::QuantityBox::Offer;
    using Part = ui::AmountSlider::Part;
    using Spot = ui::QuantityBox::Spot;
    const auto state = shown_box(play, place);
    const auto spot = pack_pages_->box.under(state, pointer_.x, pointer_.y, static_cast<float>(drawn_on_.width),
                                             static_cast<float>(drawn_on_.height));
    if (!spot) {
        return;
    }
    switch (*spot) {
    case Spot::Icon: return;
    case Spot::Left: pack_.slider.step(Part::Left, most_of_the_slider(play)); return;
    case Spot::Right: pack_.slider.step(Part::Right, most_of_the_slider(play)); return;
    case Spot::Skull: pack_.dragged = PackInUse::Dragged::Slider; return;
    case Spot::Cross: break;
    case Spot::Drop: play.drop(place, pack_.slider.amount); break;
    case Spot::Offer:
        if (state.offer == Offer::Identify) {
            play.identify(place);
        } else if (state.offer == Offer::Repair) {
            play.mend(place);
        }
        break;
    }
    windows_.close_quantity_box();
}

void Ui::press_the_mixture(Play& play) {
    using Kind = ui::MixturePanel::Spot::Kind;
    using Part = ui::AmountSlider::Part;
    const auto mixture = shown_mixture(play);
    const auto spot = pack_pages_->mixture.under(mixture.state, pointer_.x, pointer_.y,
                                                 static_cast<float>(drawn_on_.width),
                                                 static_cast<float>(drawn_on_.height));
    if (!spot) {
        return;
    }
    switch (spot->kind) {
    case Kind::Result: return;
    case Kind::Left: pack_.slider.step(Part::Left, most_of_the_slider(play)); return;
    case Kind::Right: pack_.slider.step(Part::Right, most_of_the_slider(play)); return;
    case Kind::Skull: pack_.dragged = PackInUse::Dragged::Slider; return;
    case Kind::Reagent: pack_.reagents.erase(pack_.reagents.begin() + static_cast<std::ptrdiff_t>(spot->index)); break;
    case Kind::Mix: play.mix(*mixture.recipe, pack_.slider.amount); [[fallthrough]];
    case Kind::Clear: pack_.reagents.clear(); break;
    }
    pack_.slider = {};
}
