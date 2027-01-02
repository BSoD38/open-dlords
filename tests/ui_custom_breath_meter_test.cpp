#include <doctest/doctest.h>

#include "engine/ui/custom/breath_meter.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <vector>

namespace ui = odl::ui;
using doctest::Approx;
using ui::custom::BreathMeter;
using ui::Filter;
using ui::Rect;
using ui::Sprite;

namespace {

constexpr std::uint32_t plate = 1;
constexpr std::uint32_t bubble = 2;

BreathMeter meter() {
    BreathMeter made;
    made.plate = {plate, 220.0F, 21.0F};
    made.bubble = {bubble, 64.0F, 64.0F};
    return made;
}

// On a screen of 800 by 600, where a pixel of the layout is one of the screen.
std::vector<Sprite> sprites_of(const BreathMeter& shown, float width = 800.0F, float height = 600.0F) {
    std::vector<Sprite> sprites;
    shown.add(sprites, width, height);
    return sprites;
}

std::vector<Sprite> with_texture(const std::vector<Sprite>& sprites, std::uint32_t texture) {
    std::vector<Sprite> found;
    std::ranges::copy_if(sprites, std::back_inserter(found), [&](const Sprite& s) { return s.texture == texture; });
    return found;
}

float middle_x(const Sprite& sprite) { return sprite.target.x + sprite.target.width / 2.0F; }
float middle_y(const Sprite& sprite) { return sprite.target.y + sprite.target.height / 2.0F; }

// Whether the ring of a bubble is inside the hollow of a plate of 40 bubbles, on a screen of 800 by 600.
bool in_hollow(const Sprite& sprite) {
    const float radius = sprite.target.width * 0.32F;
    return middle_x(sprite) - radius >= 370.0F && middle_x(sprite) + radius <= 430.0F &&
           middle_y(sprite) - radius >= 19.0F && middle_y(sprite) + radius <= 30.0F;
}

// A meter that has come, of a player with all of its breath of 20 seconds.
BreathMeter under_water(float max_seconds = 20.0F) {
    auto made = meter();
    made.advance(0.2F, max_seconds, max_seconds, true);
    return made;
}

} // namespace

TEST_CASE("the breath meter has a bubble for each half second of breath, up to 200, and 10 at the least") {
    CHECK(BreathMeter::bubble_count(20.0F) == 40);
    CHECK(BreathMeter::bubble_count(20.3F) == 41);
    CHECK(BreathMeter::bubble_count(60.0F) == 120);
    CHECK(BreathMeter::bubble_count(100.0F) == 200);
    CHECK(BreathMeter::bubble_count(210.0F) == 200);
    CHECK(BreathMeter::bubble_count(3.0F) == 10);
    CHECK(BreathMeter::bubble_count(0.0F) == 10);
}

TEST_CASE("the breath meter is away until the player goes under water, and comes down in a fifth of a second") {
    auto shown = meter();
    CHECK(sprites_of(shown).empty());
    shown.advance(5.0F, 20.0F, 20.0F, false);
    CHECK(sprites_of(shown).empty());

    shown.advance(0.1F, 20.0F, 20.0F, true);
    const auto coming = sprites_of(shown);
    REQUIRE(!coming.empty());
    // Half there: half as strong, and 4 of its 8 pixels above its place.
    CHECK(coming.front().colour[3] == Approx(0.5F));
    CHECK(coming.front().target.y == 10.0F);
    CHECK(std::ranges::all_of(coming, [](const Sprite& s) { return s.colour[3] <= 0.5F; }));

    shown.advance(0.1F, 20.0F, 20.0F, true);
    CHECK(sprites_of(shown).front().colour[3] == 1.0F);
    CHECK(sprites_of(shown).front().target.y == 14.0F);
}

TEST_CASE("the breath meter is a plate as long as its bubbles ask for, in the middle of the top of the screen") {
    const auto sprites = sprites_of(under_water());
    // 40 bubbles of 1.5 pixels need 60, and the plate has 9 more at each end: 78, from 361 to 439.
    CHECK(with_texture(sprites, plate) ==
          std::vector<Sprite>{{plate, {0, 0, 16, 21}, {361, 14, 16, 21}, Filter::Nearest},
                              {plate, {16, 0, 46, 21}, {377, 14, 46, 21}, Filter::Nearest},
                              {plate, {204, 0, 16, 21}, {423, 14, 16, 21}, Filter::Nearest}});
    // The bubbles are drawn over the plate, and nothing else is.
    CHECK(sprites.front().texture == plate);
    CHECK(sprites.size() == 43);
    CHECK(with_texture(sprites, bubble).size() == 40);

    SUBCASE("a player with more breath has a longer one, up to that of 100 seconds") {
        const auto long_one = with_texture(sprites_of(under_water(60.0F)), plate);
        CHECK(long_one.front().target.x == 301.0F);
        CHECK(long_one.back().target.x + long_one.back().target.width == 499.0F);
        CHECK(with_texture(sprites_of(under_water(60.0F)), bubble).size() == 120);
        // 200 bubbles need 300 pixels. The middle of the bitmap is 188 long, so it is drawn once and then in part.
        const auto longest = with_texture(sprites_of(under_water(100.0F)), plate);
        CHECK(longest == std::vector<Sprite>{{plate, {0, 0, 16, 21}, {241, 14, 16, 21}, Filter::Nearest},
                                             {plate, {16, 0, 188, 21}, {257, 14, 188, 21}, Filter::Nearest},
                                             {plate, {16, 0, 98, 21}, {445, 14, 98, 21}, Filter::Nearest},
                                             {plate, {204, 0, 16, 21}, {543, 14, 16, 21}, Filter::Nearest}});
        CHECK(with_texture(sprites_of(under_water(100.0F)), bubble).size() == 200);
        CHECK(with_texture(sprites_of(under_water(250.0F)), plate) == longest);
    }
    SUBCASE("every bubble is in the hollow of the plate, whole, pale blue, of a size and in a place of its own") {
        const auto bubbles = with_texture(sprites, bubble);
        for (const auto& each : bubbles) {
            CHECK(each.source == Rect{0, 0, 64, 64});
            CHECK(each.filter == Filter::Trilinear);
            CHECK(each.colour[2] > each.colour[0]);
            CHECK(each.target.width >= 6.0F);
            CHECK(each.target.width <= 8.6F);
            CHECK(each.target.height == each.target.width);
            CHECK(in_hollow(each));
        }
        CHECK(middle_x(bubbles.front()) < middle_x(bubbles.back()));
        CHECK(middle_y(bubbles[0]) != middle_y(bubbles[1]));
        CHECK(bubbles[0].target.width != bubbles[1].target.width);
    }
    SUBCASE("it is scaled by the height of the screen over 600, and filtered when that is not a whole number") {
        const auto doubled = with_texture(sprites_of(under_water(), 1600.0F, 1200.0F), plate);
        CHECK(doubled.front() == Sprite{plate, {0, 0, 16, 21}, {722, 28, 32, 42}, Filter::Nearest});
        const auto half_more = with_texture(sprites_of(under_water(), 1200.0F, 900.0F), plate);
        CHECK(half_more.front() == Sprite{plate, {0, 0, 16, 21}, {541.5F, 21, 24, 31.5F}, Filter::Linear});
    }
}

TEST_CASE("the bubbles of the breath meter float about in the hollow of the plate, each in a way of its own") {
    auto shown = under_water();
    const auto at_first = with_texture(sprites_of(shown), bubble);
    std::vector<float> farthest(at_first.size(), 0.0F);
    for (int frame = 0; frame < 300; ++frame) {
        shown.advance(0.1F, 20.0F, 20.0F, true);
        const auto bubbles = with_texture(sprites_of(shown), bubble);
        REQUIRE(bubbles.size() == at_first.size());
        for (std::size_t i = 0; i < bubbles.size(); ++i) {
            CHECK(in_hollow(bubbles[i]));
            farthest[i] = std::max(farthest[i], std::hypot(middle_x(bubbles[i]) - middle_x(at_first[i]),
                                                           middle_y(bubbles[i]) - middle_y(at_first[i])));
        }
    }
    CHECK(std::ranges::all_of(farthest, [](float pixels) { return pixels > 1.5F; }));
    CHECK(std::ranges::count_if(farthest, [](float pixels) { return pixels > 3.0F; }) > 10);
    CHECK(farthest[3] != farthest[4]);
}

TEST_CASE("a bubble of the breath meter bursts for each bubble's share of the breath, at a moment of its own") {
    for (const std::size_t count : {10U, 40U, 200U}) {
        CAPTURE(count);
        const auto shares = static_cast<float>(count);
        CHECK(BreathMeter::intact_bubbles(1.0F, count) == count);
        CHECK(BreathMeter::intact_bubbles(0.0F, count) == 0);
        // The last one is whole for as long as some breath is left.
        CHECK(BreathMeter::intact_bubbles(0.001F / shares, count) == 1);
        // How far into its share of the breath each bubble bursts, from 0 to 1.
        std::vector<float> moments;
        std::size_t before = count;
        for (int step = static_cast<int>(count) * 100; step >= 0; --step) {
            const float level = static_cast<float>(step) / 100.0F;
            const auto left = BreathMeter::intact_bubbles(level / shares, count);
            CAPTURE(level);
            CHECK(left <= before);
            CHECK(static_cast<float>(left) >= std::floor(level));
            CHECK(static_cast<float>(left) <= std::ceil(level));
            if (left < before) {
                moments.push_back(std::ceil(level) - level);
            }
            before = left;
        }
        CHECK(moments.size() == count);
        CHECK(std::ranges::max(moments) - std::ranges::min(moments) > 0.5F);
    }
}

TEST_CASE("the bubble of the breath meter that bursts is the one farthest to the right, wherever it has floated") {
    auto shown = under_water();
    // Whole bubbles by their size, which each has for itself: a ring that has begun to widen has another.
    std::vector<float> sizes;
    for (const auto& each : with_texture(sprites_of(shown), bubble)) {
        sizes.push_back(each.target.width);
    }
    std::ranges::sort(sizes);
    REQUIRE(std::ranges::adjacent_find(sizes) == sizes.end());
    const auto intact_of = [&](const BreathMeter& meter) {
        auto found = with_texture(sprites_of(meter), bubble);
        std::erase_if(found, [&](const Sprite& s) { return !std::ranges::binary_search(sizes, s.target.width); });
        return found;
    };
    std::size_t burst = 0;
    auto before = intact_of(shown);
    for (int frame = 1; frame <= 21 * 60; ++frame) {
        shown.advance(1.0F / 60.0F, 20.0F - static_cast<float>(frame) / 60.0F, 20.0F, true);
        const auto now = intact_of(shown);
        // What was whole a frame ago and is a widening ring now burst in that frame.
        float rightmost_left = 0.0F;
        std::vector<float> gone;
        for (const auto& was : before) {
            const bool stays = std::ranges::any_of(
                now, [&](const Sprite& s) { return s.target.width == was.target.width; });
            if (stays) {
                rightmost_left = std::max(rightmost_left, middle_x(was));
            } else {
                gone.push_back(middle_x(was));
            }
        }
        for (const float at : gone) {
            CAPTURE(frame);
            CHECK(at >= rightmost_left);
        }
        burst += gone.size();
        before = now;
    }
    CHECK(burst == 40);
}

TEST_CASE("a bubble of the breath meter bursts for each half second of breath that is spent") {
    auto shown = under_water();
    shown.advance(0.5F, 19.5F, 20.0F, true);
    // 39 bubbles are whole, and one has just burst.
    REQUIRE(with_texture(sprites_of(shown), bubble).size() == 40);

    SUBCASE("what bursts is a ring that widens and fades in a third of a second, where the bubble floats") {
        shown.advance(0.175F, 19.5F, 20.0F, true);
        const auto bubbles = with_texture(sprites_of(shown), bubble);
        REQUIRE(bubbles.size() == 40);
        const auto ring = std::ranges::find_if(bubbles, [](const Sprite& s) { return s.target.width > 8.6F; });
        REQUIRE(ring != bubbles.end());
        CHECK(ring->target.width >= 6.0F * 1.7F - 0.01F);
        CHECK(ring->target.width <= 8.6F * 1.7F + 0.01F);
        CHECK(ring->colour[3] == Approx(0.475F));
        CHECK(middle_x(*ring) > 415.0F);
        CHECK(std::ranges::count_if(bubbles, [](const Sprite& s) { return s.target.width > 8.6F; }) == 1);
        shown.advance(0.2F, 19.5F, 20.0F, true);
        CHECK(with_texture(sprites_of(shown), bubble).size() == 39);
    }
    SUBCASE("with half of the breath, half of the bubbles are left, at the left") {
        shown.advance(9.0F, 10.0F, 20.0F, true);
        shown.advance(1.0F, 10.0F, 20.0F, true);
        const auto bubbles = with_texture(sprites_of(shown), bubble);
        REQUIRE(bubbles.size() == 20);
        float sum = 0.0F;
        for (const auto& each : bubbles) {
            sum += middle_x(each);
        }
        CHECK(sum / 20.0F < 390.0F);
    }
    SUBCASE("without breath no bubble is left in the plate") {
        shown.advance(30.0F, -11.0F, 20.0F, true);
        shown.advance(1.0F, -12.0F, 20.0F, true);
        CHECK(sprites_of(shown).size() == 3);
    }
    SUBCASE("a bubble of a player with more than 100 seconds of breath lasts longer") {
        auto deep_breath = under_water(400.0F);
        deep_breath.advance(2.0F, 398.0F, 400.0F, true);
        // 199 whole and the one that has just burst.
        CHECK(with_texture(sprites_of(deep_breath), bubble).size() == 200);
        deep_breath.advance(0.4F, 398.0F, 400.0F, true);
        CHECK(with_texture(sprites_of(deep_breath), bubble).size() == 199);
    }
}

TEST_CASE("the breath meter pulses in red when the breath runs low") {
    constexpr ui::Colour white{1.0F, 1.0F, 1.0F, 1.0F};
    struct Colours {
        ui::Colour plate;
        ui::Colour bubble;
    };
    const auto colours_after = [](float seconds, float left, float max_seconds) {
        auto shown = meter();
        shown.advance(seconds, left, max_seconds, true);
        const auto sprites = sprites_of(shown);
        return Colours{with_texture(sprites, plate).front().colour, with_texture(sprites, bubble).front().colour};
    };
    SUBCASE("not with more than 10 seconds left, nor with more than half of a breath that is shorter than 20") {
        CHECK(colours_after(1.0F / 3.0F, 10.5F, 60.0F).plate == white);
        CHECK(colours_after(1.0F / 3.0F, 10.5F, 60.0F).bubble[2] == 1.0F);
        CHECK(colours_after(1.0F / 3.0F, 7.0F, 12.0F).plate == white);
    }
    SUBCASE("from 10 seconds on, three times in two seconds: red after a third of a second, as before after two") {
        const auto red = colours_after(1.0F / 3.0F, 10.0F, 60.0F);
        CHECK(red.plate[0] == 1.0F);
        CHECK(red.plate[1] == Approx(0.4F));
        CHECK(red.plate[2] == Approx(0.3F));
        CHECK(red.bubble[0] == Approx(1.0F));
        CHECK(red.bubble[2] < 0.3F);
        const auto calm = colours_after(2.0F / 3.0F, 10.0F, 60.0F);
        CHECK(calm.plate[1] == Approx(1.0F));
        CHECK(calm.bubble[2] == Approx(1.0F));
        CHECK(colours_after(1.0F / 3.0F, 6.0F, 12.0F).plate[1] == Approx(0.4F));
    }
    SUBCASE("twice as fast once the breath is spent, when the plate alone is left to show it") {
        auto shown = meter();
        shown.advance(0.1F, -1.0F, 60.0F, true);
        shown.advance(0.4F, -1.0F, 60.0F, true);
        CHECK(sprites_of(shown).size() == 3);
        CHECK(sprites_of(shown).front().colour[1] == Approx(0.4F));
        shown.advance(1.0F / 6.0F, -1.0F, 60.0F, true);
        CHECK(sprites_of(shown).front().colour[1] == Approx(1.0F));
    }
}

TEST_CASE("the breath meter fills again and leaves when the player has its head out of the water") {
    auto shown = under_water();
    shown.advance(10.0F, 10.0F, 20.0F, true);
    shown.advance(0.5F, 10.0F, 20.0F, true);
    REQUIRE(with_texture(sprites_of(shown), bubble).size() == 20);

    shown.advance(0.0875F, 20.0F, 20.0F, false);
    auto sprites = sprites_of(shown);
    // All the bubbles would be back in 0.35 seconds. After a quarter of that, 10 of the 20 that were missing are,
    // and grow.
    CHECK(with_texture(sprites, bubble).size() == 30);
    CHECK(std::ranges::count_if(with_texture(sprites, bubble), [](const Sprite& s) { return s.target.width < 5.0F; }) ==
          10);
    CHECK(sprites.front().colour[3] < 1.0F);
    CHECK(with_texture(sprites, plate).front().colour[1] == 1.0F);

    shown.advance(0.6F, 20.0F, 20.0F, false);
    CHECK(sprites_of(shown).empty());

    SUBCASE("and comes again whole") {
        shown.advance(0.2F, 20.0F, 20.0F, true);
        CHECK(with_texture(sprites_of(shown), bubble).size() == 40);
    }
}

TEST_CASE("the breath meter of a player that has drowned leaves without its bubbles and without a pulse") {
    auto shown = under_water();
    shown.advance(21.0F, -1.0F, 20.0F, true);
    shown.advance(0.5F, -1.5F, 20.0F, true);
    shown.advance(0.3F, -1.5F, 20.0F, false);
    const auto sprites = sprites_of(shown);
    REQUIRE(sprites.size() == 3);
    CHECK(sprites.front().colour == ui::Colour{1.0F, 1.0F, 1.0F, 0.5F});
    shown.advance(0.3F, -1.5F, 20.0F, false);
    CHECK(sprites_of(shown).empty());
}

TEST_CASE("the bubbles of the breath meter have the shape of the game's bubble, in white and as strong as can be") {
    // Invented: two pixels of some colour, the second twice as opaque as the first.
    odl::formats::Image effect{2, 1, true, {}};
    for (const int byte : {10, 80, 200, 98, 30, 90, 180, 196}) {
        effect.rgba.push_back(static_cast<std::byte>(byte));
    }
    const auto made = BreathMeter::bubble_of(effect);
    CHECK(made.width == 2);
    CHECK(made.height == 1);
    REQUIRE(made.rgba.size() == 8);
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK(std::to_integer<int>(made.rgba[i]) == 127);
        CHECK(std::to_integer<int>(made.rgba[4 + i]) == 255);
    }
}
