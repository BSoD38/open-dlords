#pragma once

#include "engine/ui/pack_icon.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::ui {

// The scroll bar of the pack: which rows of its icons show.
struct PackScroll {
    int row = 0;
    // How far the skull is from the upper end of its track. It stays where the player left it within the part of the
    // track that is of its row.
    int skull = 0;
    // The seconds that each arrow stays lit after a press.
    float up_lit = 0;
    float down_lit = 0;

    // `count` is that of the icons in the list.
    void up(std::size_t count);
    void down(std::size_t count);
    void turn_the_wheel(int steps, std::size_t count);
    // The skull goes to the pointer, `y` pixels of the layout from the upper edge of the screen.
    void drag(float y, std::size_t count);
    // For a list that has become shorter.
    void fit(std::size_t count);
    void advance(float seconds);
};

// The pack of the Collector's Edition, at the right edge of the screen (1.5C `004e21f0`, `004e2070`):
// docs/systems/ui/pages-collectors.md#the-pack.
struct PackPage {
    static constexpr std::size_t tab_count = 12;
    static constexpr std::size_t shown_at_once = 15;
    static constexpr std::size_t icons_in_a_row = 3;
    // From the folder of the game. The pixels of pure green show nothing.
    static constexpr const char* page_file = "interface/inventorypage2H.bmp";
    static constexpr const char* tab_file = "interface/InventoryTabButtonSilver.bmp";
    static constexpr const char* open_tab_file = "interface/InventoryTabButtonGold.bmp";
    static constexpr const char* up_file = "interface/InvScrollUP.bmp";
    static constexpr const char* down_file = "interface/InvScrollDOWN.bmp";
    static constexpr const char* skull_file = "interface/InvScrollSKULL.bmp";
    static constexpr const char* lit_cross_file = "interface/RedXGlow.bmp";
    // The slots of the bitmap fonts.
    static constexpr std::size_t label_font_slot = 5;
    static constexpr std::size_t value_font_slot = 13;
    // The numbers of the words in D6STRING.DAT.
    static constexpr std::uint32_t gold_string = 5120;
    static constexpr std::uint32_t first_caption_string = 7200;
    static constexpr std::uint32_t first_title_string = 7250;

    struct State {
        std::size_t tab = 0;
        int gold = 0;
        // Everything that the tab lists.
        std::span<const PackIcon> icons{};
        PackScroll scroll{};
        // The player chooses an item for a lock: no tab can be opened.
        bool for_a_lock = false;
        // The quantity box is open: nothing on the page can be pressed.
        bool is_covered = false;
    };

    Texture page;
    Texture tab;
    Texture open_tab;
    Texture up;
    Texture down;
    Texture skull;
    Texture lit_cross;
    Texture white;
    Font label_font;
    Font value_font;
    // In UTF-8, by tab.
    std::string gold_word;
    std::array<std::string, tab_count> captions;
    std::array<std::string, tab_count> titles;

    struct Spot {
        enum class Kind : std::uint8_t { Cross, Up, Skull, Down, Tab, Icon };
        Kind kind;
        // The number of a tab, or the index into `State::icons`.
        std::size_t index = 0;

        bool operator==(const Spot&) const = default;
    };
    // What answers the pointer at `x`, `y`, in pixels of a screen of `screen_width` by `screen_height`.
    std::optional<Spot> under(const State& state, float x, float y, float screen_width, float screen_height) const;
    // Adds its sprites. The pointer is at `x`, `y`.
    void add(std::vector<Sprite>& sprites, const State& state, float x, float y, float screen_width,
             float screen_height) const;
    // Where the icon at `index` of `State::icons` is, in pixels of the layout.
    static Rect place_of(const State& state, std::size_t index, float screen_width, float screen_height);
};

} // namespace odl::ui
