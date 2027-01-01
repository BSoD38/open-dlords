#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The action bar of the Steam version, at the lower edge of the screen: the weapon in use, two rows of quick slots, and
// the buttons of the windows, the bags and two modes of play (steam `004f9f90`): docs/systems/ui-quick-slots.md.
struct SteamActionBar {
    static constexpr std::size_t slots_in_a_row = 12;
    static constexpr std::size_t slot_count = 2 * slots_in_a_row;
    static constexpr std::size_t window_count = 6;
    static constexpr std::size_t bag_count = 6;
    // From the folder of the game. The first three have an alpha channel, and the pixels of pure green of the last one
    // show nothing.
    static constexpr const char* bar_file = "interface_DL2012/ActionBAR_DL2012_GUI_V07_RM.bmp";
    static constexpr const char* buttons_file = "interface_DL2012/ActionBAR_Buttons_DL2012_GUI_V07_RM.bmp";
    static constexpr const char* highlight_file = "interface_DL2012/CastTime_DL2012_GUI_V2.bmp";
    static constexpr const char* shade_file = "interface_DL2012/CoolDown_DL2012_GUI_V0.bmp";
    // The numbers of the atlas fonts: a white one and a red one.
    static constexpr std::size_t font_number = 20;
    static constexpr std::size_t red_font_number = 43;

    struct Slot {
        // Empty for a slot without an item.
        std::optional<Region> icon{};
        // How many there are, for an item that shows it.
        std::optional<int> count{};
        // The part of the wait that is left, 0 to 1.
        float wait = 0;
        bool is_usable = true;
        // For Sneak during a fight, and for a spell that touches while the target is out of reach.
        bool has_red_key = false;
    };
    struct Window {
        bool is_open = false;
        // The player has points to spend in it, or a new spell to see.
        bool has_news = false;
    };
    struct State {
        // Empty without a weapon, and while the game changes the weapon by itself.
        std::optional<Region> weapon{};
        // The first row and then the second, which is above it.
        std::array<Slot, slot_count> slots{};
        // The slot that was used a moment ago.
        std::optional<std::size_t> used{};
        // The pointer holds something that fits a slot, so that the second row shows its empty slots too.
        bool shows_empty_slots = false;
        // The equipment, the spellbook, the classes, the quests, the map and the menu.
        std::array<Window, window_count> windows{};
        // By the numbers of `SteamBags`.
        std::array<bool, bag_count> open_bags{};
        bool is_point_and_click = false;
        // The shield block mode, which point-and-click mode has.
        bool is_blocking = false;
        // The time of any clock, for the glow that comes and goes.
        float seconds = 0;
    };
    struct Press {
        enum class On : std::uint8_t { Weapon, Slot, Window, Bag, BlockMode, PointerMode };
        On on = On::Weapon;
        // Of the slot, the window or the bag.
        std::size_t number = 0;

        bool operator==(const Press&) const = default;
    };

    Texture bar;
    Texture buttons;
    Texture highlight;
    Texture shade;
    Font font;
    Font red_font;
    // The letter on the button of each window. Empty for none.
    std::array<std::string, window_count> window_keys;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `lit` is what the pointer is over, as
    // `pressed` says it.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Press>& lit, float screen_width,
             float screen_height) const;

    // What a press at `x`, `y` is on, in pixels of that screen. Nothing between the slots and the buttons.
    static std::optional<Press> pressed(const State& state, float x, float y, float screen_width, float screen_height);
};

} // namespace odl::ui
