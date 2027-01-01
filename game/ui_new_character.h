#pragma once

#include "play.h"

#include "engine/render/sprite_renderer.h"
#include "engine/scene/hero_figure.h"
#include "engine/ui/new_character_pages.h"
#include "engine/ui/steam_name_box.h"
#include "engine/ui/steam_new_character.h"
#include "engine/ui/typed_name.h"

#include <optional>

// What `Ui` keeps of the screen of a new character, but for the choices of the player.
struct NewCharacter {
    NewCharacter(const Game& game, const odl::render::Device& device, VkRenderPass render_pass)
        : hero(device, render_pass, game.install, game.tables, game.models), backdrop(device, render_pass) {}

    struct Steam {
        odl::ui::SteamNewCharacter screen;
        odl::ui::SteamNameBox box;
    };
    // One of the two is there, by the version in play.
    std::optional<Steam> steam;
    std::optional<odl::ui::NewCharacterPages> collectors;
    // Of the Collector's Edition.
    odl::ui::NewCharacterPages::Step step = odl::ui::NewCharacterPages::Step::LastHero;
    odl::scene::HeroFigure hero;
    // Draws what lies under the hero.
    odl::render::SpriteRenderer backdrop;
    // While the player types the name.
    std::optional<odl::ui::TypedName> typed;
};
