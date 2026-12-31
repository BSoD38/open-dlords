#include <doctest/doctest.h>

#include "engine/ui/steam_bag.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ui = odl::ui;
using ui::Filter;
using ui::Rect;
using ui::Sprite;
using ui::SteamBags;
using Bag = SteamBags::Bag;
using On = SteamBags::Press::On;
using Press = SteamBags::Press;

namespace {

constexpr std::uint32_t art = 1;
constexpr std::uint32_t highlight = 2;
constexpr std::uint32_t icons = 20;
constexpr Rect panel{0, 0, 319, 268};
constexpr Rect lit_square{90, 63, 50, 50};
constexpr Rect lit_cross{5, 315, 17, 17};

// Every glyph of a font is 4 wide and moves the pen by `advance`.
ui::Font font_of(std::uint32_t texture, float advance) {
    ui::Font font;
    font.texture = texture;
    for (std::size_t code = 0; code < font.glyphs.size(); ++code) {
        font.glyphs[code] = {{static_cast<float>(code), 0, 4, 8}, advance};
    }
    return font;
}

// Invented words.
SteamBags bags_with_art() {
    SteamBags made;
    made.texture = {art, 512.0F, 512.0F};
    made.highlight = {highlight, 256.0F, 128.0F};
    made.title_font = font_of(10, 9.0F);
    made.gold_font = font_of(11, 6.0F);
    made.count_font = font_of(12, 7.0F);
    made.titles = {"SHARP THINGS", "HATS", "SHINY", "DRINKS & NOTES", "OPENERS", "THE REST"};
    made.gold_word = "COINS";
    return made;
}

std::vector<Bag> opened(std::span<const std::size_t> numbers) {
    std::vector<Bag> bags;
    std::ranges::transform(numbers, std::back_inserter(bags), [](std::size_t number) { return Bag{.number = number}; });
    return bags;
}

std::vector<Sprite> sprites_of(std::span<const Bag> bags, const std::optional<Press>& lit = std::nullopt,
                               float width = 1280.0F, float height = 1024.0F) {
    std::vector<Sprite> sprites;
    bags_with_art().add(sprites, bags, 1234, lit, width, height);
    return sprites;
}

std::vector<Rect> places_of(const std::vector<Sprite>& sprites, std::uint32_t texture, const Rect& source) {
    std::vector<Rect> places;
    for (const auto& sprite : sprites) {
        if (sprite.texture == texture && sprite.source == source) {
            places.push_back(sprite.target);
        }
    }
    return places;
}

// Whether `sprites` has `text` in `font`, with its pen starting at `x`, `y`.
bool shows(const std::vector<Sprite>& sprites, const ui::Font& font, std::string_view text, float x, float y) {
    std::vector<Sprite> line;
    ui::add_text(line, font, text, x, y);
    return !std::ranges::search(sprites, line).empty();
}

constexpr std::array<std::size_t, 6> all_bags{0, 1, 3, 4, 5, 2};
using Places = std::vector<Rect>;

} // namespace

TEST_CASE("Steam's bags stand on each other from the lower right in the order in which they were opened, three in a "
          "column") {
    const Places places{{951, 631, 319, 268}, {951, 353, 319, 268}, {951, 75, 319, 268},
                        {622, 631, 319, 268}, {622, 353, 319, 268}, {622, 75, 319, 268}};
    for (std::size_t count = 0; count <= all_bags.size(); ++count) {
        CAPTURE(count);
        const auto sprites = sprites_of(opened(std::span(all_bags).first(count)));
        CHECK(places_of(sprites, art, panel) ==
              Places(places.begin(), places.begin() + static_cast<std::ptrdiff_t>(count)));
        // The gold is under the first bag alone.
        CHECK(places_of(sprites, art, {0, 282, 319, 23}) == (count > 0 ? Places{{951, 899, 319, 23}} : Places{}));
    }

    // A pixel of the layout is 1.125 pixels wide and 1.0546875 high there, and the area of 4:3 starts 240 pixels in.
    const auto wide = sprites_of(opened(all_bags), std::nullopt, 1920.0F, 1080.0F);
    CHECK(places_of(wide, art, panel) == Places{{1310, 666, 359, 283}, {1310, 372, 359, 283}, {1310, 79, 359, 283},
                                                {940, 666, 359, 283},  {940, 372, 359, 283},  {940, 79, 359, 283}});
}

TEST_CASE("each of Steam's bags has its title in the middle, and the first has the gold under it") {
    const auto made = bags_with_art();
    constexpr std::array<std::size_t, 2> two{3, 0};
    const auto sprites = sprites_of(opened(two));
    // Of 14 and 12 letters.
    CHECK(shows(sprites, made.title_font, "Drinks & Notes", 951 + 152 - 63, 631 + 19));
    CHECK(shows(sprites, made.title_font, "Sharp Things", 951 + 152 - 54, 353 + 19));
    CHECK(shows(sprites, made.title_font, "Coins", 951 + 28, 631 + 279));
    CHECK(shows(sprites, made.gold_font, "1234", 951 + 284 - 24, 631 + 279));
}

TEST_CASE("the slots of Steam's bags are 52 by 52, five in a row and 55 apart, with the icon and how many there are") {
    CHECK(SteamBags::slot_place(0, 0) == Rect{974, 664, 52, 52});
    CHECK(SteamBags::slot_place(0, 4) == Rect{1194, 664, 52, 52});
    CHECK(SteamBags::slot_place(0, 5) == Rect{974, 719, 52, 52});
    CHECK(SteamBags::slot_place(4, 19) == Rect{622 + 23 + 220, 353 + 33 + 165, 52, 52});

    auto bags = opened(std::span(all_bags).first(4));
    const ui::Region icon{icons, {2, 56, 52, 52}};
    bags[0].slots[1] = {.icon = icon, .count = 7};
    bags[0].slots[2] = {.icon = icon, .count = 999};
    bags[3].slots[19] = {.icon = icon, .count = 1000};
    bags[3].slots[0] = {.icon = icon};
    const auto sprites = sprites_of(bags);
    CHECK(places_of(sprites, icons, icon.source) ==
          Places{{1029, 664, 52, 52}, {1084, 664, 52, 52}, {645, 664, 52, 52}, {865, 829, 52, 52}});
    const auto made = bags_with_art();
    // A count ends 42 right of the left edge of the slot.
    CHECK(shows(sprites, made.count_font, "7", 1029 + 42 - 7, 664 + 14));
    CHECK(shows(sprites, made.count_font, "999", 1084 + 42 - 21, 664 + 14));
    CHECK(shows(sprites, made.count_font, "***", 865 + 42 - 21, 829 + 14));
    CHECK(std::ranges::count(sprites, made.count_font.texture, &Sprite::texture) == 7);

    const auto wide = sprites_of(bags, std::nullopt, 1920.0F, 1080.0F);
    CHECK(places_of(wide, icons, icon.source).front() ==
          Rect{std::round(1029 * 1.125F) + 240, std::round(664 * 1.0546875F), 59, 55});
}

TEST_CASE("Steam's bags light the slot and the cross that the pointer is over") {
    const auto bags = opened(all_bags);
    const auto light_of = [&](const std::optional<Press>& lit) {
        const auto sprites = sprites_of(bags, lit);
        auto places = places_of(sprites, highlight, lit_square);
        std::ranges::copy(places_of(sprites, art, lit_cross), std::back_inserter(places));
        return places;
    };
    CHECK(light_of(std::nullopt).empty());
    CHECK(light_of(Press{On::Bag, 1}).empty());
    // The bag 4 is the fourth that was opened.
    CHECK(light_of(Press{On::Slot, 4, 6}) == Places{{622 + 23 + 55 + 1, 631 + 33 + 55 + 1, 50, 50}});
    CHECK(light_of(Press{On::Cross, 1}) == Places{{951 + 278, 353 + 8, 17, 17}});
}

TEST_CASE("a press on Steam's bags is on a slot, on the cross or on the bag, wherever that bag stands") {
    for (const auto& [width, height] : {std::pair{1280.0F, 1024.0F}, std::pair{1920.0F, 1080.0F}}) {
        CAPTURE(width);
        const float across = height * 4.0F / 3.0F < width ? height * 4.0F / 3.0F / 1280.0F : width / 1280.0F;
        const float down = height / 1024.0F;
        const float margin = (width - 1280.0F * across) / 2.0F;
        for (std::size_t count = 1; count <= all_bags.size(); ++count) {
            CAPTURE(count);
            const auto numbers = std::span(all_bags).first(count);
            // At `x`, `y` of the layout.
            const auto pressed = [&](float x, float y) {
                return SteamBags::pressed(numbers, x * across + margin, y * down, width, height);
            };
            for (std::size_t bag = 0; bag < count; ++bag) {
                CAPTURE(bag);
                for (std::size_t slot = 0; slot < SteamBags::slot_count; ++slot) {
                    const auto place = SteamBags::slot_place(bag, slot);
                    const Press expected{On::Slot, numbers[bag], slot};
                    CHECK(pressed(place.x + 0.5F, place.y + 0.5F) == expected);
                    CHECK(pressed(place.x + 51.5F, place.y + 51.5F) == expected);
                    CHECK(pressed(place.x + 53.5F, place.y + 53.5F) == Press{On::Bag, numbers[bag]});
                }
                const auto corner = SteamBags::slot_place(bag, 0);
                const float left = corner.x - 23.0F;
                const float top = corner.y - 33.0F;
                CHECK(pressed(left + 278.5F, top + 8.5F) == Press{On::Cross, numbers[bag]});
                CHECK(pressed(left + 294.5F, top + 24.5F) == Press{On::Cross, numbers[bag]});
                CHECK(pressed(left + 296.0F, top + 10.0F) == Press{On::Bag, numbers[bag]});
                CHECK(pressed(left + 1.0F, top + 1.0F) == Press{On::Bag, numbers[bag]});
                CHECK(!pressed(left + 100.0F, top - 2.0F));
            }
            CHECK(pressed(1000.0F, 631.0F + 280.0F) == Press{On::Bag, 0});
            CHECK(!pressed(1000.0F, 631.0F + 293.0F));
            CHECK(!pressed(700.0F, 631.0F + 270.0F));
            CHECK(pressed(700.0F, 640.0F).has_value() == (count > 3));
            CHECK(!pressed(100.0F, 640.0F));
        }
    }
    CHECK(!SteamBags::pressed({}, 1000.0F, 700.0F, 1280.0F, 1024.0F));
}

TEST_CASE("what the pointer holds has its top left corner at the pointer, as large as in its slot") {
    const ui::Region icon{icons, {2, 56, 52, 52}};
    std::vector<Sprite> sprites;
    ui::add_on_the_pointer(sprites, icon, 333.0F, 444.0F, 1920.0F, 1080.0F);
    CHECK(sprites == std::vector{Sprite{icons, icon.source, {333, 444, 59, 55}, Filter::Linear}});
}
