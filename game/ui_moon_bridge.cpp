#include "ui.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>

using namespace odl;

namespace {

static_assert(ui::MoonBridgePage::rune_count == data::MoonBridge::rune_count);

using Names = std::map<std::uint32_t, std::string>;

ui::MoonBridgePage::Bridge named_bridge(const rules::MoonBridgeChoice& choice, std::size_t row, const Names& names) {
    const auto name = rules::MoonBridgeChoice::first_name_string + static_cast<std::uint32_t>(row);
    return {name_of(names, name), choice.bridges()[row].runes};
}

ui::MoonBridgePage::State shown_moon_bridge(const rules::MoonBridgeChoice& choice, const Names& names) {
    ui::MoonBridgePage::State state{.here = named_bridge(choice, choice.at(), names),
                                    .listed = named_bridge(choice, choice.shown(), names),
                                    .is_departing = choice.is_departing()};
    for (std::uint8_t rune = 0; rune < data::MoonBridge::rune_count; ++rune) {
        state.known[rune] = choice.is_rune_known(rune);
        state.picked[rune] = choice.is_rune_picked(rune);
    }
    return state;
}

ui::SteamMoonBridgePage::State shown_steam_moon_bridge(const rules::MoonBridgeChoice& choice, const Names& names) {
    ui::SteamMoonBridgePage::State state{.listed = named_bridge(choice, choice.shown(), names),
                                         .picked = choice.picked(),
                                         .is_departing = choice.is_departing()};
    for (std::uint8_t rune = 0; rune < data::MoonBridge::rune_count; ++rune) {
        state.known[rune] = choice.is_rune_known(rune);
    }
    return state;
}

} // namespace

void Ui::load_moon_bridge_page(const Game& game) {
    moon_bridge_page_.reset();
    steam_moon_bridge_page_.reset();
    if (skin_of(Role::MoonBridge) == data::UiSkin::Collectors) {
        using ui::MoonBridgePage;
        const auto keyed = [&](std::string_view file) { return art(game, file, ui::Transparency::GreenKey); };
        MoonBridgePage page;
        page.frame = keyed(MoonBridgePage::frame_file);
        page.lit_cross = keyed(MoonBridgePage::lit_cross_file);
        for (std::size_t rune = 0; rune < MoonBridgePage::rune_count; ++rune) {
            page.dark_runes[rune] = keyed(MoonBridgePage::dark_rune_file(rune));
            page.lit_runes[rune] = keyed(MoonBridgePage::lit_rune_file(rune));
        }
        page.text_font = bitmap_font(game, MoonBridgePage::text_font_slot);
        page.title = name_of(strings_, MoonBridgePage::title_string);
        page.dial_caption = name_of(strings_, MoonBridgePage::dial_string);
        moon_bridge_page_ = std::move(page);
    }
    if (skin_of(Role::MoonBridge) == data::UiSkin::Steam) {
        using ui::SteamMoonBridgePage;
        SteamMoonBridgePage page;
        page.texture = art(game, SteamMoonBridgePage::texture_file, ui::Transparency::Alpha);
        page.highlight = art(game, SteamMoonBridgePage::highlight_file, ui::Transparency::Alpha);
        page.title_font = atlas_font(game, SteamMoonBridgePage::title_font_number, false);
        page.name_font = atlas_font(game, SteamMoonBridgePage::name_font_number, false);
        page.word_font = atlas_font(game, SteamMoonBridgePage::word_font_number, false);
        page.lit_word_font = atlas_font(game, SteamMoonBridgePage::lit_word_font_number, false);
        page.refused_word_font = atlas_font(game, SteamMoonBridgePage::refused_word_font_number, false);
        page.title = name_of(steam_strings_, SteamMoonBridgePage::title_string);
        for (std::size_t button = 0; button < SteamMoonBridgePage::button_count; ++button) {
            page.button_words[button] =
                name_of(steam_strings_, SteamMoonBridgePage::first_button_string + static_cast<std::uint32_t>(button));
        }
        steam_moon_bridge_page_ = std::move(page);
    }
}

void Ui::add_moon_bridge_page(const Play& play, float width, float height) {
    const auto& choice = *play.moon_bridge();
    if (moon_bridge_page_) {
        moon_bridge_page_->add(sprites_, shown_moon_bridge(choice, strings_), pointer_.x, pointer_.y, width, height);
    } else {
        steam_moon_bridge_page_->add(sprites_, shown_steam_moon_bridge(choice, strings_), pointer_.x, pointer_.y,
                                     width, height);
    }
}

void Ui::press_moon_bridge_page(float x, float y, Play& play) {
    const auto width = static_cast<float>(drawn_extent_.width);
    const auto height = static_cast<float>(drawn_extent_.height);
    if (!moon_bridge_page_) {
        using Action = ui::SteamMoonBridgePage::Action;
        const auto press = ui::SteamMoonBridgePage::pressed(shown_steam_moon_bridge(*play.moon_bridge(), strings_), x,
                                                            y, width, height);
        if (!press) {
            return;
        }
        switch (press->action) {
        case Action::Previous: play.show_next_moon_bridge(-1); break;
        case Action::Next: play.show_next_moon_bridge(1); break;
        case Action::Pick: play.pick_rune(press->rune); break;
        case Action::Activate: play.activate_moon_bridge(); break;
        case Action::Clear: play.clear_runes(); break;
        case Action::Leave:
        case Action::Close: play.leave_moon_bridge(); break;
        }
        return;
    }
    using Action = ui::MoonBridgePage::Action;
    const auto press =
        moon_bridge_page_->pressed(shown_moon_bridge(*play.moon_bridge(), strings_), x, y, width, height);
    if (!press) {
        return;
    }
    switch (press->action) {
    case Action::Previous: play.show_next_moon_bridge(-1); break;
    case Action::Next: play.show_next_moon_bridge(1); break;
    case Action::Pick:
        // 1.5C `004ea740`: the page has no button to depart. The third rune starts the departure.
        play.pick_rune(press->rune);
        play.activate_moon_bridge();
        break;
    case Action::Close: play.leave_moon_bridge(); break;
    }
}
