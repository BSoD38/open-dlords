#include "ui.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

namespace {

using Text = OpenWindows::Text;

// The numbers in the text pak. From the first of a quest on, each quest has ten.
constexpr std::uint32_t log_title = 10000;
constexpr std::uint32_t new_quest_title = 10002;
constexpr std::uint32_t no_quests = 10005;
constexpr std::uint32_t first_quest_text = 10000;
constexpr std::uint32_t texts_of_a_quest = 10;
constexpr std::uint32_t task_of_a_quest = 2;

} // namespace

Ui::QuestTexts Ui::texts_of_quest(std::uint32_t quest) const {
    const auto number = first_quest_text + texts_of_a_quest * quest;
    const auto& texts = steam_quest_log_ ? steam_quests_ : quests_;
    const auto task = texts.find(number + task_of_a_quest);
    return {name_of(texts, number), task != texts.end() ? task->second : std::string()};
}

// Steam `00452ff0`, `0044e0b0`; 1.5C `004dbbe0` for another segment.
void Ui::close_a_past_text(const Play& play) {
    const auto* level = play.level();
    const auto segment = level != nullptr && level->place ? level->place->segment : scene::OverworldScene::segment;
    const bool has_talked = talks_ && play.talk() == nullptr;
    if (std::exchange(segment_, segment) != segment || has_talked) {
        windows_.close_text();
    }
}

void Ui::take_texts(Play& play) {
    close_a_past_text(play);
    if (const auto text = play.take_shown_text()) {
        open_text({Text::Of::Item, *text});
    }
    if (const auto quest = play.take_shown_quest()) {
        open_text({Text::Of::Quest, static_cast<std::uint32_t>(*quest)});
        // 1.5C `004e8100`: the page for one quest ends those whose goal is reached too.
        if (!steam_version_) {
            play.open_quest_log();
        }
    }
}

void Ui::open_text(Text text) {
    windows_.open_text(text);
    text_scroll_ = 0;
}

void Ui::load_text_page(const Game& game) {
    using ui::TextPage;
    text_page_.reset();
    if (skin_of(Role::Quests) != data::UiSkin::Collectors) {
        return;
    }
    text_page_ = TextPage{.cross = art(game, TextPage::cross_file, ui::Transparency::GreenKey),
                          .lit_cross = art(game, TextPage::lit_cross_file, ui::Transparency::GreenKey),
                          .giver_font = item_frame_->text_font,
                          .text_font = bitmap_font(game, TextPage::text_font_slot)};
}

std::vector<std::string> Ui::texts_of_the_page() const {
    const auto& text = windows_.text();
    if (text && text->of == Text::Of::Item) {
        return {name_of(quests_, text->number)};
    }
    std::vector<std::string> texts{name_of(quests_, text ? new_quest_title : log_title)};
    const auto add = [&](std::uint32_t quest) {
        auto [name, task] = texts_of_quest(quest);
        // Steam has the two apart, and the Collector's Edition has them in one with a colon between.
        texts.push_back(task.empty() ? std::move(name) : '@' + name + ": " + task);
    };
    if (text) {
        add(text->number);
    } else if (quest_log_) {
        std::ranges::for_each(*quest_log_, add);
    }
    if (texts.size() == 1) {
        texts.push_back(name_of(quests_, no_quests));
    }
    return texts;
}

void Ui::add_text_page(float width, float height) {
    const auto texts = texts_of_the_page();
    text_page_->add(sprites_, {.texts = texts, .of_item = shows_item_text(), .scrolled = text_scroll_}, *item_frame_,
                    pointer_.x, pointer_.y, width, height);
}

void Ui::use_the_text_page(const Pointer& pointer) {
    const auto texts = texts_of_the_page();
    const ui::TextPage::State state{.texts = texts, .of_item = shows_item_text(), .scrolled = text_scroll_};
    if (pointer.wheel != 0) {
        const auto most = static_cast<int>(text_page_->max_scroll(state));
        text_scroll_ = static_cast<std::size_t>(std::clamp(static_cast<int>(text_scroll_) - pointer.wheel, 0, most));
    } else if (pointer.pressed == Pointer::Button::Left &&
               text_page_->is_on_the_cross(state, pointer.x, pointer.y, static_cast<float>(drawn_on_.width),
                                           static_cast<float>(drawn_on_.height))) {
        windows_.close();
    }
}

void Ui::load_steam_quests(const Game& game) {
    using ui::SteamQuestLog;
    using ui::SteamTextPanel;
    steam_text_panel_.reset();
    steam_quest_log_.reset();
    const bool is_shown = skin_of(Role::Quests) == data::UiSkin::Steam;
    windows_.set_steam_texts(is_shown);
    if (!is_shown) {
        return;
    }
    steam_text_panel_ =
        SteamTextPanel{.texture = art(game, SteamTextPanel::texture_file, ui::Transparency::Alpha),
                       .title_font = atlas_font(game, SteamTextPanel::title_font_number, false),
                       .name_font = atlas_font(game, SteamTextPanel::name_font_number, false),
                       .task_font = atlas_font(game, SteamTextPanel::task_font_number, false),
                       .text_font = atlas_font(game, SteamTextPanel::text_font_number, false),
                       .new_quest_title = name_of(steam_strings_, SteamTextPanel::new_quest_string)};
    steam_quest_log_ =
        SteamQuestLog{.texture = art(game, SteamQuestLog::texture_file, ui::Transparency::Alpha),
                      .white = texture({1, 1, false, std::vector(4, std::byte{255})}),
                      .title_font = steam_text_panel_->title_font,
                      .name_font = atlas_font(game, SteamQuestLog::name_font_number, false),
                      .lit_name_font = atlas_font(game, SteamQuestLog::lit_name_font_number, false),
                      .chosen_name_font = steam_text_panel_->name_font,
                      .task_font = steam_text_panel_->task_font,
                      .title = name_of(steam_strings_, SteamQuestLog::title_string),
                      .page_word = name_of(steam_strings_, SteamQuestLog::page_string)};
}

void Ui::add_steam_text_panel(float width, float height) {
    const auto lit = is_open() ? ui::SteamTextPanel::under(pointer_.x, pointer_.y, width, height) : std::nullopt;
    const auto number = windows_.text()->number;
    if (shows_item_text()) {
        steam_text_panel_->add_item(sprites_, name_of(quests_, number), lit, width, height);
    } else {
        const auto [name, task] = texts_of_quest(number);
        steam_text_panel_->add_quest(sprites_, name, task, lit, width, height);
    }
}

bool Ui::press_the_steam_text_panel(const Pointer& pointer) {
    // While nothing frees the pointer, a press is an attack.
    if (!shows_steam_text_panel() || !is_open() || !pointer.pressed) {
        return false;
    }
    const auto spot = ui::SteamTextPanel::under(pointer.x, pointer.y, static_cast<float>(drawn_on_.width),
                                                static_cast<float>(drawn_on_.height));
    if (spot == ui::SteamTextPanel::Spot::Cross && pointer.pressed == Pointer::Button::Left) {
        windows_.close_text();
    }
    return spot.has_value();
}

ui::SteamQuestLog::State Ui::shown_quests(std::vector<std::string>& names, std::string& task) const {
    if (quest_log_) {
        std::ranges::transform(*quest_log_, std::back_inserter(names),
                               [this](std::uint32_t quest) { return texts_of_quest(quest).name; });
        if (chosen_quest_) {
            task = texts_of_quest((*quest_log_)[*chosen_quest_]).task;
        }
    }
    const auto last_page = ui::SteamQuestLog::page_count(names.size()) - 1;
    return {.names = names, .page = std::min(quest_page_, last_page), .chosen = chosen_quest_, .task = task};
}

void Ui::add_steam_quest_log(float width, float height) {
    std::vector<std::string> names;
    std::string task;
    const auto shown = shown_quests(names, task);
    const auto lit = steam_quest_log_->pressed(shown, pointer_.x, pointer_.y, width, height);
    steam_quest_log_->add(sprites_, shown, lit, width, height);
}

// Steam `00455277`, `00455417`.
void Ui::press_the_steam_quest_log(float x, float y) {
    using Kind = ui::SteamQuestLog::Spot::Kind;
    std::vector<std::string> names;
    std::string task;
    const auto shown = shown_quests(names, task);
    const auto press = steam_quest_log_->pressed(shown, x, y, static_cast<float>(drawn_on_.width),
                                                 static_cast<float>(drawn_on_.height));
    if (!press) {
        return;
    }
    switch (press->kind) {
    case Kind::Cross: windows_.close(); break;
    case Kind::PageBack: quest_page_ = shown.page - std::min(shown.page, std::size_t{1}); break;
    case Kind::PageOn:
        quest_page_ = std::min(shown.page + 1, ui::SteamQuestLog::page_count(names.size()) - 1);
        break;
    case Kind::Quest: chosen_quest_ = press->index; break;
    }
}
