#pragma once

#include "engine/data/save_files.h"
#include "engine/formats/image.h"
#include "engine/ui/game_menu.h"
#include "engine/ui/load_screen.h"
#include "engine/ui/name_box.h"
#include "engine/ui/sprite.h"
#include "engine/ui/steam_game_menu.h"
#include "engine/ui/steam_name_box.h"
#include "engine/ui/typed_name.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>

// What a key does to a name that the player types.
std::optional<odl::ui::TypedName::Key> name_key_of(const SDL_KeyboardEvent& key);

// When a game was saved, as the menu of the Collector's Edition has it (1.5C `0052bf80`). `strings` are those of
// D6STRING.DAT with the places for their values.
std::string date_of(const SDL_DateTime& time, const std::map<std::uint32_t, std::string>& strings);

// The texts of a saved game in Steam's menu (steam `00505850`, `00505350`). `strings` are as above. `is_new` is for the
// game that would be saved.
odl::ui::SteamGameMenu::Row row_of(const odl::data::SaveSummary& save,
                                   const std::map<std::uint32_t, std::string>& strings);
odl::ui::SteamGameMenu::Preview preview_of(const odl::data::SaveSummary& save, bool is_new,
                                           const std::map<std::uint32_t, std::string>& strings);

// What `Ui` keeps of the menu in play and of the screens that load a game.
struct Menu {
    struct Collectors {
        odl::ui::GameMenu menu;
        odl::ui::NameBox box;
        odl::ui::GameMenu::State state{};
        // By slot. One that has shown no picture yet has no size.
        std::array<odl::ui::Texture, odl::ui::GameMenu::slot_count> pictures{};
    };

    struct Steam {
        odl::ui::SteamGameMenu menu;
        odl::ui::SteamNameBox box;
        // Has a row for each of `Ui::saves_`.
        odl::ui::SteamGameMenu::State state{};
        // What the next saved game would be. Its name is the tag.
        odl::data::SaveSummary next{};
        // The saved game that the preview is of, and its picture, which has no size before the first one.
        std::optional<odl::data::SaveSlot> previewed{};
        odl::ui::Texture picture{};
    };

    struct LoadScreen {
        odl::ui::LoadScreen screen;
        odl::ui::LoadScreen::State state{};
        // As above.
        std::array<odl::ui::Texture, odl::ui::SaveSlots::count> pictures{};
    };

    // There when the Collector's Edition's part shows the list to load a game from.
    std::optional<LoadScreen> load_screen;
    // There when the Collector's Edition's part shows the saved games.
    std::optional<Collectors> collectors;
    // There when Steam's part does.
    std::optional<Steam> steam;
    // While the naming box is open.
    std::optional<odl::ui::TypedName> typed;
    // Of the scene, from when the menu opened.
    std::optional<odl::formats::Image> screenshot;
};
