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

ui::MoonBridgePage::State shown_moon_bridge(const rules::MoonBridgeChoice& choice,
                                            const std::map<std::uint32_t, std::string>& names) {
    const auto bridge = [&](std::size_t row) {
        const auto name = rules::MoonBridgeChoice::first_name_string + static_cast<std::uint32_t>(row);
        return ui::MoonBridgePage::Bridge{name_of(names, name), choice.bridges()[row].runes};
    };
    ui::MoonBridgePage::State state{.here = bridge(choice.at()),
                                    .listed = bridge(choice.shown()),
                                    .is_departing = choice.is_departing()};
    for (std::uint8_t rune = 0; rune < data::MoonBridge::rune_count; ++rune) {
        state.known[rune] = choice.is_rune_known(rune);
        state.picked[rune] = choice.is_rune_picked(rune);
    }
    return state;
}

} // namespace

void Ui::load_moon_bridge_page(const Game& game) {
    moon_bridge_page_.reset();
    if (skin_of(Role::MoonBridge) != data::UiSkin::Collectors) {
        return;
    }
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

void Ui::add_moon_bridge_page(const Play& play, float width, float height) {
    moon_bridge_page_->add(sprites_, shown_moon_bridge(*play.moon_bridge(), strings_), pointer_.x, pointer_.y, width,
                           height);
}

void Ui::press_moon_bridge_page(float x, float y, Play& play) {
    using Action = ui::MoonBridgePage::Action;
    const auto press = moon_bridge_page_->pressed(shown_moon_bridge(*play.moon_bridge(), strings_), x, y,
                                                  static_cast<float>(drawn_extent_.width),
                                                  static_cast<float>(drawn_extent_.height));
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
