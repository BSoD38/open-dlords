#include "ui.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

using namespace odl;

namespace {

// Null for a creature that is no longer in the scene.
const simulation::Actor* actor_of(const Play& play, std::uint32_t number) {
    const auto actors = play.simulation().actors();
    const auto found = std::ranges::find(actors, number, [](const auto& actor) { return actor.creature.number; });
    return found != actors.end() ? &*found : nullptr;
}

} // namespace

void Ui::load_hits(const Game& game) {
    message_bar_.reset();
    if (ui_skin_of(Role::Notices, skins_, steam_version_) == data::UiSkin::Collectors) {
        using ui::MessageBar;
        using ui::Transparency;
        MessageBar bar;
        bar.plate = art(game, MessageBar::plate_file, Transparency::GreenKey);
        bar.divider = art(game, MessageBar::divider_file, Transparency::Opaque);
        std::ranges::transform(MessageBar::health_files, bar.health.begin(),
                               [&](const char* file) { return art(game, file, Transparency::GreenKey); });
        bar.text_font = bitmap_font(game, MessageBar::text_font_slot);
        bar.number_font = bitmap_font(game, MessageBar::number_font_slot);
        bar.critical_word = name_of(strings_, MessageBar::critical_string);
        bar.dies_word = name_of(strings_, MessageBar::dies_string);
        message_bar_ = std::move(bar);
    }
}

void Ui::tell_hits(Play& play) {
    for (const auto& report : play.take_hit_reports()) {
        const bool is_of_the_player = report.by == level::player_number && report.on != level::player_number;
        if (message_bar_ && is_of_the_player && report.kind == simulation::HitReport::Kind::Damage) {
            const auto* target = actor_of(play, report.on);
            message_bar_->push(ui::MessageBar::Damage{.name = name_of_creature(target != nullptr ? target->creature.kind : 0),
                                                      .amount = report.amount,
                                                      .hit_points = report.left,
                                                      .max_hit_points = report.max_hit_points,
                                                      .killing_blow = report.critical});
        }
    }
}

void Ui::add_hits(float width, float height) {
    if (message_bar_) {
        message_bar_->add(sprites_, {}, width, height);
    }
}

// 1.5C `0041cd20`.
std::string Ui::name_of_creature(std::uint16_t kind) const {
    constexpr std::uint32_t without_a_name = 3000;
    const auto found = monsters_.find(kind);
    return found != monsters_.end() ? found->second : name_of(strings_, without_a_name);
}
