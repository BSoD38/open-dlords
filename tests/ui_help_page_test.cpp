#include <doctest/doctest.h>

#include "engine/ui/help_page.h"
#include "ui_sprites.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ui = odl::ui;

TEST_CASE("the help has its lines 15 apart in the plain frame, left of the middle of the screen") {
    ui::ItemFrame frame;
    for (std::size_t piece = 0; piece < frame.pieces.size(); ++piece) {
        frame.pieces[piece] = {static_cast<std::uint32_t>(20 + piece), 16, 32};
    }
    frame.white = {1, 1, 1};
    frame.text_font = font_of(13, 8);
    const std::array<std::string, 3> lines{"TURN THE PAGE", "", "WALKING"};
    std::vector<ui::Sprite> sprites;
    ui::HelpPage::add(sprites, frame, lines, 1024, 600);
    CHECK(shows(sprites, frame.text_font, "TURN THE PAGE", 212, 80));
    CHECK(shows(sprites, frame.text_font, "WALKING", 212, 110));
    const auto black = with_texture(sprites, 1);
    REQUIRE(black.size() == 1);
    CHECK(contains(black[0].target, 212, 80));
    CHECK(black[0].colour == ui::Colour{0, 0, 0, 1});
    CHECK(with_texture(sprites, frame.pieces[ui::ItemFrame::TitlePlate].number).empty());
}
