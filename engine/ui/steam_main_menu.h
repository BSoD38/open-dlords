#pragma once

#include "engine/ui/main_menu_entry.h"
#include "engine/ui/sprite.h"
#include "engine/ui/steam_game_menu.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The main menu of the Steam version (steam `0045a210`, drawn by `00459f40`):
// docs/systems/ui/main-menu.md#the-main-menu-of-steam.
struct SteamMainMenu {
    // From the folder of the game. The first is opaque, and the second has an alpha channel.
    static constexpr const char* backdrop_file = SteamGameMenu::backdrop_file;
    static constexpr const char* texture_file = SteamGameMenu::button_file;
    // The numbers of the atlas fonts.
    static constexpr std::size_t word_font_number = 47;
    static constexpr std::size_t lit_word_font_number = 38;
    static constexpr std::size_t version_font_number = 37;
    static constexpr std::array<MainMenuString, 10> strings{{{MainMenuEntry::NewGame, 2004},
                                                             {MainMenuEntry::LoadGame, 2005},
                                                             {MainMenuEntry::Multiplayer, 2001},
                                                             {MainMenuEntry::Options, 2002},
                                                             {MainMenuEntry::Tutorial, 2011},
                                                             {MainMenuEntry::Exit, 2003},
                                                             {MainMenuEntry::Lan, 2006},
                                                             {MainMenuEntry::DirectIp, 2007},
                                                             {MainMenuEntry::SteamLobby, 2012},
                                                             {MainMenuEntry::MainList, 2009}}};

    struct State {
        // These are grey and answer nothing.
        MainMenuEntries unavailable{};
        // The entry that led to the list on the buttons.
        MainMenuEntry list = MainMenuEntry::MainList;
        // What the menu has closed for.
        std::optional<MainMenuEntry> chosen{};

        // Does what a click on `entry` asks for.
        void choose(MainMenuEntry entry);
    };

    Texture backdrop;
    Texture texture;
    // One opaque white texel.
    Texture white;
    Font word_font;
    Font lit_word_font;
    Font version_font;
    // Of every entry in `strings`.
    MainMenuWords words;
    // The name and the version of the program, in UTF-8. Nothing shows for an empty one.
    std::string version;

    // What the pointer at `x`, `y` is on, in pixels of a screen of `screen_width` by `screen_height`.
    static std::optional<MainMenuEntry> pressed(const State& state, float x, float y, float screen_width,
                                                float screen_height);
    // `lit` is what the pointer is on, as `pressed` says it.
    void add(std::vector<Sprite>& sprites, const State& state, std::optional<MainMenuEntry> lit, float screen_width,
             float screen_height) const;
};

} // namespace odl::ui
