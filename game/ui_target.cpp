#include "ui.h"

#include "engine/scene/portrait.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/steam_layout.h"

#include <algorithm>
#include <cstddef>
#include <utility>

using namespace odl;

void Ui::load_target_frame(const Game& game) {
    using ui::SteamTargetFrame;
    target_portrait_.reset();
    SteamTargetFrame frame;
    if (player_frame_) {
        frame.texture = player_frame_->texture;
        frame.name_font = player_frame_->name_font;
    } else {
        frame_art_ = ui::read_art(game.install.read(ui::PlayerFrame::texture_file), ui::Transparency::Alpha);
        frame.texture = texture(frame_art_);
        frame.name_font = atlas_font(game, SteamTargetFrame::name_font_number, false);
    }
    std::ranges::transform(SteamTargetFrame::level_font_numbers, frame.level_fonts.begin(),
                           [&](std::size_t number) { return atlas_font(game, number, false); });
    steam_target_frame_ = std::move(frame);
    target_name_.font = atlas_font(game, ui::SteamTargetName::font_number, false);
}

// Steam `0044ca60`, `00453d80`.
const simulation::Actor* Ui::in_the_target_frame(const Play& play) const {
    if (!steam_target_frame_) {
        return nullptr;
    }
    const auto* talk = play.talk();
    return talk != nullptr ? &play.simulation().actors()[talk->speaker] : play.simulation().target();
}

// Steam `0044b950`.
void Ui::take_portrait_of_the_target(Play& play) {
    const auto* actor = in_the_target_frame(play);
    if (actor == nullptr) {
        target_portrait_.reset();
        return;
    }
    const PortraitOf wanted{actor->creature.number, actor->creature.body_type};
    if (target_portrait_ == wanted || !play.draws(wanted.creature)) {
        return;
    }
    // On the screen of the layout, where the game's own shot has the size that it was made for.
    const auto take = scene::portrait_on(ui::SteamLayout::width, ui::SteamLayout::height,
                                         static_cast<float>(ui::SteamTargetFrame::first_portrait_row));
    const auto image = portrait_target_.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) {
            play.draw_portrait(commands, extent, take, wanted.creature);
        },
        {0.0F, 0.0F, 0.0F, 1.0F});
    show_image(steam_target_frame_->portrait,
               ui::PlayerFrame::shown_portrait(image, frame_art_, ui::SteamTargetFrame::first_portrait_row));
    target_portrait_ = wanted;
}

void Ui::add_target_frame(const Play& play, float width, float height) {
    const auto* actor = in_the_target_frame(play);
    if (actor == nullptr) {
        return;
    }
    // Steam `004a8340`. Nothing takes any of it.
    const int mana = 100 * actor->level();
    const auto& creature = actor->creature;
    const auto& life = actor->life;
    const auto name = name_of_creature(creature.kind);
    if (play.shows_target_cone()) {
        const auto over =
            creature.position + formats::Vec3{0.0F, life.body_height() + ui::SteamTargetName::above_the_head, 0.0F};
        if (const auto at = play.on_screen(over, width / height)) {
            target_name_.add(sprites_, name, life.behaviour().provoked,
                             {at->x * width, at->y * height, length(over - play.camera().position())}, width, height);
        }
    }
    steam_target_frame_->add(sprites_,
                             {.name = name,
                              .level = actor->level(),
                              .level_of_the_player = play.character().level,
                              .is_npc = life.script() != nullptr,
                              .is_hostile = life.behaviour().provoked,
                              .hit_points = actor->hit_points(),
                              .max_hit_points = actor->max_hit_points(),
                              .mana = mana,
                              .max_mana = mana,
                              .poisoned = life.status_effects.has(data::Condition::Poisoned),
                              .afraid = life.status_effects.has(data::Condition::Afraid),
                              .has_portrait = target_portrait_ == PortraitOf{creature.number, creature.body_type}},
                             width, height);
}
