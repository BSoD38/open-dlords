#pragma once

#include "engine/data/settings.h"
#include "engine/ui/message_box.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

// What is open of the windows that open one at a time, beside it the bags when Steam's part shows the pack, and over
// them the message box: docs/systems/ui/pages.md.
class OpenWindows {
public:
    using Role = odl::data::UiRole;
    using Message = odl::ui::MessageBox::Message;
    using Answer = odl::ui::MessageBox::Answer;

    // The pages of `Role::Inventory` are the tabs of the Collector's Edition. The tab EQUIP has the worn gear beside it.
    static constexpr std::size_t equip_tab = 0;
    static constexpr std::size_t keys_tab = 1;
    // Those of `Role::Character` are two windows of Steam.
    static constexpr std::size_t equipment = 0;
    static constexpr std::size_t classes_and_skills = 1;
    // Those of `Role::SavedGames`.
    static constexpr std::size_t list_to_load = 0;
    static constexpr std::size_t menu_in_play = 1;
    static constexpr std::size_t list_before_a_game = 2;

    // The text of an item, by its number in the text pak, or a quest that an NPC has just given.
    struct Text {
        enum class Of : std::uint8_t { Item, Quest };

        Of of;
        std::uint32_t number;

        bool operator==(const Text&) const = default;
    };

    // The two pages of the Collector's Edition that have no skins. They open like a window, in place of any other.
    enum class CollectorsPage : std::uint8_t { Mouse, Help };

    std::optional<Role> window() const { return window_; }
    std::optional<CollectorsPage> collectors_page() const { return collectors_page_; }
    // Whether the main menu is open, or a screen that leads back to it.
    bool in_the_menu() const {
        return window_ == Role::MainMenu || window_ == Role::NewCharacter || window_ == Role::Options ||
               (window_ == Role::SavedGames && page_ == list_before_a_game);
    }
    std::size_t page() const { return page_; }
    // The place in `Character::carried` of the item that the quantity box is open for.
    std::optional<std::size_t> quantity_of() const { return quantity_of_; }
    // In the order in which they were opened.
    std::span<const std::size_t> bags() const { return bags_; }
    // A page in place of the window. With Steam's part it lies over the windows instead, and leaves the keys and the
    // pointer to the game.
    const std::optional<Text>& text() const { return text_; }
    bool any() const { return window_ || collectors_page_ || (text_ && !steam_texts_) || !bags_.empty(); }
    // Whether the window is a full page of the game or stands in for one, or a message box is open. Of a game of Steam
    // only the menus, the saved games and the new character are pages. A text in Steam's part is none in either
    // version.
    bool has_a_page(bool steam_version) const { return box() != nullptr || has_a_page_below_the_box(steam_version); }
    bool has_a_page_below_the_box(bool steam_version) const {
        return collectors_page_ || (text_ && !steam_version && !steam_texts_) ||
               (window_ && (!steam_version || window_ == Role::SavedGames || in_the_menu()));
    }

    // Opens the message box, after any that is open. Once it has closed, `answered` gets the answer.
    void ask(Message message, std::function<void(Answer)> answered = {}) {
        boxes_.push_back({std::move(message), std::move(answered), {}, 0.0F});
    }
    // What the message box shows, or null when none is open.
    const Message* box() const { return boxes_.empty() ? nullptr : &boxes_.front().message; }
    // Closes the message box at the next `advance`, or after `seconds`. Returns false when it already has an answer.
    bool answer_the_box(Answer answer, float seconds = 0) {
        auto& box = boxes_.front();
        if (box.answer) {
            return false;
        }
        box.answer = answer;
        box.seconds_left = seconds;
        return true;
    }
    void advance(float seconds) {
        if (boxes_.empty() || !boxes_.front().answer || (boxes_.front().seconds_left -= seconds) > 0.0F) {
            return;
        }
        const auto closed = std::move(boxes_.front());
        boxes_.erase(boxes_.begin());
        if (closed.answered) {
            closed.answered(*closed.answer);
        }
    }

    // Whether Steam's parts show the pack and the character. A window whose part changes is closed.
    void set_steam_parts(bool pack, bool character) {
        if ((pack != steam_pack_ && window_ == Role::Inventory) ||
            (character != steam_character_ && window_ == Role::Character)) {
            close();
        }
        if (!pack) {
            bags_.clear();
        }
        quantity_of_.reset();
        steam_pack_ = pack;
        steam_character_ = character;
    }

    // Whether Steam's part shows a text.
    void set_steam_texts(bool steam) {
        if (steam != steam_texts_) {
            text_.reset();
        }
        steam_texts_ = steam;
    }

    // Whether a key opens this page of `window`: only Steam's part for the character has a second one.
    bool has(Role window, std::size_t page) const {
        return page == 0 || (window == Role::Character && steam_character_);
    }

    void open(Role window, std::size_t page = 0) {
        if (window == Role::Inventory && steam_pack_) {
            // Steam `00453d80`.
            if (bags_.empty()) {
                bags_ = {0, 1, 3, 4, 5, 2};
            }
            return;
        }
        close();
        window_ = window;
        page_ = page;
    }
    void open(CollectorsPage page) {
        close();
        collectors_page_ = page;
    }
    void open_text(Text text) {
        if (!steam_texts_) {
            close();
        }
        text_ = text;
    }
    void close_text() { text_.reset(); }
    void open_quantity_box(std::size_t carried) { quantity_of_ = carried; }
    void close_quantity_box() { quantity_of_.reset(); }
    // Closes the window or the page, and leaves the bags.
    void close() {
        window_.reset();
        collectors_page_.reset();
        if (!steam_texts_) {
            text_.reset();
        }
        quantity_of_.reset();
    }
    // The same as the player closes it: what belongs to the main menu leads back to it, and nothing closes that.
    void go_back() {
        const bool leads_to_the_menu = in_the_menu();
        close();
        if (leads_to_the_menu) {
            open(Role::MainMenu);
        }
    }
    void close_bags() { bags_.clear(); }
    // Steam `0044c3e0`.
    void toggle_bag(std::size_t bag) {
        if (std::erase(bags_, bag) == 0) {
            bags_.push_back(bag);
        }
    }

    // What the key of a window does. Returns false when it does nothing.
    bool toggle(Role window, std::size_t page = 0) {
        // 1.5C `004e7750`, `004e8100`: behind a page of a text no key opens a window, and that of the quest log closes
        // a new quest.
        if (text_ && !steam_texts_) {
            const bool closes = window == Role::Quests && text_->of == Text::Of::Quest;
            if (closes) {
                close();
            }
            return closes;
        }
        // Steam `0041b120`.
        if (window == Role::Quests) {
            close_text();
        }
        const bool in_a_menu = in_the_menu() || window_ == Role::SavedGames;
        if (in_a_menu || collectors_page_ || !has(window, page)) {
            return false;
        }
        if (window == Role::Inventory && !bags_.empty()) {
            bags_.clear();
        } else if (window_ != window || (window == Role::Character && page_ != page)) {
            open(window, page);
        } else {
            close_by_a_key();
        }
        return true;
    }
    // What Esc does. Returns false when nothing is open.
    bool escape() {
        if (text_) {
            text_.reset();
            return true;
        }
        const bool was_open = any();
        close_by_a_key();
        bags_.clear();
        return was_open;
    }

private:
    struct Box {
        Message message;
        std::function<void(Answer)> answered;
        std::optional<Answer> answer;
        float seconds_left = 0;
    };

    // No key closes a page of the Collector's Edition while its quantity box is open (1.5C `004e3480`).
    void close_by_a_key() {
        if (!quantity_of_) {
            go_back();
        }
    }

    std::optional<Role> window_;
    std::size_t page_ = 0;
    std::optional<CollectorsPage> collectors_page_;
    std::optional<std::size_t> quantity_of_;
    std::optional<Text> text_;
    std::vector<std::size_t> bags_;
    // The first one is shown.
    std::vector<Box> boxes_;
    bool steam_pack_ = false;
    bool steam_character_ = false;
    bool steam_texts_ = false;
};
