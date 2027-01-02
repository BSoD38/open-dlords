#pragma once

#include "engine/ui/main_menu_entry.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The main menu of the Collector's Edition: a portcullis, and four bars that slide out in front of it (1.5C
// `00448400`): docs/systems/ui/main-menu.md#the-main-menu-of-the-collectors-edition.
struct MainMenu {
    static constexpr std::size_t bar_count = 4;
    // The bars follow from `FirstBar` on.
    enum Animation : std::size_t { Portcullis, LeftFire, RightFire, FirstBar };
    static constexpr std::size_t animation_count = FirstBar + bar_count;
    static constexpr std::array<std::size_t, animation_count> frame_counts{17, 32, 32, 15, 15, 15, 15};
    // From the folder of the game. Nothing in these files is transparent.
    static constexpr const char* backdrop_file = "mainmenu/DL_MAIN.bmp";
    static std::string frame_file(std::size_t animation, std::size_t frame);
    // The slots of the bitmap fonts.
    static constexpr std::size_t word_font_slot = 0;
    static constexpr std::size_t version_font_slot = 13;
    static constexpr std::array<MainMenuString, 11> strings{{{MainMenuEntry::Singleplayer, 2000},
                                                             {MainMenuEntry::Multiplayer, 2001},
                                                             {MainMenuEntry::Options, 2002},
                                                             {MainMenuEntry::Exit, 2003},
                                                             {MainMenuEntry::NewGame, 2004},
                                                             {MainMenuEntry::LoadGame, 2005},
                                                             {MainMenuEntry::MainList, 2006},
                                                             {MainMenuEntry::Lan, 2007},
                                                             {MainMenuEntry::Internet, 2008},
                                                             {MainMenuEntry::GameSpy, 2009},
                                                             {MainMenuEntry::DirectIp, 2011}}};
    // The numbers of the sounds in MONSOUND.DAT.
    static constexpr std::int32_t portcullis_move_sound = 400;
    static constexpr std::int32_t portcullis_stop_sound = 401;
    static constexpr std::int32_t bars_in_sound = 413;
    static constexpr std::int32_t bars_out_sound = 414;

    struct State {
        enum class Stage : std::uint8_t {
            PortcullisFalls,
            BarsOut,
            NeedsClick,
            BarsIn,
            PortcullisRises,
            Exits,
            Closed
        };

        // These are grey and answer nothing.
        MainMenuEntries unavailable{};
        // The entry that led to the list on the bars.
        MainMenuEntry list = MainMenuEntry::MainList;
        Stage stage = Stage::PortcullisFalls;
        float seconds_in_stage = 0;
        float seconds_of_fire = 0;
        // The player has clicked it, and the menu is on its way there.
        std::optional<MainMenuEntry> clicked{};
        // What the menu has closed for.
        std::optional<MainMenuEntry> chosen{};
        // The numbers of the sounds to start now. The caller empties it.
        std::vector<std::int32_t> sounds{portcullis_move_sound};

        // Does what a click on `entry` asks for, while the menu waits for one.
        void choose(MainMenuEntry entry);
        void advance(float seconds);

    private:
        void end_stage();
    };

    Texture backdrop;
    // One opaque white texel.
    Texture white;
    // By `Animation`, and then by frame.
    std::array<std::vector<Region>, animation_count> animations;
    Font word_font;
    Font version_font;
    // Of every entry in `strings`.
    MainMenuWords words;
    // The name and the version of the program, in UTF-8. Nothing shows for an empty one.
    std::string version;

    // What a click at `x`, `y` is on, in pixels of a screen of `screen_width` by `screen_height`. Nothing while the
    // bars move.
    static std::optional<MainMenuEntry> pressed(const State& state, float x, float y, float screen_width,
                                                float screen_height);
    void add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const;
};

} // namespace odl::ui
