#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>

namespace odl::ui {

// What the bars and the buttons of the main menus of both versions lead to. The first four lead to another list of the
// menu, and the menu opens that list itself.
enum class MainMenuEntry : std::uint8_t {
    MainList,
    Singleplayer,
    Multiplayer,
    Internet,
    NewGame,
    LoadGame,
    Options,
    Tutorial,
    Exit,
    Lan,
    DirectIp,
    GameSpy,
    SteamLobby,
};

using MainMenuEntries = std::set<MainMenuEntry>;
// In UTF-8.
using MainMenuWords = std::map<MainMenuEntry, std::string>;

// The number in D6STRING.DAT of the word of an entry.
struct MainMenuString {
    MainMenuEntry entry;
    std::uint32_t number;
};

} // namespace odl::ui
