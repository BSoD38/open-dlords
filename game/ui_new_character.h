#pragma once

#include "play.h"

#include "engine/render/sprite_renderer.h"
#include "engine/scene/hero_figure.h"
#include "engine/ui/steam_name_box.h"
#include "engine/ui/steam_new_character.h"
#include "engine/ui/typed_name.h"

#include <optional>

// What `Ui` keeps of Steam's screen of a new character, but for the choices of the player.
struct NewCharacter {
    NewCharacter(const Game& game, const odl::render::Device& device, VkRenderPass render_pass)
        : hero(device, render_pass, game.install, game.tables, game.models), backdrop(device, render_pass) {}

    odl::ui::SteamNewCharacter screen;
    odl::ui::SteamNameBox box;
    odl::scene::HeroFigure hero;
    // Draws what lies under the hero.
    odl::render::SpriteRenderer backdrop;
    // While the box for the name is open.
    std::optional<odl::ui::TypedName> typed;
};
