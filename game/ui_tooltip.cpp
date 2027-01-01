#include "ui.h"

#include "engine/rules/combat.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"
#include "engine/ui/steam_frame.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

namespace {

using ui::FrameLine;

// The right and the lower edge of the frame.
constexpr float frame_x = -1260.0F;
constexpr float frame_y = -899.0F;

} // namespace

void Ui::load_tooltip(const Game& game) {
    constexpr std::size_t passage_font_number = 35;
    passage_font_ = atlas_font(game, passage_font_number, false);
}

void Ui::add_tooltip(const Play& play, float width, float height) {
    constexpr ui::Rect frame_of_the_player{12.0F, 16.0F, 275.0F, 121.0F};
    const auto is_under = [this](const ui::Rect& place) { return ui::contains(place, pointer_.x, pointer_.y); };
    if (!steam_version_ || !is_open() || shows_a_page() || at_a_lock_ || ImGui::GetIO().WantCaptureMouse ||
        !is_under({0.0F, 0.0F, width, height})) {
        return;
    }
    if (player_frame_ && is_under(ui::steam_frame::layout_at_the_left(width, height).on_screen(frame_of_the_player))) {
        describe_the_player(play, width, height);
    } else if (std::ranges::none_of(sprites_, is_under, &ui::Sprite::target)) {
        describe_what_is_under_the_pointer(play, width, height);
    }
}

// Steam `00446520`.
void Ui::describe_what_is_under_the_pointer(const Play& play, float width, float height) {
    const auto [prop, item, creature] = play.what_is_at({pointer_.x / width, pointer_.y / height}, width / height);
    if (item) {
        add_description(play.character(), as_carried(*play.simulation().items().find(*item)), frame_x, frame_y, width,
                        height);
    } else if (prop) {
        const auto [name, is_passage] = name_of_prop(play, *prop, true);
        if (is_passage) {
            ui::SteamCanvas(sprites_, {width, height})
                .write_centred(passage_font_, ui::PlayerFrame::shown_name(name), ui::SteamLayout::width / 2.0F, 20.0F);
        } else if (!name.empty()) {
            steam_item_frame_->add(sprites_, std::array{FrameLine{name, FrameLine::Title}}, frame_x, frame_y, width,
                                   height);
        }
    } else if (creature) {
        constexpr std::uint32_t level_word = 5207;
        constexpr std::uint32_t first_type = 1600;
        const auto& actor = play.simulation().actors()[*creature];
        if (const auto* script = actor.life.script(); script != nullptr && play.is_kept_secret(*script)) {
            return;
        }
        const auto name = name_of_actor(actor);
        const auto level = name_of(strings_, level_word) + ' ' + std::to_string(std::max(actor.level(), 1)) + ' ' +
                           name_of(strings_, first_type + actor.kind().type);
        const std::array lines{FrameLine{name, FrameLine::Title}, FrameLine{level}};
        steam_item_frame_->add(sprites_, std::span(lines).first(is_a_chest(actor) ? 1 : 2), frame_x, frame_y, width,
                               height);
    }
}

// Steam `00508d80`.
// shortcut: the kills and the deaths, its last three lines, are left out; add them once the character counts them.
void Ui::describe_the_player(const Play& play, float width, float height) {
    enum : std::uint32_t {
        Health = 5127,
        Mana = 5239,
        Armour = 5114,
        Experience = 5107,
        NextLevel = 5109,
        ResistanceNames = ui::CharacterPage::first_resistance_string,
    };
    const auto& character = play.character();
    const auto with_word = [this](std::uint32_t word, const std::string& value) {
        return name_of(strings_, word) + ": " + value;
    };
    const auto out_of = [](int now, int most) { return std::to_string(now) + '/' + std::to_string(most); };
    const auto armour = rules::CombatRules(true).player_fighter(character, *item_table_).armour;
    auto [name, level] = steam_heading(character, strings_);

    std::vector<std::pair<std::string, FrameLine::Style>> texts{
        {std::move(name), FrameLine::Title},
        {std::move(level), FrameLine::Gold},
        {"", FrameLine::Plain},
        {with_word(Health, out_of(character.hit_points, play.max_hit_points())), FrameLine::Plain},
        {with_word(Mana, out_of(character.mana, play.max_mana())), FrameLine::Plain},
        {with_word(Armour, std::to_string(armour)), FrameLine::Plain},
        {"", FrameLine::Plain},
        {with_word(Experience, std::to_string(character.experience)), FrameLine::Gold},
        {with_word(NextLevel, std::to_string(play.growth().next_level(character).shown)), FrameLine::Gold},
        {"", FrameLine::Plain}};
    const auto resistances = resistances_of(character);
    for (std::size_t i = 0; i < resistances.size(); ++i) {
        const auto percent = [](int value) { return std::to_string(std::min(value, 100)) + '%'; };
        texts.emplace_back(with_word(ResistanceNames + static_cast<std::uint32_t>(i),
                                     percent(resistances[i].second) + " (" + percent(resistances[i].first) + ')'),
                           FrameLine::Green);
    }
    std::vector<FrameLine> lines;
    std::ranges::transform(texts, std::back_inserter(lines),
                           [](const auto& text) { return FrameLine{text.first, text.second}; });
    steam_item_frame_->add(sprites_, lines, frame_x, frame_y, width, height);
}
