#pragma once

#include "engine/ui/character_page.h"
#include "engine/ui/item_frame.h"
#include "engine/ui/sprite.h"
#include "engine/ui/status_bar.h"
#include "engine/ui/text.h"
#include "engine/ui/typed_name.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// The screen of the Collector's Edition where the player makes a new character, step by step between the two halves of
// the character page (1.5C `004da510`, drawn by `004d9070`):
// docs/systems/ui/new-character.md#the-screen-of-the-collectors-edition.
struct NewCharacterPages {
    enum class Step : std::uint8_t { LastHero, Looks, Points, Heraldry, Name, Result };
    static constexpr std::size_t step_count = 6;
    // In the order of their places.
    enum Button : std::size_t { GoBack, Continue, Play, MakeNew, Exit };
    static constexpr std::size_t button_count = 5;
    // What the arrows choose, from the top.
    enum Row : std::size_t { Race, Class, Hand, Skin, HairStyle, HairColour };
    static constexpr std::size_t row_count = 6;
    static constexpr std::size_t arrow_glow_frames = 8;

    // From the folder of the game. The arrows have every pixel, and the others have the pixels of pure green for what
    // shows nothing.
    static constexpr const char* middle_file = "interface/PCCREATEBOX_03.bmp";
    static constexpr const char* button_file = "interface/CreatePCButton.bmp";
    static constexpr const char* left_arrow_file = "interface/STAT_LARROW.bmp";
    static constexpr const char* right_arrow_file = "interface/STAT_RARROW.bmp";
    static std::string arrow_glow_file(std::size_t frame);

    // The numbers in D6STRING.DAT, by `Button` and by `Row`.
    static constexpr std::array<std::uint32_t, button_count> button_strings{7000, 7001, 7003, 7004, 7005};
    static constexpr std::array<std::uint32_t, row_count> row_strings{5121, 5122, 5171, 5124, 5125, 5126};
    static constexpr std::uint32_t right_handed_string = 5172;
    // The first line of the help of each step but the first, which has none. An empty string ends it.
    static constexpr std::array<std::uint32_t, step_count> help_strings{0, 7100, 7104, 7108, 7111, 7115};
    static constexpr float max_name_width = 120.0F;

    struct Figure {
        std::uint8_t race = 0;
        bool is_female = false;
    };
    // In the order in which the arrows go through them.
    static constexpr std::array<Figure, 9> figures{
        {{0, false}, {0, true}, {4, false}, {2, false}, {3, false}, {1, false}, {1, true}, {5, false}, {6, false}}};

    struct State {
        Step step = Step::LastHero;
        // Whether the first step shows a hero that can play.
        bool has_last_hero = false;
        CharacterPage::State hero{};
        StatusBar::Player bar{};
        bool is_right_handed = false;
        bool has_hair = true;
        // What `Step::Heraldry` offers, in increasing order.
        std::vector<std::uint8_t> heraldries{};
        // There in `Step::Name`.
        const TypedName* typed = nullptr;
    };

    // Something that answers a press, or has a text about it.
    struct Spot {
        enum class Kind : std::uint8_t { Button, Previous, Next, Heraldry, Page };
        Kind kind = Kind::Button;
        // Of the `Button`, the `Row` or the heraldry.
        std::size_t number = 0;
        // What it is on the two halves, for `Page`.
        CharacterPage::Spot on_page{};

        bool operator==(const Spot&) const = default;
    };

    // The two halves, with the glow and the sparks.
    CharacterPage page;
    StatusBar status_bar;
    Texture middle;
    Texture button;
    Texture left_arrow;
    Texture right_arrow;
    std::array<Texture, arrow_glow_frames> arrow_glow{};
    // One opaque white texel.
    Texture white;
    // In UTF-8.
    std::array<std::string, button_count> buttons;
    std::array<std::string, row_count> rows;
    std::string right_handed;
    std::array<std::vector<std::string>, step_count> help;

    // What is at `x`, `y`, in pixels of a screen of `screen_width` by `screen_height`.
    std::optional<Spot> under(const State& state, float x, float y, float screen_width, float screen_height) const;
    // What a press of the left mouse button there asks for.
    std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height) const;

    // Adds the sprites that lie over the hero, with the text about `lit` in `frame`. `seconds` is the time that the
    // status bar runs by.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit, const ItemFrame& frame,
             double seconds, float screen_width, float screen_height) const;

    // Throws sparks from an arrow, an attribute or a skill that was pressed.
    void throw_sparks(const Spot& pressed, const State& state, float screen_width, float screen_height);
};

} // namespace odl::ui
