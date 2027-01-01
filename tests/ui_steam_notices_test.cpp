#include <doctest/doctest.h>

#include "engine/ui/steam_notices.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ui = odl::ui;
using ui::Sprite;
using ui::SteamNotices;
using enum SteamNotices::Kind;
using Lines = std::array<std::string, SteamNotices::kind_count>;

namespace {

// Every glyph is 4 wide, moves the pen by 9 and is at its character code in the texture, which is the kind.
SteamNotices notices_with_fonts() {
    SteamNotices made;
    for (std::size_t kind = 0; kind < made.fonts.size(); ++kind) {
        auto& font = made.fonts[kind];
        font.texture = static_cast<std::uint32_t>(kind);
        for (std::size_t code = 0; code < font.glyphs.size(); ++code) {
            font.glyphs[code] = {{static_cast<float>(code), 0, 4, 8}, 9.0F};
        }
    }
    return made;
}

std::vector<Sprite> sprites_of(const SteamNotices& notices, float width = 1280.0F, float height = 1024.0F) {
    std::vector<Sprite> sprites;
    notices.add(sprites, width, height);
    return sprites;
}

// The text that shows in the look of each kind.
Lines shown(const SteamNotices& notices) {
    Lines lines;
    for (const auto& sprite : sprites_of(notices)) {
        lines.at(sprite.texture) += static_cast<char>(sprite.source.x);
    }
    return lines;
}

const Lines nothing{};

} // namespace

TEST_CASE("the notices of Steam show one at a time in the order in which they came, each in the look of its kind") {
    auto notices = notices_with_fonts();
    notices.advance(1.0F);
    CHECK(shown(notices) == nothing);
    notices.push(Everyday, "hat");
    notices.push(Failure, "no");
    CHECK(shown(notices) == Lines{"hat"});
    notices.advance(2.0F);
    CHECK(shown(notices) == nothing);
    notices.advance(0.25F);
    CHECK(shown(notices) == Lines{"", "no"});
    notices.advance(1.75F);
    CHECK(shown(notices) == nothing);
    notices.advance(60.0F);
    CHECK(shown(notices) == nothing);
}

TEST_CASE("the notices of Steam can be cleared, and the next one shows at once for its whole time") {
    auto notices = notices_with_fonts();
    notices.push(Everyday, "hat");
    notices.push(Everyday, "key");
    notices.push(Great, "level");
    notices.advance(1.5F);
    notices.clear();
    CHECK(shown(notices) == nothing);
    notices.push(Everyday, "rope");
    CHECK(shown(notices) == Lines{"rope"});
    notices.advance(1.75F);
    CHECK(shown(notices) == Lines{"rope"});
}

TEST_CASE("a notice of Steam shows for 2 seconds and a great one for 3.5, and after it nothing for 0.2 and 0.5") {
    auto notices = notices_with_fonts();
    const auto check = [&](SteamNotices::Kind kind, float seconds, float pause) {
        const auto line = [&](const char* text) {
            Lines lines;
            lines.at(static_cast<std::size_t>(kind)) = text;
            return lines;
        };
        notices.push(kind, "one");
        notices.push(kind, "two");
        notices.advance(seconds - 0.125F);
        CHECK(shown(notices) == line("one"));
        notices.advance(0.125F);
        CHECK(shown(notices) == nothing);

        SUBCASE("the next one comes once the pause is over") {
            notices.advance(std::nextafter(pause, 0.0F));
            CHECK(shown(notices) == nothing);
            notices.advance(0.125F);
            CHECK(shown(notices) == line("two"));
        }
        SUBCASE("the next one comes in the frame that is as long as the pause") {
            notices.advance(pause);
            CHECK(shown(notices) == line("two"));
        }
    };
    SUBCASE("everyday") { check(Everyday, 2.0F, 0.2F); }
    SUBCASE("failure") { check(Failure, 2.0F, 0.2F); }
    SUBCASE("great") { check(Great, 3.5F, 0.5F); }
}

TEST_CASE("the notices of Steam show for half as long while more than two are held, but the great ones do not") {
    auto notices = notices_with_fonts();
    for (const auto* text : {"one", "two", "three"}) {
        notices.push(Everyday, text);
        notices.push(Great, text);
    }
    notices.advance(0.875F);
    CHECK(shown(notices) == Lines{"one", "", "one"});
    notices.advance(0.125F);
    CHECK(shown(notices) == Lines{"", "", "one"});
    notices.advance(0.25F);
    CHECK(shown(notices) == Lines{"two", "", "one"});
    notices.advance(1.625F);
    CHECK(shown(notices) == Lines{"two", "", "one"});
    notices.advance(0.125F);
    CHECK(shown(notices) == Lines{"", "", "one"});
}

TEST_CASE("a long frame ends one notice of Steam in each queue, and the next ones show for their whole time") {
    auto notices = notices_with_fonts();
    for (const auto* text : {"one", "two"}) {
        notices.push(Everyday, text);
        notices.push(Great, text);
    }
    notices.advance(60.0F);
    CHECK(shown(notices) == nothing);
    notices.advance(0.5F);
    CHECK(shown(notices) == Lines{"two", "", "two"});
    notices.advance(1.375F);
    CHECK(shown(notices) == Lines{"two", "", "two"});
    notices.advance(0.125F);
    CHECK(shown(notices) == Lines{"", "", "two"});
    notices.advance(1.5F);
    CHECK(shown(notices) == nothing);
}

TEST_CASE("each queue of the notices of Steam holds ten, and drops what comes while it is full") {
    auto notices = notices_with_fonts();
    for (char letter = 'a'; letter <= 'k'; ++letter) {
        notices.push(letter % 2 == 0 ? Everyday : Failure, std::string(1, letter));
    }
    notices.push(Great, "level");
    CHECK(shown(notices) == Lines{"", "a", "level"});
    notices.advance(1.0F);
    notices.push(Everyday, "late");

    std::string seen;
    for (int i = 0; i < 20; ++i) {
        notices.advance(0.25F);
        const auto lines = shown(notices);
        seen += lines[0] + lines[1];
        notices.advance(60.0F);
    }
    CHECK(seen == "bcdefghijlate");
}

TEST_CASE("a notice of Steam is centred on its line in the middle area of the screen") {
    auto notices = notices_with_fonts();
    notices.push(Everyday, "hat");
    notices.push(Great, "up");
    const auto check = [&](float width, float height, float scale_x, float scale_y, float margin) {
        const auto sprites = sprites_of(notices, width, height);
        REQUIRE(sprites.size() == 5);
        // Half of 27 and of 18 from the middle, to the whole pixel on the left.
        CHECK(sprites[0].target.x == doctest::Approx(margin + 626.0F * scale_x));
        CHECK(sprites[0].target.y == doctest::Approx(888.0F * scale_y));
        CHECK(sprites[3].target.x == doctest::Approx(margin + 631.0F * scale_x));
        CHECK(sprites[3].target.y == doctest::Approx(262.0F * scale_y));
        CHECK(sprites[3].target.width == doctest::Approx(4.0F * scale_x));
        CHECK(sprites[3].target.height == doctest::Approx(8.0F * scale_y));
    };
    check(1280.0F, 1024.0F, 1.0F, 1.0F, 0.0F);
    check(1920.0F, 1080.0F, 1440.0F / 1280.0F, 1080.0F / 1024.0F, 240.0F);
}
