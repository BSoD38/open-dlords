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
    const auto on_collectors = [&](float x, float y) { return SDL_FPoint{x * collectors.scale, y * collectors.scale}; };
    const float right = collectors.width;
    const float middle = right / 2.0F;
    constexpr float halfway = ui::CollectorsLayout::height / 2.0F;

    if (settings_open_ || shows_load_screen()) {
        return std::nullopt;
    }
    if (windows_.window() == Role::NewCharacter || shows_character_page()) {
        return SDL_FPoint{width / 2.0F, height / 2.0F};
    }
    if (shows_menu()) {
        return menu_.steam ? SDL_FPoint{621.0F * steam.across + steam.margin, 373.0F * steam.down}
                           : on_collectors(middle + 64.0F, halfway);
    }
    if (windows_.window() == Role::MainMenu && steam_version_) {
        return SDL_FPoint{width / 2.0F, height / 2.0F + 200.0F * steam.down};
    }
    if (in_the_menu()) {
        return std::nullopt;
    }
    if (shows_text_page()) {
        const auto texts = texts_of_the_page();
        const auto cross = text_page_->cross_place({.texts = texts, .of_item = shows_item_text()}, width, height);
        return SDL_FPoint{cross.x + 7.0F * collectors.scale, cross.y + 26.0F * collectors.scale};
    }
    if (windows_.collectors_page() == OpenWindows::CollectorsPage::Mouse) {
        return on_collectors(right * 0.75F - 100.0F, halfway);
    }
    if (shows_pack()) {
        return shows_gear(play) ? on_collectors(right * 0.75F - 100.0F, halfway)
                                : on_collectors(right - 48.0F, halfway);
    }
    if (play.lock() != nullptr && lock_screen_) {
        return on_collectors(middle, ui::CollectorsLayout::height - 128.0F);
    }
    if (play.talk() != nullptr && conversation_page_) {
        return on_collectors(right - 56.0F, 379.0F);
    }
    if (!steam_version_) {
        return std::nullopt;
    }
    return SDL_FPoint{width / 2.0F + 150.0F * steam.across, height / 2.0F};
}

bool Ui::hides_the_cursor(const Play& play) const {
    return (held_icon(play) || windows_.collectors_page() == OpenWindows::CollectorsPage::Help) && !shows_menu() &&
           windows_.box() == nullptr && !ImGui::GetIO().WantCaptureMouse;
}
