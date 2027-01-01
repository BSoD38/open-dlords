#pragma once

#include "engine/ui/item_frame.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The equipment window of the Steam version, at the left of the screen: the numbers of the player and what it wears,
// and arrows to raise its attributes while it has points for them (steam `00500640`, `004ff950`):
// docs/systems/ui/pages-steam.md.
struct SteamEquipment {
    static constexpr std::size_t attribute_count = 6;
    static constexpr std::size_t number_count = 6;
    static constexpr std::size_t slot_count = 14;
    // From the folder of the game. It has an alpha channel. The square around a slot is that of `SteamBags`.
    static constexpr const char* texture_file = "interface_DL2012/EquipPage_DL2012_GUI_V05_RM.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t name_font_number = 32;
    static constexpr std::size_t level_font_number = 37;
    static constexpr std::size_t label_font_number = 33;
    static constexpr std::size_t value_font_number = 34;
    static constexpr std::size_t attribute_font_number = 36;

    // What the image of the player covers, in pixels of Steam's layout: the window and 50 below it, as the longest
    // weapon of a zaur ends below the window. The feet are in the middle of the window.
    static constexpr Rect figure_area{16.0F, 152.0F, 500.0F, 648.0F};

    enum Word : std::size_t { Health, Mana, Armour, Experience, Points };
    static constexpr std::size_t word_count = 5;
    // The numbers of the words in D6STRING.DAT, and that of the first of each list.
    static constexpr std::array<std::uint32_t, word_count> word_strings{5127, 5239, 5114, 5107, 5211};
    static constexpr std::uint32_t first_attribute_string = 1100;
    static constexpr std::uint32_t first_number_string = 8100;
    // Five strings for each attribute and four for each number, of which those up to an empty one count.
    static constexpr std::uint32_t first_attribute_description = 8200;
    static constexpr std::uint32_t first_number_description = 8800;

    // What the window shows of the player.
    struct State {
        struct Attribute {
            // With the gear and with the points that are put in.
            int value = 0;
            int put_in = 0;
        };

        // The lines at the head.
        std::array<std::string, 2> heading;
        std::array<Attribute, attribute_count> attributes{};
        // How many are left. Empty in a window that opened without any, which has the numbers of the fight instead.
        std::optional<int> points;
        std::array<std::string, number_count> numbers{};
        int hit_points = 0;
        int max_hit_points = 0;
        int mana = 0;
        int max_mana = 0;
        int armour = 0;
        int experience = 0;
        // By slot, from the helmet on. Empty for a slot without an item.
        std::array<std::optional<Region>, slot_count> icons{};
    };

    // Something in the window that the pointer can be on.
    struct Spot {
        // `Window` is a place without anything. An arrow is there only while it has a point to move.
        enum class Kind : std::uint8_t { Window, Cross, Slot, Attribute, ArrowDown, ArrowUp, Number };
        Kind kind = Kind::Window;
        // Of the slot from the helmet on, of the attribute, or of the number.
        std::size_t number = 0;

        bool operator==(const Spot&) const = default;
    };

    Texture texture;
    Texture highlight;
    Font name_font;
    Font level_font;
    Font label_font;
    Font value_font;
    Font attribute_font;
    // In UTF-8.
    std::array<std::string, word_count> words;
    std::array<std::string, attribute_count> attributes;
    std::array<std::string, number_count> numbers;
    // The first line of each is its title.
    std::array<std::vector<std::string>, attribute_count> about_attributes;
    std::array<std::vector<std::string>, number_count> about_numbers;
    // The player. Without a size until its image is taken.
    Texture figure;

    // The place of a slot in pixels of Steam's layout.
    static Rect slot_place(std::size_t slot);

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `lit` is what the pointer is over.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit, float screen_width,
             float screen_height) const;

    // Adds what the window says of the attribute or the number `spot`, in `frame`.
    void describe(std::vector<Sprite>& sprites, const Spot& spot, const SteamItemFrame& frame, float screen_width,
                  float screen_height) const;

    // What is at `x`, `y`, in pixels of that screen. Nothing beside the window.
    static std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height);
};

} // namespace odl::ui
