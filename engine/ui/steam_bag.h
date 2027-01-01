#pragma once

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

// The bags of the Steam version, which stand on each other at the right of the screen in the order in which they were
// opened (steam `004ff130`, `004fec20`): docs/systems/ui/pages-steam.md.
struct SteamBags {
    static constexpr std::size_t bag_count = 6;
    static constexpr std::size_t slot_count = 20;
    // From the folder of the game. All three have an alpha channel. The second has the square around what the pointer
    // is over, and the third what is on the pointer while it mends.
    static constexpr const char* texture_file = "interface_DL2012/Inventory_DL2012_GUI_V04_RM.bmp";
    static constexpr const char* highlight_file = "interface_DL2012/CastTime_DL2012_GUI_V2.bmp";
    static constexpr const char* mending_file = "interface_DL2012/ShopPage_DL2012_GUI_V03_RM.bmp";
    static constexpr Rect mending_source{124.0F, 707.0F, 44.0F, 41.0F};
    // The numbers of the atlas fonts.
    static constexpr std::size_t title_font_number = 31;
    static constexpr std::size_t gold_font_number = 34;
    static constexpr std::size_t count_font_number = 20;
    // The numbers in D6STRING.DAT.
    static constexpr std::uint32_t first_title_string = 5195;
    static constexpr std::uint32_t gold_string = 5120;

    struct Slot {
        // Empty for a slot without an item.
        std::optional<Region> icon{};
        // How many there are, for an item that shows it.
        std::optional<int> count{};
    };
    struct Bag {
        // From 0.
        std::size_t number = 0;
        std::array<Slot, slot_count> slots{};
    };
    struct Press {
        // `Bag` is a place without a slot, which does nothing.
        enum class On : std::uint8_t { Bag, Slot, Cross };
        On on = On::Bag;
        std::size_t bag = 0;
        std::size_t slot = 0;

        bool operator==(const Press&) const = default;
    };

    Texture texture;
    Texture highlight;
    Texture mending;
    Font title_font;
    Font gold_font;
    Font count_font;
    // In UTF-8.
    std::array<std::string, bag_count> titles;
    std::string gold_word;

    // The place of slot `slot` of the bag that was opened after `opened_before` others, in pixels of Steam's layout.
    static Rect slot_place(std::size_t opened_before, std::size_t slot);

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `bags` are in the order in which they
    // were opened, and the first has `gold` under it. `lit` is what the pointer is over, as `pressed` says it.
    void add(std::vector<Sprite>& sprites, std::span<const Bag> bags, int gold, const std::optional<Press>& lit,
             float screen_width, float screen_height) const;

    // What a press at `x`, `y` is on, in pixels of that screen, with the numbers of the bags in the order in which they
    // were opened. Nothing beside the bags.
    static std::optional<Press> pressed(std::span<const std::size_t> bags, float x, float y, float screen_width,
                                        float screen_height);
};

// Adds what the pointer at `x`, `y` holds, with its top left corner there, in pixels of the screen.
void add_on_the_pointer(std::vector<Sprite>& sprites, const Region& held, float x, float y, float screen_width,
                        float screen_height);

} // namespace odl::ui
