#pragma once

#include "engine/formats/image.h"
#include "engine/ui/game_menu.h"
#include "engine/ui/name_box.h"
#include "engine/ui/sprite.h"
#include "engine/ui/typed_name.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>

// When a game was saved, as the menu of the Collector's Edition has it (1.5C `0052bf80`). `strings` are those of
// D6STRING.DAT with the places for their values.
std::string date_of(const SDL_DateTime& time, const std::map<std::uint32_t, std::string>& strings);

// What `Ui` keeps of the menu in play.
struct Menu {
    struct Collectors {
        odl::ui::GameMenu menu;
        odl::ui::NameBox box;
        odl::ui::GameMenu::State state{};
        // By slot. One that has shown no picture yet has no size.
        std::array<odl::ui::Texture, odl::ui::GameMenu::slot_count> pictures{};
    };

    // There when the Collector's Edition's part shows the saved games.
    std::optional<Collectors> collectors;
    // While the naming box is open.
    std::optional<odl::ui::TypedName> typed;
    // Of the scene, from when the menu opened.
    std::optional<odl::formats::Image> screenshot;
};
