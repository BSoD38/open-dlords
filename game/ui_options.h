#pragma once

#include "engine/audio/mixer.h"
#include "engine/ui/keys_page.h"
#include "engine/ui/options_page.h"
#include "engine/ui/options_screen.h"
#include "engine/ui/steam_keys_page.h"
#include "engine/ui/steam_options_frame.h"
#include "engine/ui/steam_options_page.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <set>
#include <utility>
#include <variant>

// A width and a height.
using ScreenSize = std::pair<std::uint32_t, std::uint32_t>;

// Those of the modes of the display that `window` is on.
std::set<ScreenSize> sizes_of_the_display(SDL_Window* window);

// What `Ui` keeps of the page of the settings and of that of the keys, in the look of either version.
struct SettingsPage {
    struct Collectors {
        odl::ui::OptionsPage page;
        odl::ui::OptionsScreen screen;
        odl::ui::OptionsPage::State state{};
        odl::ui::KeysPage keys;
        odl::ui::KeysPage::State keys_state{};
    };
    struct Steam {
        odl::ui::SteamOptionsPage page;
        odl::ui::SteamOptionsFrame frame;
        odl::ui::SteamOptionsPage::State state{};
        odl::ui::SteamKeysPage keys;
        odl::ui::SteamKeysPage::State keys_state{};
    };
    using Either = std::variant<Collectors, Steam>;
};

// What lets the player hear a volume that has just changed: a number in MONSOUND.DAT, and the bus of that volume.
struct VolumeSound {
    std::int32_t number;
    odl::audio::Bus bus;
};
