#include "ui.h"

#include "engine/ui/collectors_canvas.h"
#include "engine/ui/steam_layout.h"

#include <imgui.h>

#include <optional>

using namespace odl;

std::optional<SDL_FPoint> Ui::cursor_place(const Play& play, VkExtent2D screen) const {
    const auto width = static_cast<float>(screen.width);
    const auto height = static_cast<float>(screen.height);
    const ui::CollectorsLayout collectors(width, height);
    const ui::SteamLayout steam(width, height);
    const auto to_collectors_screen = [&](float x, float y) {
        return SDL_FPoint{x * collectors.scale, y * collectors.scale};
    };
    const float right = collectors.width;
    const float middle = right / 2.0F;
    constexpr float halfway = ui::CollectorsLayout::height / 2.0F;

    if (settings_open_ || is_load_screen_open()) {
        return std::nullopt;
    }
    if (windows_.window() == Role::NewCharacter || is_character_page_open()) {
        return SDL_FPoint{width / 2.0F, height / 2.0F};
    }
    if (is_menu_open()) {
        return menu_.steam ? SDL_FPoint{621.0F * steam.across + steam.margin, 373.0F * steam.down}
                           : to_collectors_screen(middle + 64.0F, halfway);
    }
    if (windows_.window() == Role::MainMenu && steam_version_) {
        return SDL_FPoint{width / 2.0F, height / 2.0F + 200.0F * steam.down};
    }
    if (is_in_menu()) {
        return std::nullopt;
    }
    if (is_text_page_open()) {
        const auto texts = page_texts();
        const auto cross = text_page_->cross_place({.texts = texts, .of_item = is_item_text_open()}, width, height);
        return SDL_FPoint{cross.x + 7.0F * collectors.scale, cross.y + 26.0F * collectors.scale};
    }
    if (windows_.collectors_page() == OpenWindows::CollectorsPage::Mouse) {
        return to_collectors_screen(right * 0.75F - 100.0F, halfway);
    }
    if (is_pack_open()) {
        return is_gear_shown(play) ? to_collectors_screen(right * 0.75F - 100.0F, halfway)
                                   : to_collectors_screen(right - 48.0F, halfway);
    }
    if (play.lock() != nullptr && lock_screen_) {
        return to_collectors_screen(middle, ui::CollectorsLayout::height - 128.0F);
    }
    if (play.moon_bridge() != nullptr && moon_bridge_page_) {
        return to_collectors_screen(right * 0.75F - 100.0F, halfway);
    }
    if (play.talk() != nullptr && conversation_page_) {
        return to_collectors_screen(right - 56.0F, 379.0F);
    }
    if (!steam_version_ && !is_moon_bridge_page_open(play)) {
        return std::nullopt;
    }
    return SDL_FPoint{width / 2.0F + 150.0F * steam.across, height / 2.0F};
}

bool Ui::hides_cursor(const Play& play) const {
    return (held_icon(play) || windows_.collectors_page() == OpenWindows::CollectorsPage::Help) && !is_menu_open() &&
           windows_.box() == nullptr && !ImGui::GetIO().WantCaptureMouse;
}
