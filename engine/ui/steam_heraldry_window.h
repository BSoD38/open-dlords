#pragma once

#include "engine/ui/item_frame.h"
#include "engine/ui/sprite.h"
#include "engine/ui/steam_classes.h"
#include "engine/ui/steam_game_menu.h"
#include "engine/ui/steam_text_panel.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::ui {

// The window of the Steam version in which the player chooses a heraldry (steam `00503430`):
// docs/systems/ui/new-character.md#the-choice-of-a-heraldry-in-play.
struct SteamHeraldryWindow {
    // From the folder of the game. All have an alpha channel.
    static constexpr const char* texture_file = SteamTextPanel::texture_file;
    static constexpr const char* icons_file = SteamClasses::heraldry_file;
    static constexpr const char* button_file = SteamGameMenu::button_file;
    // The number of the atlas font, and the fonts of `SteamItemFrame` that the other texts have.
    static constexpr std::size_t title_font_number = 31;
    static constexpr FrameLine::Style hint_font_style = FrameLine::Gold;
    static constexpr FrameLine::Style word_font_style = FrameLine::GoldTitle;
    static constexpr FrameLine::Style lit_word_font_style = FrameLine::Title;
    // The numbers of the words in D6STRING.DAT.
    static constexpr std::uint32_t title_string = 5258;
    static constexpr std::uint32_t done_string = 5259;
    static constexpr std::uint32_t hint_string = 5260;

    struct State {
        // The numbers of the heraldries to choose from, in increasing order, and the one that `Done` takes.
        std::span<const std::uint8_t> offered;
        std::uint8_t chosen = 0;
    };

    // Something in the window that the pointer can be on. `Window` is the rest of it.
    struct Spot {
        enum class Kind : std::uint8_t { Window, Heraldry, Done };
        Kind kind;
        // That of the heraldry.
        std::uint8_t number = 0;

        bool operator==(const Spot&) const = default;
    };

    Texture texture;
    Texture icons;
    Texture button;
    Font title_font;
    // In UTF-8.
    std::string title;
    std::string hint;
    std::string done_word;
    // By heraldry number. The first line about each is its name.
    std::vector<std::vector<std::string>> about;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels, and in `frame` the text of the heraldry
    // that `lit` names.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
             const SteamItemFrame& frame, float screen_width, float screen_height) const;

    // What is at `x`, `y`, in pixels of that screen. Nothing outside the window.
    static std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height);
};

} // namespace odl::ui
