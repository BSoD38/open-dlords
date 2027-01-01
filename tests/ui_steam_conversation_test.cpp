#include <doctest/doctest.h>

#include "engine/ui/conversation.h"
#include "engine/ui/steam_conversation.h"
#include "ui_sprites.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Colour;
using ui::Rect;
using ui::Sprite;
using ui::TalkSpot;
using ui::TalkTopic;
using Kind = TalkSpot::Kind;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t white = 2;
constexpr Colour green{0, 1, 0, 1};
constexpr Colour orange{1, 192.0F / 255, 64.0F / 255, 1};
constexpr Colour brown{144.0F / 255, 104.0F / 255, 36.0F / 255, 1};

// Invented widths. 28 letters of a topic have room.
ui::SteamConversation made_window() {
    return {.texture = {art, 512, 512},
            .white = {white, 1, 1},
            .title_font = font_of(3, 9),
            .text_font = font_of(4, 10)};
}

Sprite piece(const Rect& source, float x, float y) {
    return {art, source, {x, y, source.width, source.height}, ui::Filter::Linear};
}

} // namespace

TEST_CASE("the window of Steam for a conversation lists the topics in the colour of their kind, and a press is on what "
          "it shows") {
    const auto window = made_window();
    ui::Conversation shown{.name = "old tom",
                           .topics = {{TalkTopic::Kind::Offered, "mill"},
                                      {},
                                      {TalkTopic::Kind::New, "the barn"},
                                      {TalkTopic::Kind::Asked, std::string(40, 'x')}},
                           .replies = {},
                           .said = {},
                           .scroll = {}};
    const auto sprites_of = [&](const std::optional<TalkSpot>& lit = std::nullopt) {
        std::vector<Sprite> sprites;
        window.add(sprites, shown, lit, 1280, 1024);
        return sprites;
    };
    const auto under = [&](float x, float y) { return ui::SteamConversation::under(shown, x, y, 1280, 1024); };

    auto sprites = sprites_of();
    CHECK(with_texture(sprites, art) ==
          std::vector{piece({0, 0, 369, 328}, 895, 600), piece({225, 352, 22, 17}, 895 + 334, 600 + 58)});
    CHECK(shows(sprites, window.title_font, "Old Tom", 895 + 164 - 31, 618));
    CHECK(shows(sprites, window.text_font, "Mill", 921, 658, green));
    CHECK(shows(sprites, window.text_font, "The Barn", 921, 694, orange));
    CHECK(shows(sprites, window.text_font, 'X' + std::string(27, 'x'), 921, 712, brown));
    CHECK(with_texture(sprites, 4).size() == 4 + 8 + 28);

    CHECK(shows(sprites_of(TalkSpot{Kind::Topic, 2}), window.text_font, "The Barn", 921, 694));
    CHECK(with_texture(sprites_of(TalkSpot{Kind::Up}), art).back() == piece({178, 370, 20, 25}, 1230, 635));
    CHECK(with_texture(sprites_of(TalkSpot{Kind::Down}), art).back() == piece({116, 370, 20, 25}, 1230, 894));
    CHECK(with_texture(sprites_of(TalkSpot{Kind::Cross}), art).back() == piece({29, 374, 17, 17}, 1205, 608));

    CHECK(under(921, 643) == TalkSpot{Kind::Topic, 0});
    CHECK(!under(921, 665));
    CHECK(under(1212, 679) == TalkSpot{Kind::Topic, 2});
    CHECK(!under(1214, 679));
    CHECK(under(1235, 640) == TalkSpot{Kind::Up});
    CHECK(under(1235, 900) == TalkSpot{Kind::Down});
    CHECK(under(1210, 610) == TalkSpot{Kind::Cross});
    CHECK(!under(1235, 660));
    // The layout is in the middle of a wide screen.
    CHECK(ui::SteamConversation::under(shown, 1604, 649, 1920, 1080) == TalkSpot{Kind::Cross});

    shown.topics.resize(20, {TalkTopic::Kind::Asked, "rats"});
    shown.scroll.turn(-3, shown.topics);
    CHECK(under(921, 643) == TalkSpot{Kind::Topic, 3});

    shown.replies = {"yes, I am", "no"};
    sprites = sprites_of(TalkSpot{Kind::Reply, 1});
    CHECK(shows(sprites, window.text_font, "Yes, I Am", 921, 658, orange));
    CHECK(shows(sprites, window.text_font, "No", 921, 684));
    CHECK(with_texture(sprites, 4).size() == 9 + 2);
    CHECK(under(921, 659) == TalkSpot{Kind::Reply, 0});
    CHECK(under(921, 662) == TalkSpot{Kind::Reply, 1});
}

TEST_CASE("the panel of Steam with what was said has a colour for each speaker, and fewer rows beside the equipment") {
    const auto window = made_window();
    using Line = ui::SaidLine::Kind;
    ui::Conversation shown;
    shown.said = {{Line::Npc, "Old Tom", "Aye."},
                  {Line::Player, "Ann", "Mill"},
                  {Line::Npc, "Old Tom", "No."},
                  {Line::Game, "", "a sack"}};
    const auto sprites_of = [&](bool with_the_equipment) {
        std::vector<Sprite> sprites;
        window.add_said(sprites, shown, with_the_equipment, 1280, 1024);
        return sprites;
    };
    constexpr Colour old_text{176.0F / 255, 176.0F / 255, 176.0F / 255, 1};
    constexpr Colour old_name{120.0F / 255, 120.0F / 255, 120.0F / 255, 1};

    const auto whole_panel = sprites_of(false);
    CHECK(with_texture(whole_panel, white) ==
          std::vector{Sprite{
              white, {0, 0, 1, 1}, {10, 629, 875, 280}, ui::Filter::Nearest, {0, 0, 0, 112.0F / 255}}});
    CHECK(shows(whole_panel, window.text_font, "^ ", 16, 888, green));
    CHECK(shows(whole_panel, window.text_font, "a sack", 36, 888));
    CHECK(shows(whole_panel, window.text_font, " ^", 96, 888, green));
    CHECK(shows(whole_panel, window.text_font, "Old Tom: ", 16, 859, green));
    CHECK(shows(whole_panel, window.text_font, "No.", 106, 859));
    CHECK(shows(whole_panel, window.text_font, "Ann: Mill", 16, 830, orange));
    CHECK(shows(whole_panel, window.text_font, "Old Tom: ", 16, 801, old_name));
    CHECK(shows(whole_panel, window.text_font, "Aye.", 106, 801, old_text));

    const auto low_panel = sprites_of(true);
    CHECK(with_texture(low_panel, white).front().target == Rect{10, 783, 875, 126});
    CHECK(with_texture(low_panel, 4).size() == with_texture(whole_panel, 4).size() - 13);
}
