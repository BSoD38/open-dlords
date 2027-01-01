#include "ui.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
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

ui::SteamCombatText::Kind text_kind_of(const simulation::HitReport& report) {
    using Reported = simulation::HitReport::Kind;
    using enum ui::SteamCombatText::Kind;
    switch (report.kind) {
    case Reported::Damage: return report.critical ? CriticalDamage : Damage;
    case Reported::Missed: return Missed;
    case Reported::Dodged: return Dodged;
    case Reported::Parried: return Parried;
    case Reported::Blocked: return Blocked;
    case Reported::Healed: return Healed;
    }
    return Damage;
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
    steam_combat_text_.reset();
    if (ui_skin_of(Role::Notices, skins_, steam_version_) == data::UiSkin::Steam) {
        using ui::SteamCombatText;
        steam_combat_text_.emplace();
        std::ranges::transform(SteamCombatText::font_numbers, steam_combat_text_->fonts.begin(),
                               [&](std::size_t number) { return atlas_font(game, number, false); });
        std::ranges::transform(SteamCombatText::word_strings, steam_combat_text_->words.begin(),
                               [this](std::uint32_t number) { return name_of(strings_, number); });
    }
}

void Ui::advance_hits(float seconds) {
    if (message_bar_) {
        message_bar_->advance(seconds);
    }
    if (steam_combat_text_) {
        steam_combat_text_->advance(seconds);
    }
}

void Ui::tell_hits(Play& play) {
    const auto reports = play.take_hit_reports();
    const auto* level = play.level();
    const std::pair scene(play.loads(), level != nullptr ? level->place : assets::LevelPlace{});
    if (std::exchange(scene_of_the_hits_, scene) != scene) {
        if (steam_combat_text_) {
            steam_combat_text_->clear();
        }
        return;
    }
    for (const auto& report : reports) {
        if (steam_combat_text_) {
            steam_combat_text_->push(text_kind_of(report), report.on, report.on == level::player_number, report.amount);
        }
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

// Steam `00453d80`, at `004560a3`.
void Ui::tell_why_not(rules::Refusal refusal) {
    using Kind = ui::SteamCombatText::Kind;
    const bool cannot_now = refusal == rules::Refusal::InCombat;
    if (steam_combat_text_ && (cannot_now || refusal == rules::Refusal::NeedsTarget)) {
        steam_combat_text_->push(cannot_now ? Kind::CannotNow : Kind::NeedsTarget, level::player_number, true);
    }
}

void Ui::add_hits(const Play& play, float width, float height) {
    if (message_bar_) {
        message_bar_->add(sprites_, {}, width, height);
    }
    if (steam_combat_text_) {
        using Place = ui::SteamCombatText::Place;
        const auto over = [&](const formats::Vec3& feet, float body_height) {
            const auto at = play.on_screen(feet + formats::Vec3{0.0F, 0.75F * body_height, 0.0F}, width / height);
            return at ? std::optional(Place{at->x * width, at->y * height}) : std::nullopt;
        };
        const auto place_of = [&](std::uint32_t number) -> std::optional<Place> {
            if (number == level::player_number) {
                const auto& movement = play.player().movement;
                return over(movement.drawn_feet(), movement.body().height);
            }
            const auto* actor = actor_of(play, number);
            return actor != nullptr ? over(actor->creature.position, actor->life.body_height()) : std::nullopt;
        };
        steam_combat_text_->add(sprites_, place_of, width, height);
    }
}

// 1.5C `0041cd20`.
std::string Ui::name_of_creature(std::uint16_t kind) const {
    constexpr std::uint32_t without_a_name = 3000;
    const auto found = monsters_.find(kind);
    return found != monsters_.end() ? found->second : name_of(strings_, without_a_name);
}
