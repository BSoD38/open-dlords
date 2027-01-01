#pragma once

#include "engine/ui/collectors_canvas.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace odl::ui {

// What the two pages of the options of the Collector's Edition share: the backdrop, the buttons and three lines of text
// below them (1.5C `00435840`): docs/systems/ui/options.md#the-screen-of-the-collectors-edition.
struct OptionsScreen {
    enum Page : std::size_t { Settings, Keys };
    static constexpr std::size_t page_count = 2;
    // `More` is on the settings alone, and not in the original: it leads to the settings of this engine.
    enum class Button : std::uint8_t { OtherPage, Defaults, Exit, More };
    // The button that opens the keys, the one that opens the settings, then the other two.
    static constexpr std::size_t button_art_count = 4;
    static constexpr std::size_t line_count = 3;
    // From the folder of the game. The backdrop is opaque, and on the buttons the pixels of pure green show nothing.
    static constexpr const char* backdrop_file = "savegfx/dl_blank.bmp";
    static constexpr std::array<const char*, button_art_count> button_files{
        "savegfx/conf_keybd.bmp", "savegfx/conf_settings.bmp", "savegfx/conf_defaults.bmp", "savegfx/sr_exit.bmp"};
    // The slots of the bitmap fonts.
    static constexpr std::size_t title_font_slot = 7;
    static constexpr std::size_t label_font_slot = 6;
    static constexpr std::size_t value_font_slot = 1;
    static constexpr std::size_t word_font_slot = 5;
    // The numbers in D6STRING.DAT.
    static constexpr std::array<std::uint32_t, button_art_count> word_strings{4044, 4045, 4043, 4052};
    static constexpr std::array<std::array<std::uint32_t, line_count>, page_count> line_strings{
        {{4034, 4035, 4036}, {4037, 4038, 4039}}};
    // The sound of every button, arrow and field, by its number in MONSOUND.DAT.
    static constexpr std::int32_t click_sound = 23;

    Texture backdrop;
    // One opaque white texel.
    Texture white;
    std::array<Texture, button_art_count> buttons;
    Font title_font;
    Font label_font;
    Font value_font;
    Font word_font;
    // In UTF-8.
    std::array<std::string, button_art_count> words;
    std::string more_word;
    std::array<std::array<std::string, line_count>, page_count> lines;

    // What a click at `x`, `y` is on, in pixels of the screen.
    static std::optional<Button> pressed(const CollectorsScreen& screen, Page page, float x, float y);
    // `note`, in UTF-8, takes the place of the last line unless it is empty.
    void add(std::vector<Sprite>& sprites, const CollectorsScreen& screen, Page page,
             std::string_view note = {}) const;
};

} // namespace odl::ui
