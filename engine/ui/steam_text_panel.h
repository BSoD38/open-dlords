#pragma once

#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace odl::ui {

// The panel of the Steam version for a quest that an NPC has just given (steam `00502df0`) and for the text of an item
// (steam `005030e0`): docs/systems/ui/quests.md.
struct SteamTextPanel {
    // From the folder of the game. It has an alpha channel.
    static constexpr const char* texture_file = "interface_DL2012/QuestPopup_DL2012_GUI_V05_RM.bmp";
    // The numbers of the atlas fonts.
    static constexpr std::size_t title_font_number = 31;
    static constexpr std::size_t name_font_number = 42;
    static constexpr std::size_t task_font_number = 35;
    static constexpr std::size_t text_font_number = 34;
    // The number of `new_quest_title` in D6STRING.DAT.
    static constexpr std::uint32_t new_quest_string = 5227;

    enum class Spot : std::uint8_t { Panel, Cross };

    Texture texture;
    Font title_font;
    Font name_font;
    Font task_font;
    Font text_font;
    // In UTF-8.
    std::string new_quest_title;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels. `lit` is what is under the pointer.
    void add_quest(std::vector<Sprite>& sprites, std::string_view name, std::string_view task,
                   std::optional<Spot> lit, float screen_width, float screen_height) const;
    // `text` has its markers.
    void add_item(std::vector<Sprite>& sprites, std::string_view text, std::optional<Spot> lit, float screen_width,
                  float screen_height) const;

    // What is at `x`, `y`, in pixels of that screen.
    static std::optional<Spot> under(float x, float y, float screen_width, float screen_height);
};

} // namespace odl::ui
