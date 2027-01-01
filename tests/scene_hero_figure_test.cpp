#include "drawing.h"
#include "installs.h"

#include "engine/assets/install.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/data/character.h"
#include "engine/rules/making.h"
#include "engine/scene/hero_figure.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

using namespace odl;

namespace {

// Of what is drawn on black, in pixels.
struct Extent {
    std::uint32_t left = 0;
    std::uint32_t right = 0;
    std::uint32_t top = 0;
    std::uint32_t bottom = 0;
};
Extent drawn_on(const formats::Image& image) {
    Extent drawn{image.width, 0, image.height, 0};
    for (std::uint32_t y = 0; y < image.height; ++y) {
        for (std::uint32_t x = 0; x < image.width; ++x) {
            const auto* pixel = &image.rgba[(std::size_t{y} * image.width + x) * 4];
            if (std::any_of(pixel, pixel + 3, [](std::byte channel) { return std::to_integer<int>(channel) > 0; })) {
                drawn = {std::min(drawn.left, x), std::max(drawn.right, x), std::min(drawn.top, y),
                         std::max(drawn.bottom, y)};
            }
        }
    }
    return drawn;
}

} // namespace

TEST_CASE("game data: a new character of any race stands on the place of its version's screen, moves, and shows each "
          "change of its looks") {
    for (const auto& root : install_dirs()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const assets::Install install(root, [](const std::string& message) { FAIL_CHECK(message); });
        const auto tables = assets::Tables::read(install, imported_from(root));
        assets::ModelLibrary models(install, tables);
        models.load_resident();
        const bool steam = install.is_steam_version();
        render::OffscreenTarget target(*graphics, steam ? VkExtent2D{1280, 1024} : VkExtent2D{800, 600});
        scene::HeroFigure hero(*graphics, target.render_pass(), install, tables, models);
        for (std::uint8_t race = 0; race < data::CharacterRules::race_count; ++race) {
            for (const bool is_female : {false, true}) {
                const auto body_type = data::player_body_type(race, is_female);
                if (is_female && body_type == data::player_body_type(race, false)) {
                    continue;
                }
                CAPTURE(body_type);
                const auto shot = steam ? scene::steam_hero(1280.0F, 1024.0F)
                                        : scene::collectors_hero(body_type, 800.0F, 600.0F);
                const auto picture = [&] {
                    return target.render([&](VkCommandBuffer commands,
                                             VkExtent2D extent) { hero.draw(commands, extent, shot); },
                                         {0.0F, 0.0F, 0.0F, 1.0F});
                };
                auto look = rules::first_look(race, is_female);
                hero.show(race, is_female, look);
                const auto first = picture();
                const auto drawn = drawn_on(first);
                CHECK(drawn.left < (steam ? 871U : 303U));
                CHECK(drawn.right > (steam ? 871U : 303U));
                const int feet = steam ? 779 : 333;
                CHECK(std::abs(static_cast<int>(drawn.bottom) - feet) < (steam ? 60 : 25));
                CHECK(static_cast<int>(drawn.top) < feet * 3 / 4);

                hero.advance(0.7F);
                CHECK(picture().rgba != first.rgba);
                hero.advance(-0.7F);
                look.skin = 1;
                hero.show(race, is_female, look);
                const auto other_skin = picture();
                CHECK(other_skin.rgba != first.rgba);
                if (rules::hair_styles_of(race, is_female) > 0) {
                    look.hair_style = 1;
                    hero.show(race, is_female, look);
                    const auto other_hair = picture();
                    CHECK(other_hair.rgba != other_skin.rgba);
                    look.hair_colour = 3;
                    hero.show(race, is_female, look);
                    CHECK(picture().rgba != other_hair.rgba);
                }
            }
        }
        CHECK(graphics->validation_messages() == 0);
    }
}
