#include <doctest/doctest.h>

#include "engine/ui/steam_quest_log.h"
#include "ui_sprites.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Rect;
using ui::Sprite;
using ui::SteamQuestLog;
using Spot = SteamQuestLog::Spot;
using Kind = Spot::Kind;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t white = 2;

// Invented widths. In the font of the task 24 letters are as wide as a line.
SteamQuestLog made_log() {
    return {.texture = {art, 1024.0F, 768.0F},
            .white = {white, 1.0F, 1.0F},
            .title_font = font_of(3, 9.0F),
            .name_font = font_of(4, 8.0F),
            .lit_name_font = font_of(5, 9.0F),
            .chosen_name_font = font_of(6, 7.0F),
            .task_font = font_of(7, 10.0F),
            .title = "TASKS",
            .page_word = "sheet"};
}

Sprite piece(const Rect& source, float x, float y) {
    return {art, source, {x, y, source.width, source.height}, Filter::Linear};
}

} // namespace

TEST_CASE("Steam's quest log has 16 quests to a page and the task of the one that is chosen") {
    const auto log = made_log();
    std::vector<std::string> names;
    for (char letter = 'a'; letter <= 'r'; ++letter) {
        names.push_back(std::string("quest ") + letter);
    }
    const auto sprites_of = [&](const SteamQuestLog::State& state, const std::optional<Spot>& lit = std::nullopt) {
        std::vector<Sprite> sprites;
        log.add(sprites, state, lit, 1280, 1024);
        return sprites;
    };
    const std::vector pieces{piece({0, 0, 612, 557}, 16, 152), piece({359, 600, 213, 25}, 353, 661),
                             piece({187, 651, 22, 16}, 362, 665), piece({217, 651, 22, 16}, 534, 665)};

    const auto first = sprites_of({.names = names, .chosen = 17, .task = "Ask the smith where it is"});
    CHECK(with_texture(first, art) == pieces);
    CHECK(with_texture(first, white).empty());
    CHECK(shows(first, log.title_font, "Tasks", 457 - 22, 238));
    CHECK(shows(first, log.name_font, "Quest A", 457 - 28, 270));
    CHECK(shows(first, log.name_font, "Quest P", 457 - 28, 270 + 15 * 22));
    CHECK(shows(first, log.name_font, "Sheet 1/2", 457 - 36, 677));
    CHECK(with_texture(first, 4).size() == 16 * 7 + 9);
    CHECK(shows(first, log.chosen_name_font, "Quest R", 169 - 24, 250));
    CHECK(shows(first, log.task_font, "Ask the smith where it", 58, 282));
    CHECK(shows(first, log.task_font, "is", 58, 302));

    const SteamQuestLog::State last{.names = names, .page = 1, .chosen = {}, .task = {}};
    const auto second = sprites_of(last, Spot{Kind::Quest, 17});
    CHECK(shows(second, log.name_font, "Quest Q", 457 - 28, 270));
    CHECK(shows(second, log.lit_name_font, "Quest R", 457 - 31, 292));
    CHECK(with_texture(second, white) ==
          std::vector{Sprite{white, {0, 0, 1, 1}, {457 - 31, 278, 63, 20}, Filter::Nearest, {0, 0, 0, 165.0F / 255}}});
    CHECK(with_texture(second, 6).empty());

    const auto with_lit = [&](Kind kind) { return with_texture(sprites_of(last, Spot{kind}), art); };
    const auto has = [](const std::vector<Sprite>& sprites, const Sprite& wanted) {
        return std::ranges::find(sprites, wanted) != sprites.end();
    };
    CHECK(has(with_lit(Kind::PageBack), piece({270, 649, 25, 19}, 361, 663)));
    CHECK(has(with_lit(Kind::PageOn), piece({299, 649, 25, 19}, 532, 663)));
    CHECK(has(with_lit(Kind::Cross), piece({5, 608, 17, 17}, 572, 174)));

    const auto pressed = [&](float x, float y) { return log.pressed(last, x, y, 1280, 1024); };
    // A name is pressed on its own width, 56 here, and 20 down from 14 above its line.
    CHECK(pressed(429, 278) == Spot{Kind::Quest, 17});
    CHECK(pressed(484, 297) == Spot{Kind::Quest, 17});
    CHECK(!pressed(428, 278));
    CHECK(!pressed(485, 278));
    CHECK(!pressed(457, 300));
    CHECK(pressed(362, 665) == Spot{Kind::PageBack});
    CHECK(pressed(555, 680) == Spot{Kind::PageOn});
    CHECK(pressed(588, 190) == Spot{Kind::Cross});
    CHECK(!pressed(589, 190));

    CHECK(SteamQuestLog::page_count(0) == 1);
    CHECK(SteamQuestLog::page_count(16) == 1);
    CHECK(SteamQuestLog::page_count(17) == 2);
}
