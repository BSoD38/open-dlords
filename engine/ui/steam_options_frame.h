#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/steam_game_menu.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// What the two pages of the options of the Steam version share (steam `005073c0`):
// docs/systems/ui/options.md#the-screen-of-steam.
struct SteamOptionsFrame {
    // From the folder of the game. The first is opaque, and the second has an alpha channel.
    static constexpr const char* backdrop_file = SteamGameMenu::backdrop_file;
    static constexpr const char* button_file = SteamGameMenu::button_file;
    // The numbers of the atlas fonts.
    static constexpr std::size_t title_font_number = 41;
    static constexpr std::size_t heading_font_number = 38;
    static constexpr std::size_t label_font_number = 33;
    static constexpr std::size_t value_font_number = 34;
    static constexpr std::size_t word_font_number = SteamGameMenu::word_font_number;
    static constexpr std::size_t lit_word_font_number = SteamGameMenu::lit_word_font_number;
    // The sound of an arrow and of the field of a key, in MONSOUND.DAT.
    static constexpr std::int32_t click_sound = 23;

    enum class Page : std::uint8_t { Settings, Keys };
    // `More` is on the settings alone, and not in the original: it leads to the settings of this engine.
    enum class Button : std::uint8_t { OtherPage, Defaults, MainMenu, More };

    // The numbers in D6STRING.DAT. The titles are by `Page`.
    static constexpr std::array<std::uint32_t, 2> title_strings{4045, 4044};
    static constexpr std::uint32_t defaults_string = 4043;
    static constexpr std::uint32_t main_menu_string = 4054;

    Texture backdrop;
    Texture button_texture;
    // One opaque white texel.
    Texture white;
    Font title_font;
    Font heading_font;
    Font label_font;
    Font value_font;
    Font word_font;
    Font lit_word_font;
    // In UTF-8. The title of a page is also the word of the button that leads to it.
    std::array<std::string, 2> titles;
    std::string defaults_word;
    std::string main_menu_word;
    std::string more_word;
    // Otherwise the word of `Button::OtherPage` is grey.
    bool has_other_page = true;

    // The button at `across`, `down`, in pixels of Steam's layout.
    static std::optional<Button> button_at(Page page, float across, float down);
    // Adds the backdrop and the title.
    void add(std::vector<Sprite>& sprites, Page page, float screen_width, float screen_height) const;
    void add_buttons(std::vector<Sprite>& sprites, Page page, std::optional<Button> lit, float screen_width,
                     float screen_height) const;
};

} // namespace odl::ui
