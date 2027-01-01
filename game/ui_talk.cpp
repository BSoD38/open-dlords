#include "ui.h"

#include "engine/formats/text.h"
#include "engine/ui/player_frame.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

namespace {

std::vector<ui::TalkTopic> rows_of(const std::vector<simulation::NpcScript::Topic>& topics) {
    using Kind = simulation::NpcScript::Topic::Kind;
    std::vector<ui::TalkTopic> rows;
    for (const auto& topic : topics) {
        const auto kind = topic.kind == Kind::Offered ? ui::TalkTopic::Kind::Offered
                          : topic.kind == Kind::New   ? ui::TalkTopic::Kind::New
                                                      : ui::TalkTopic::Kind::Asked;
        rows.push_back({kind, topic.text});
    }
    if (!rows.empty()) {
        const auto others = std::ranges::find_if(
            rows, [](const auto& row) { return row.kind != ui::TalkTopic::Kind::Offered; });
        rows.insert(others, ui::TalkTopic{});
    }
    return rows;
}

} // namespace

void Ui::load_talk(const Game& game) {
    using ui::ConversationPage;
    using ui::Transparency;
    using ui::SteamConversation;
    conversation_page_.reset();
    steam_conversation_.reset();
    const auto skin = ui_skin_of(Role::Conversation, skins_, steam_version_);
    if (skin == data::UiSkin::Steam) {
        // The names of the player and of a topic can have letters that the font has not.
        steam_conversation_ =
            SteamConversation{.texture = art(game, SteamConversation::texture_file, Transparency::Alpha),
                              .white = steam_item_frame_->white,
                              .title_font = atlas_font(game, SteamConversation::title_font_number, false),
                              .text_font = atlas_font(game, SteamConversation::text_font_number, true)};
    }
    if (skin != data::UiSkin::Collectors) {
        return;
    }
    const auto marked = [&](std::uint32_t word) { return "\x02 " + name_of(strings_, word) + " \x02"; };
    conversation_page_ =
        ConversationPage{.page = art(game, ConversationPage::page_file, Transparency::GreenKey),
                         .bar = art(game, ConversationPage::bar_file, Transparency::Opaque),
                         .up = art(game, ConversationPage::up_file, Transparency::GreenKey),
                         .skull = art(game, ConversationPage::skull_file, Transparency::GreenKey),
                         .down = art(game, ConversationPage::down_file, Transparency::GreenKey),
                         .lit_cross = art(game, ConversationPage::lit_cross_file, Transparency::GreenKey),
                         .plain_font = item_frame_->text_font,
                         .lit_font = bitmap_font(game, ConversationPage::lit_font_slot),
                         .offered_font = bitmap_font(game, ConversationPage::offered_font_slot),
                         .asked_font = bitmap_font(game, ConversationPage::asked_font_slot),
                         .more_above = formats::filled(
                             name_of(strings_with_places_, ConversationPage::more_above_string), {"\x01", "\x01"}),
                         .new_below = marked(ConversationPage::new_below_string),
                         .more_below = marked(ConversationPage::more_below_string)};
}

void Ui::keep_the_talk_in_step(const Play& play) {
    const auto* talk = play.talk();
    talks_ = talk != nullptr;
    stands_in_a_talk_ = talks_ && !play.goes_by_steam(data::RuleGroup::Conversation);
    const auto speaker = talks_ ? std::optional(talk->speaker) : std::nullopt;
    if (std::exchange(speaker_, speaker) != speaker) {
        talk_scroll_ = {};
    }
    if (talks_) {
        talk_scroll_.keep_in_step(rows_of(talk->topics));
    }
    // Steam `0044df90`, `00452ff0`.
    const bool by_steam = play.talks_by_steam();
    if (std::exchange(talks_by_steam_, by_steam) != by_steam && !shows_a_page() && !shows_text_page()) {
        windows_.close();
        windows_.close_bags();
    }
}

ui::Conversation Ui::shown_talk(const Play& play) const {
    const auto& talk = *play.talk();
    return {.name = name_of_creature(talk.kind),
            .topics = rows_of(talk.topics),
            .replies = talk.replies,
            .said = {},
            .scroll = talk_scroll_};
}

std::vector<ui::SaidLine> Ui::shown_lines(const Play& play) const {
    // Each line has a row of its own, and neither version has room for more.
    constexpr std::size_t most = 14;
    using Kind = simulation::NpcScript::Line::Kind;
    const auto& said = play.said();
    const auto written = [this](const std::string& name) {
        return steam_conversation_ ? ui::PlayerFrame::shown_name(name) : ui::with_ascii_capitals(name);
    };
    std::vector<ui::SaidLine> lines;
    for (std::size_t i = said.size() - std::min(said.size(), most); i < said.size(); ++i) {
        const auto& line = said[i];
        auto text = text_of(line, name_of(items_, static_cast<std::uint32_t>(line.number)), strings_with_places_);
        if (line.kind != Kind::Npc && line.kind != Kind::Player) {
            lines.push_back({ui::SaidLine::Kind::Game, {}, std::move(text)});
            continue;
        }
        const bool of_the_npc = line.kind == Kind::Npc;
        lines.push_back({of_the_npc ? ui::SaidLine::Kind::Npc : ui::SaidLine::Kind::Player,
                         written(of_the_npc ? name_of_creature(line.npc_kind) : play.character().name),
                         std::move(text)});
    }
    return lines;
}

std::optional<ui::TalkSpot> Ui::under_the_talk(const ui::Conversation& shown, float x, float y, float width,
                                               float height) const {
    return conversation_page_ ? conversation_page_->under(shown, x, y, width, height)
                              : ui::SteamConversation::under(shown, x, y, width, height);
}

void Ui::add_talk(const Play& play, float width, float height) {
    auto shown = shown_talk(play);
    shown.said = shown_lines(play);
    const auto lit = under_the_talk(shown, pointer_.x, pointer_.y, width, height);
    if (steam_conversation_) {
        steam_conversation_->add(sprites_, shown, lit, width, height);
        steam_conversation_->add_said(sprites_, shown, shows_steam_equipment(), width, height);
        return;
    }
    conversation_page_->add_said(sprites_, shown, *item_frame_, width, height);
    // 1.5C `0043e300`: a page that the script opens takes the place of this one.
    if (!shows_text_page()) {
        conversation_page_->add(sprites_, shown, *item_frame_, lit, width, height);
    }
}

bool Ui::use_the_talk(const Pointer& pointer, Play& play) {
    using Kind = ui::TalkSpot::Kind;
    const auto width = static_cast<float>(drawn_on_.width);
    const auto height = static_cast<float>(drawn_on_.height);
    const auto shown = shown_talk(play);
    // The replies do not scroll, and hide the topics, which stay where they are.
    const auto scrolled = shown.replies.empty() ? shown.topics : std::vector<ui::TalkTopic>();
    const auto drag = [&] {
        talk_scroll_.drag(ui::ConversationPage::along_the_track(pointer.y, height), shown.topics.size());
    };
    if (!pointer.held) {
        talk_scroll_.let_go();
    } else if (talk_scroll_.is_dragged()) {
        drag();
        return true;
    }
    if (pointer.wheel != 0) {
        talk_scroll_.turn(pointer.wheel, scrolled);
        return true;
    }
    if (pointer.pressed == Pointer::Button::Right && conversation_page_) {
        talk_scroll_.down(scrolled);
        return true;
    }
    const auto spot = pointer.pressed == Pointer::Button::Left
                          ? under_the_talk(shown, pointer.x, pointer.y, width, height)
                          : std::nullopt;
    if (!spot) {
        return false;
    }
    switch (spot->kind) {
    case Kind::Cross: play.end_talk(); break;
    case Kind::Up: talk_scroll_.up(scrolled); break;
    case Kind::Down: talk_scroll_.down(scrolled); break;
    case Kind::Thumb:
        if (shown.replies.empty()) {
            drag();
        }
        break;
    case Kind::Topic: play.ask(shown.topics[spot->index].text); break;
    case Kind::Reply: play.answer(spot->index); break;
    }
    return true;
}

// 1.5C `0043e300`.
// shortcut: these are the default keys of `forward`, `back`, `jump` and `use`; ask the settings once a page can.
void Ui::press_in_the_talk(SDL_Scancode key, Play& play) {
    if (!stands_in_a_talk_ || !conversation_page_ || shows_text_page() || play.talk() == nullptr) {
        return;
    }
    const auto topics = play.talk()->replies.empty() ? rows_of(play.talk()->topics) : std::vector<ui::TalkTopic>();
    switch (key) {
    case SDL_SCANCODE_W:
    case SDL_SCANCODE_UP: talk_scroll_.up(topics); break;
    case SDL_SCANCODE_S:
    case SDL_SCANCODE_DOWN: talk_scroll_.down(topics); break;
    case SDL_SCANCODE_SPACE:
    case SDL_SCANCODE_KP_0:
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT: play.end_talk(); break;
    default: break;
    }
}

bool Ui::talk_keeps_shut(Role window, std::size_t page, Play& play) const {
    if (!windows_.has(window, page)) {
        return false;
    }
    // Steam `00453cd0`: a window closes at once with the conversation that it ends. That of the equipment ends none.
    if (play.talks_by_steam()) {
        const bool stays = window == Role::Inventory || (window == Role::Character && page == OpenWindows::equipment);
        if (!stays) {
            play.end_talk();
        }
        return !stays;
    }
    // 1.5C `0043e300`: the page of the conversation opens that of the quests alone.
    return stands_in_a_talk_ && window != Role::Quests;
}

void Ui::load_remark_box(const Game& game) {
    remark_box_.reset();
    steam_remark_box_.reset();
    const auto skin = ui_skin_of(Role::OverheadTexts, skins_, steam_version_);
    if (skin == data::UiSkin::Collectors) {
        remark_box_ = ui::RemarkBox{.text_font = bitmap_font(game, ui::RemarkBox::text_font_slot)};
    } else if (skin == data::UiSkin::Steam) {
        steam_remark_box_ =
            ui::SteamRemarkBox{.text_font = atlas_font(game, ui::SteamRemarkBox::text_font_number, false)};
    }
}

void Ui::add_remark_box(const Play& play, float width, float height) {
    const auto* remark = play.spoken_lines().overhead();
    if (remark == nullptr) {
        return;
    }
    if (remark_box_) {
        const auto& speaker = play.simulation().actors()[remark->speaker].creature;
        remark_box_->add(sprites_, *item_frame_, name_of(monsters_, speaker.kind), remark->text, width, height);
    } else if (steam_remark_box_) {
        steam_remark_box_->add(sprites_, *steam_item_frame_, remark->text, width, height);
    }
}
