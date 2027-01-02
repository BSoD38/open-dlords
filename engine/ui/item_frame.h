#pragma once

#include "engine/ui/collectors_canvas.h"
#include "engine/ui/sprite.h"
#include "engine/ui/steam_layout.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The frame that describes what is under the pointer, an item, an attribute or a skill:
// docs/systems/ui/item-description.md.
namespace odl::ui {

struct FrameLine {
    // The font of the Steam version, by the colour of its glyphs. The first line of a frame has one of the titles. The
    // Collector's Edition has one font for all.
    enum Style : std::uint8_t {
        Title,
        GreyTitle,
        GreenTitle,
        BlueTitle,
        PurpleTitle,
        GoldTitle,
        Plain,
        Gold,
        Green,
        Red,
    };
    static constexpr std::size_t style_count = 10;

    // In UTF-8. It has to last until the frame is added.
    std::string_view text;
    Style style = Plain;
    // The Steam version gives each word of the other lines a capital.
    bool is_verbatim = false;
};

// The frame of the Collector's Edition (1.5C `004e1010`, `004e65b0`).
struct ItemFrame {
    enum Piece : std::size_t {
        UpperLeft,
        Top,
        UpperRight,
        Right,
        LowerRight,
        Left,
        LowerLeft,
        Bottom,
        TitlePlate,
        CostBar,
    };
    static constexpr std::size_t piece_count = 10;
    // From the folder of the game, by `Piece`. The pixels of pure green show nothing.
    static constexpr std::array<const char*, piece_count> files{
        "interface/textULcorner.bmp", "interface/texttopbar.bmp",   "interface/textURcorner.bmp",
        "interface/textrightbar.bmp", "interface/textBRcorner.bmp", "interface/textleftbar.bmp",
        "interface/textBLcorner.bmp", "interface/textbotbar.bmp",   "interface/titlebar.bmp",
        "interface/advcostbar.bmp"};
    // The slots of the bitmap fonts.
    static constexpr std::size_t text_font_slot = 13;
    static constexpr std::size_t cost_font_slot = 5;
    // The number of `cost_word` in D6STRING.DAT.
    static constexpr std::uint32_t cost_string = 5104;

    std::array<Texture, piece_count> pieces{};
    // One opaque white texel, for the black behind the text.
    Texture white;
    Font text_font;
    Font cost_font;
    std::string cost_word;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `x`, `y` is the upper left corner in
    // pixels of the layout, which is 600 high. A negative `x` is the place of the right edge instead, from the left
    // edge of the screen. The frame moves as far as it has to to stay on the screen. `cost` is what raising the
    // attribute or the skill costs, 0 for a frame without the bar for it.
    void add(std::vector<Sprite>& sprites, std::span<const FrameLine> lines, float x, float y, float screen_width,
             float screen_height, int cost = 0) const;
    // Adds the frame alone around `place`, in pixels of the layout, with `title` on its plate (1.5C `004e65b0`), and no
    // plate for an empty title.
    // `alpha` is that of the black behind the text.
    void add_frame(const CollectorsCanvas& canvas, const Rect& place, std::string_view title, float alpha) const;
};

// Adds the frame of the Steam version around `place`, in pixels of the layout, with black behind it (steam `004f83e0`).
// `texture` is that of `SteamItemFrame`, and `white` one opaque white texel.
void add_steam_frame(std::vector<Sprite>& sprites, const SteamLayout& layout, const Texture& texture,
                     const Texture& white, const Rect& place);

// The frame of the Steam version with its lines (steam `004f8970`).
struct SteamItemFrame {
    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/DL2012_InfoFrame_GUI_V03_RM.bmp";
    // The numbers of the atlas fonts, by `FrameLine::Style`.
    static constexpr std::array<std::size_t, FrameLine::style_count> font_numbers{38, 48, 44, 45, 46,
                                                                                  47, 34, 33, 36, 49};

    Texture texture;
    // One opaque white texel, for the black behind the text.
    Texture white;
    std::array<Font, FrameLine::style_count> fonts;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `x`, `y` is the upper left corner in
    // pixels of the layout of 1,280 by 1,024. A negative `x` or `y` is the place of the right or the lower edge
    // instead. The frame moves as far as it has to to stay 8 inside the layout.
    void add(std::vector<Sprite>& sprites, std::span<const FrameLine> lines, float x, float y, float screen_width,
             float screen_height) const;
};

} // namespace odl::ui
