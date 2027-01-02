#include "ui.h"

#include "engine/formats/text.h"
#include "engine/ui/help_page.h"

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

void Ui::load_mouse_page(const Game& game) {
    mouse_page_.reset();
    if (steam_version_) {
        return;
    }
    using ui::AmountSlider;
    using ui::MousePage;
    const auto keyed = [&](const char* file) { return art(game, file, ui::Transparency::GreenKey); };
    const auto text = [this](std::uint32_t string) { return name_of(strings_with_places_, string); };
    mouse_page_ = MousePage{.page = keyed(MousePage::page_file),
                            .lit_cross = keyed(MousePage::lit_cross_file),
                            .white = texture({1, 1, false, std::vector(4, std::byte{255})}),
                            .slider = {keyed(AmountSlider::left_file), keyed(AmountSlider::right_file),
                                       keyed(AmountSlider::skull_file)},
                            .text_font = bitmap_font(game, MousePage::text_font_slot),
                            .lit_font = bitmap_font(game, MousePage::lit_font_slot),
                            .title = ui::to_ascii_upper(text(MousePage::title_string)),
                            .sensitivity_texts = {text(MousePage::sensitivity_strings[0]),
                                                  text(MousePage::sensitivity_strings[1])},
                            .lock_text = text(MousePage::lock_string),
                            .inversion_text = text(MousePage::inversion_string),
                            .on = text(MousePage::on_string),
                            .off = text(MousePage::off_string)};
}

void Ui::open_mouse_page() {
    take_mouse_settings();
    windows_.open(OpenWindows::CollectorsPage::Mouse);
    mouse_settings_ = ui::MousePage::State{.sensitivity = {static_cast<int>(options_.mouse_x_sensitivity),
                                                           static_cast<int>(options_.mouse_y_sensitivity)},
                                           .y_locked = options_.mouse_y_locked,
                                           .y_inverted = options_.mouse_y_inverted};
}

void Ui::take_mouse_settings() {
    if (!mouse_settings_ || windows_.collectors_page() == OpenWindows::CollectorsPage::Mouse) {
        return;
    }
    const auto chosen = *std::exchange(mouse_settings_, std::nullopt);
    options_.mouse_x_sensitivity = static_cast<std::uint32_t>(chosen.sensitivity[0]);
    options_.mouse_y_sensitivity = static_cast<std::uint32_t>(chosen.sensitivity[1]);
    options_.mouse_y_locked = chosen.y_locked;
    options_.mouse_y_inverted = chosen.y_inverted;
}

// 1.5C `00415910`, which leaves the options file as it is.
void Ui::toggle_mouse_y_lock() {
    constexpr std::uint32_t lock_message = 3021;
    constexpr std::uint32_t on = 3022;
    constexpr std::uint32_t off = 3023;
    auto& is_locked = mouse_settings_ ? mouse_settings_->y_locked : options_.mouse_y_locked;
    is_locked = !is_locked;
    tell(ui::SteamNotices::Kind::Everyday, formats::filled(name_of(strings_with_places_, lock_message),
                                                           {name_of(strings_, is_locked ? on : off)}));
}

void Ui::open_help() {
    windows_.open(OpenWindows::CollectorsPage::Help);
    help_page_ = 0;
}

void Ui::turn_help_page(bool forward) {
    help_page_ = forward ? std::min(help_page_ + 1, ui::HelpPage::pages.size() - 1)
                         : std::max<std::size_t>(help_page_, 1) - 1;
}

// 1.5C `0043dc20`.
bool Ui::press_page_key(Controls::Action action) {
    using Action = Controls::Action;
    using Page = OpenWindows::CollectorsPage;
    if (steam_version_ || windows_.box() != nullptr || is_in_menu() || is_typing_name() ||
        ImGui::GetIO().WantTextInput) {
        return false;
    }
    const auto page = windows_.collectors_page();
    const bool is_forward = action == Action::Back || action == Action::TurnRight;
    const bool is_backward = action == Action::Forward || action == Action::TurnLeft;
    if (action == Action::MouseYLock) {
        toggle_mouse_y_lock();
    } else if (page && (action == Action::Jump || action == (page == Page::Mouse ? Action::MousePage : Action::Help))) {
        windows_.close();
    } else if (page == Page::Help && (is_forward || is_backward)) {
        turn_help_page(is_forward);
    } else if (action == Action::MousePage && !is_open()) {
        open_mouse_page();
    } else if (action == Action::Help && !is_open()) {
        open_help();
    } else {
        return false;
    }
    return true;
}

void Ui::use_collectors_page(const Pointer& pointer) {
    if (windows_.collectors_page() == OpenWindows::CollectorsPage::Help) {
        if (pointer.pressed) {
            turn_help_page(pointer.pressed == Pointer::Button::Right);
        }
        return;
    }
    using Spot = ui::MousePage::Spot;
    const auto width = static_cast<float>(drawn_extent_.width);
    const auto height = static_cast<float>(drawn_extent_.height);
    auto& state = *mouse_settings_;
    if (pointer.pressed == Pointer::Button::Left) {
        const auto spot = mouse_page_->under(state, pointer.x, pointer.y, width, height);
        if (spot == Spot{Spot::Kind::Cross}) {
            windows_.close();
        } else if (spot) {
            state.press(*spot);
        }
    }
    if (!pointer.held) {
        state.dragged.reset();
    }
    mouse_page_->drag(state, pointer.x, width, height);
}

void Ui::add_collectors_page(float width, float height) {
    if (windows_.collectors_page() == OpenWindows::CollectorsPage::Mouse) {
        mouse_page_->add(sprites_, *mouse_settings_, pointer_.x, pointer_.y, width, height);
        return;
    }
    std::vector<std::string> lines;
    for (const auto& [first, count] : {ui::HelpPage::head, ui::HelpPage::pages[help_page_]}) {
        for (std::uint32_t i = 0; i < count; ++i) {
            lines.push_back(name_of(strings_with_places_, first + i));
        }
    }
    ui::HelpPage::add(sprites_, *item_frame_, lines, width, height);
}
