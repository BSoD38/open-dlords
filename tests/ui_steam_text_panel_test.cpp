#include <doctest/doctest.h>

#include "engine/ui/steam_text_panel.h"
#include "ui_sprites.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Sprite;
using ui::SteamTextPanel;
using Spot = SteamTextPanel::Spot;

namespace {

constexpr std::uint32_t art = 1;

// Invented widths. In the fonts of the task and of an item 37 letters are as wide as a line.
SteamTextPanel made_panel() {
    return {.texture = {art, 512.0F, 512.0F},
            .title_font = font_of(2, 9.0F),
            .name_font = font_of(3, 7.0F),
            .task_font = font_of(4, 10.0F),
            .text_font = font_of(5, 10.0F),
            .new_quest_title = "A NEW TASK"};
}

const Sprite panel{art, {0, 0, 448, 323}, {416, 241, 448, 323}, Filter::Linear};
const Sprite lit_cross{art, {5, 378, 17, 17}, {823, 249, 17, 17}, Filter::Linear};

} // namespace

TEST_CASE("Steam's panel has a new quest with its name and its task, and a cross that is lit under the pointer") {
    const auto made = made_panel();
    std::vector<Sprite> sprites;
    made.add_quest(sprites, "the lost hammer", "Find the hammer that the smith has lost", Spot::Panel, 1280, 1024);
    CHECK(with_texture(sprites, art) == std::vector{panel});
    CHECK(shows(sprites, made.title_font, "A New Task", 639 - 45, 260));
    CHECK(shows(sprites, made.name_font, "The Lost Hammer", 639 - 52, 301));
    CHECK(shows(sprites, made.task_font, "Find the hammer that the smith has", 454, 333));
    CHECK(shows(sprites, made.task_font, "lost", 454, 353));

    sprites.clear();
    made.add_quest(sprites, "", "", Spot::Cross, 1280, 1024);
    CHECK(with_texture(sprites, art) == std::vector{panel, lit_cross});

    const auto under = [](float x, float y) { return SteamTextPanel::under(x, y, 1280, 1024); };
    CHECK(under(823, 249) == Spot::Cross);
    CHECK(under(839, 265) == Spot::Cross);
    CHECK(under(840, 265) == Spot::Panel);
    CHECK(under(416, 241) == Spot::Panel);
    CHECK(!under(415, 241));
    CHECK(!under(416, 564));
    // The layout is in the middle of a wide screen.
    CHECK(SteamTextPanel::under(240 + 823 * 1.125F + 1, 249 * 1.0546875F + 1, 1920, 1080) == Spot::Cross);
}

TEST_CASE("Steam's panel has the lines of an item's text 16 apart and its paragraphs 24, and a long text starts higher") {
    const auto made = made_panel();
    std::vector<Sprite> sprites;
    made.add_item(sprites, "%ORDERS%@Go home]at once@Now@%seal%", std::nullopt, 1280, 1024);
    CHECK(shows(sprites, made.title_font, "ORDERS", 639 - 27, 260));
    CHECK(shows(sprites, made.text_font, "Go home", 454, 317));
    CHECK(shows(sprites, made.text_font, "at once", 454, 333));
    CHECK(shows(sprites, made.text_font, "Now", 454, 357));
    CHECK(shows(sprites, made.text_font, "seal", 639 - 20, 381));

    // With the title and the empty lines there are 32 at most, which reach 12 past the room of 244.
    std::string text = "%ORDERS%@line";
    for (int line = 0; line < 20; ++line) {
        text += "]line";
    }
    sprites.clear();
    made.add_item(sprites, text, std::nullopt, 1280, 1024);
    CHECK(shows(sprites, made.text_font, "line", 454, 317 - 12));
    // The last of the 32 is an empty one.
    CHECK(with_texture(sprites, 5).size() == 15 * 4);
    CHECK(shows(sprites, made.text_font, "line", 454, 305 + 14 * 16));
}
