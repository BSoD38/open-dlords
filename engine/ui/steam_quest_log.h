#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::ui {

// The quest log of the Steam version (steam `00502770`): docs/systems/ui/quests.md#the-quest-log-of-steam.
struct SteamQuestLog {
    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/QuestLog_DL2012_GUI_V04_RM.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t title_font_number = 31;
    static constexpr std::size_t name_font_number = 32;
    static constexpr std::size_t lit_name_font_number = 38;
    static constexpr std::size_t chosen_name_font_number = 42;
    static constexpr std::size_t task_font_number = 35;
    // The numbers of the words in D6STRING.DAT.
    static constexpr std::uint32_t title_string = 5226;
    static constexpr std::uint32_t page_string = 5216;

    struct State {
        // Of all quests that the log lists, in UTF-8.
        std::span<const std::string> names;
        // Below `page_count`.
        std::size_t page = 0;
        // An index into `names`.
        std::optional<std::size_t> chosen;
        // Of the chosen quest.
        std::string_view task;
    };
    struct Spot {
        enum class Kind : std::uint8_t { Cross, PageBack, PageOn, Quest };

        Kind kind;
        // Of a quest: an index into `State::names`.
        std::size_t index = 0;

        bool operator==(const Spot&) const = default;
    };

    Texture texture;
    // One opaque white texel, for the black behind the name under the pointer.
    Texture white;
    Font title_font;
    Font name_font;
    Font lit_name_font;
    Font chosen_name_font;
    Font task_font;
    // In UTF-8.
    std::string title;
    std::string page_word;

    // The game has an empty second page for 16 quests, and this has not.
    static std::size_t page_count(std::size_t quests);
    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `lit` is what is under the pointer.
    void add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit, float screen_width,
             float screen_height) const;
    // What a press at `x`, `y` is on, in pixels of that screen.
    std::optional<Spot> pressed(const State& state, float x, float y, float screen_width, float screen_height) const;
};

} // namespace odl::ui
