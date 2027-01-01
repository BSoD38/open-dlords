#include <doctest/doctest.h>

#include "engine/ui/conversation.h"
#include "engine/ui/conversation_page.h"
#include "ui_sprites.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ui = odl::ui;
using ui::Rect;
using ui::TalkSpot;
using ui::TalkTopic;
using Kind = TalkSpot::Kind;

namespace {

constexpr std::uint32_t white = 90;

// Topics named a, b, c and so on, with the gap after those that the script offers.
std::vector<TalkTopic> made_topics(std::size_t offered, std::size_t fresh, std::size_t asked) {
    std::vector<TalkTopic> topics;
    char name = 'a';
    const auto add = [&](std::size_t count, TalkTopic::Kind kind) {
        for (std::size_t i = 0; i < count; ++i) {
            topics.push_back({kind, std::string("topic ") + name++});
        }
    };
    add(offered, TalkTopic::Kind::Offered);
    topics.emplace_back();
    add(fresh, TalkTopic::Kind::New);
    add(asked, TalkTopic::Kind::Asked);
    return topics;
}

ui::ConversationPage made_page() {
    return {.page = {1, 345, 285},
            .bar = {2, 22, 203},
            .up = {3, 22, 13},
            .skull = {4, 11, 14},
            .down = {5, 22, 13},
            .lit_cross = {6, 20, 20},
            .plain_font = font_of(13, 8),
            .lit_font = font_of(11, 8),
            .offered_font = font_of(10, 8),
            .asked_font = font_of(8, 8),
            .more_above = "\x01 MORE \x01",
            .new_below = "\x02 NEW \x02",
            .more_below = "\x02 MORE \x02"};
}

} // namespace

TEST_CASE("the topics of a conversation scroll past the empty row, and newly offered ones come into view") {
    ui::TopicScroll scroll;
    const auto few = made_topics(3, 5, 5);
    scroll.keep_in_step(few);
    scroll.turn(-1, few);
    CHECK(scroll.first_of(few.size()) == 0);

    // 20 rows, with the gap at 2.
    const auto many = made_topics(2, 10, 7);
    scroll.keep_in_step(many);
    scroll.turn(-1, many);
    CHECK(scroll.first_of(many.size()) == 1);
    scroll.turn(-2, many);
    CHECK(scroll.first_of(many.size()) == 3);
    scroll.turn(1, many);
    CHECK(scroll.first_of(many.size()) == 1);
    scroll.turn(-100, many);
    CHECK(scroll.first_of(many.size()) == 6);
    // The script offers nothing for a while.
    scroll.keep_in_step({});
    scroll.turn(1, {});
    CHECK(scroll.first_of(many.size()) == 6);

    // With the gap in row 14, the next row down passes it.
    scroll = {};
    const auto offered = made_topics(14, 3, 3);
    scroll.keep_in_step(offered);
    scroll.turn(-1, offered);
    CHECK(scroll.first_of(offered.size()) == 2);
    scroll.keep_in_step(made_topics(18, 3, 3));
    CHECK(scroll.first_of(25) == 1);

    // 159 pixels for 20 - 13 places of the thumb.
    scroll.drag(50.0F, 20);
    CHECK(scroll.thumb(20) == 50.0F);
    scroll.let_go();
    CHECK(scroll.first_of(20) == 2);
    CHECK(scroll.thumb(20) == 44.0F);
    scroll.drag(1000.0F, 20);
    CHECK(scroll.first_of(20) == 6);
    CHECK(scroll.thumb(20) == 159.0F);
    scroll.let_go();
    CHECK(scroll.thumb(14) == 0.0F);

    scroll.up(many);
    CHECK(scroll.up_is_lit());
    CHECK(!scroll.down_is_lit());
    scroll.advance(0.21F);
    CHECK(!scroll.up_is_lit());
}

TEST_CASE("what was said fills the panel from its lower end, and what came before the player's last line is old") {
    using Line = ui::SaidLine::Kind;
    using Part = ui::SaidRow::Part::Kind;
    const std::vector<ui::SaidLine> lines{{Line::Npc, "TOM", "Aye."},
                                          {Line::Player, "ANN", "Mill"},
                                          {Line::Game, "", "a sack of flour lost"},
                                          {Line::Npc, "TOM", "It burnt down."}};
    const ui::SaidPlace place{.width = 120, .newest = 100, .oldest = 20, .step = 14, .gap = 4};
    const auto rows = ui::said_rows(font_of(1, 8), lines, place);
    CHECK(rows == std::vector<ui::SaidRow>{{{{Part::Text, "down."}}, false, 96},
                                           {{{Part::Name, "TOM: "}, {Part::Text, "It burnt"}}, false, 82},
                                           {{{Part::Text, "flour lost"}, {Part::Name, " ^"}}, false, 64},
                                           {{{Part::Name, "^ "}, {Part::Text, "a sack of"}}, false, 50},
                                           {{{Part::Player, "ANN: "}, {Part::Player, "Mill"}}, true, 32}});
}

TEST_CASE("the page of a conversation lists the topics in the font of their kind, and a press is on what it shows") {
    const auto page = made_page();
    ui::ItemFrame frame;
    frame.white = {white, 1, 1};
    ui::Conversation shown{.name = "Tom", .topics = made_topics(1, 1, 17), .replies = {}, .said = {}, .scroll = {}};
    const auto sprites_of = [&](const std::optional<TalkSpot>& lit = std::nullopt) {
        std::vector<ui::Sprite> sprites;
        page.add(sprites, shown, frame, lit, 800, 600);
        return sprites;
    };
    const auto under = [&](float x, float y) { return page.under(shown, 447 + x, 307 + y, 800, 600); };

    auto sprites = sprites_of();
    CHECK(with_texture(sprites, white).front().target == Rect{447 + 19, 307 + 61, 308, 211});
    CHECK(with_texture(sprites, 1) == std::vector{whole(page.page, 447, 307)});
    CHECK(with_texture(sprites, 4) == std::vector{whole(page.skull, 447 + 309, 307 + 81)});
    CHECK(shows(sprites, page.plain_font, "TOM", 447 + 173 - 12, 307 + 33));
    CHECK(shows(sprites, page.offered_font, "TOPIC A", 447 + 29, 307 + 74));
    CHECK(shows(sprites, page.plain_font, "TOPIC B", 447 + 29, 307 + 98));
    CHECK(shows(sprites, page.asked_font, "TOPIC C", 447 + 29, 307 + 110));
    CHECK(shows(sprites, page.plain_font, "\x02 MORE \x02", 447 + 162 - 24, 307 + 250));
    CHECK(with_texture(sprites, 6).empty());
    CHECK(shows(sprites_of(TalkSpot{Kind::Topic, 2}), page.lit_font, "TOPIC B", 447 + 29, 307 + 98));
    CHECK(with_texture(sprites_of(TalkSpot{Kind::Cross}), 6).size() == 1);

    CHECK(under(30, 74) == TalkSpot{Kind::Topic, 0});
    CHECK(!under(30, 86));
    CHECK(under(305, 98) == TalkSpot{Kind::Topic, 2});
    CHECK(under(162, 251) == TalkSpot{Kind::Down});
    CHECK(!under(162, 63));
    CHECK(under(310, 17) == TalkSpot{Kind::Cross});
    CHECK(under(310, 70) == TalkSpot{Kind::Up});
    CHECK(under(310, 85) == TalkSpot{Kind::Thumb});
    CHECK(under(310, 200) == TalkSpot{Kind::Down});
    CHECK(!under(-5, 100));

    shown.scroll.turn(-100, shown.topics);
    CHECK(under(162, 63) == TalkSpot{Kind::Up});
    CHECK(!under(162, 251));
    CHECK(under(30, 74) == TalkSpot{Kind::Topic, 6});

    // Of a text that is too long, 34 letters have room.
    shown.replies = {"Yes", std::string(40, 'x')};
    sprites = sprites_of();
    CHECK(shows(sprites, page.plain_font, "YES", 447 + 29, 307 + 74));
    CHECK(shows(sprites, page.plain_font, std::string(34, 'X'), 447 + 29, 307 + 94));
    CHECK(with_texture(sprites, 13).size() == 3 + 3 + 34);
    CHECK(under(30, 92) == TalkSpot{Kind::Reply, 0});
    CHECK(under(30, 94) == TalkSpot{Kind::Reply, 1});
    CHECK(!under(162, 63));
}

TEST_CASE("the panel with what was said has the frame without a plate, and a font for each speaker") {
    const auto page = made_page();
    ui::ItemFrame frame;
    frame.white = {white, 1, 1};
    frame.pieces[ui::ItemFrame::TitlePlate] = {7, 140, 21};
    using Line = ui::SaidLine::Kind;
    ui::Conversation shown;
    shown.said = {{Line::Npc, "TOM", "Aye."}, {Line::Player, "ANN", "Mill"}, {Line::Npc, "TOM", "No."}};
    std::vector<ui::Sprite> sprites;
    page.add_said(sprites, shown, frame, 800, 600);
    CHECK(with_texture(sprites, white).front().target == Rect{16, 364, 421, 215});
    CHECK(with_texture(sprites, 7).empty());
    CHECK(shows(sprites, page.plain_font, "TOM: ", 31, 551));
    CHECK(shows(sprites, page.lit_font, "No.", 31 + 40, 551));
    CHECK(shows(sprites, page.offered_font, "ANN: Mill", 31, 533));
    CHECK(shows(sprites, page.asked_font, "TOM: ", 31, 515));
    CHECK(shows(sprites, page.asked_font, "Aye.", 31 + 40, 515));
}
