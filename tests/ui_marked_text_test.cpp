#include "game_data.h"
#include "installs.h"

#include "engine/ui/marked_text.h"

#include "engine/formats/font.h"
#include "engine/formats/io.h"
#include "engine/formats/text.h"
#include "engine/formats/text_pak.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace ui = odl::ui;
using Lines = std::vector<ui::MarkedLine>;

// Every character moves the pen by 1, so that a width is a number of characters.
Lines lines_of(std::string_view text, float width) {
    ui::Font font;
    for (auto& glyph : font.glyphs) {
        glyph.advance = 1.0F;
    }
    return ui::lines_of(font, text, width);
}

} // namespace

TEST_CASE("a line of a text ends at the last space that is inside its width") {
    CHECK(lines_of("one two three", 8) == Lines{{"one two"}, {"three"}});
    CHECK(lines_of("  one   two", 5) == Lines{{"one"}, {"two"}});
    CHECK(lines_of("one two", 7) == Lines{{"one two"}});
    // A word that ends at the width goes to the next line when more follows it.
    CHECK(lines_of("one two three", 7) == Lines{{"one"}, {"two"}, {"three"}});
    CHECK(lines_of("abcdefghij kl", 4) == Lines{{"abcd"}, {"efgh"}, {"ij"}, {"kl"}});
    CHECK(lines_of("\u00E9\u00E9\u00E9", 2) == Lines{{"\u00E9\u00E9"}, {"\u00E9"}});
    CHECK(lines_of("", 8).empty());
    CHECK(lines_of("one ", 8) == Lines{{"one"}, {""}});
    CHECK(lines_of("one two", 0) == Lines{{"one two"}});
}

TEST_CASE("a marker begins a line of a text, and is measured with it") {
    CHECK(lines_of("%A TITLE%@one]two@%mid%three", 30) ==
          Lines{{"A TITLE", false, true}, {"one", true}, {"two"}, {"mid", true, true}, {"three"}});
    CHECK(lines_of("@", 8) == Lines{{"", true}});
    CHECK(lines_of("@]one", 8) == Lines{{"", true}, {"one"}});
    CHECK(lines_of("@one two x", 8) == Lines{{"one", true}, {"two x"}});
    CHECK(lines_of("@one two x", 9) == Lines{{"one two", true}, {"x"}});
    // The word before a marker goes to the next line with what follows the marker.
    CHECK(lines_of("one two]three", 9) == Lines{{"one"}, {"two"}, {"three"}});
    // A title that is too wide goes on as a text, and its last marker begins another title.
    CHECK(lines_of("%one two%]three", 7) == Lines{{"one", false, true}, {"two"}, {"", false, true}, {"three"}});
}

RELEASE_TEST_CASE("game data: the text of each item has as many lines as in the game, in the font and the width of "
                  "each version") {
    using odl::formats::read_file;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto font =
            steam ? ui::font_of(odl::formats::AtlasFont::parse(read_file(game_file(root, R"(dlii_font34\.fnt)"))), 0,
                                -4, 4, true)
                  : ui::font_of(odl::formats::BitmapFont::parse(read_file(game_file(root, R"(dakfnt15\.fnt)"))), 0);
        std::map<std::uint32_t, std::size_t> line_counts;
        for (const auto& entry : odl::formats::TextPak::parse(
                 read_file(game_file(root, steam ? R"(questtext\.pak)" : R"(textpak\.000)"))).entries) {
            if (entry.id >= 1000 && entry.id <= 1080) {
                const auto text = odl::formats::utf8_of(entry.text);
                const auto lines = ui::lines_of(font, text, steam ? 370.0F : 384.0F);
                CAPTURE(entry.id);
                REQUIRE(!lines.empty());
                CHECK(lines.front().is_title);
                line_counts[entry.id] = lines.size();
            }
        }
        const std::map<std::uint32_t, std::size_t> expected =
            steam ? std::map<std::uint32_t, std::size_t>{{1000, 2}, {1010, 6}, {1020, 16}, {1030, 6}, {1040, 8},
                                                         {1050, 10}, {1060, 6}, {1070, 2}, {1080, 2}}
                  : std::map<std::uint32_t, std::size_t>{{1000, 2}, {1010, 7}, {1020, 19}, {1030, 7}, {1040, 9},
                                                         {1050, 11}, {1060, 6}, {1070, 2}, {1080, 2}};
        CHECK(line_counts == expected);
    }
}
