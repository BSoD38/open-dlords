#pragma once

#include "engine/data/settings.h"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

// What is open of the windows that open one at a time, and beside it the bags when Steam's part shows the pack:
// docs/systems/ui-pages.md.
class OpenWindows {
public:
    using Role = odl::data::UiRole;

    // The pages of `Role::Inventory` are the tabs of the Collector's Edition. The tab EQUIP has the worn gear beside it.
    static constexpr std::size_t equip_tab = 0;
    static constexpr std::size_t keys_tab = 1;
    // Those of `Role::Character` are two windows of Steam.
    static constexpr std::size_t equipment = 0;
    static constexpr std::size_t classes_and_skills = 1;

    std::optional<Role> window() const { return window_; }
    std::size_t page() const { return page_; }
    // The place in `Character::carried` of the item that the quantity box is open for.
    std::optional<std::size_t> quantity_of() const { return quantity_of_; }
    // In the order in which they were opened.
    std::span<const std::size_t> bags() const { return bags_; }
    bool any() const { return window_ || !bags_.empty(); }
    // Whether the window is a full page of the game or stands in for one. Of a game of Steam only the menu is, which
    // the saved games and the new character stand in for.
    bool has_a_page(bool steam_version) const {
        return window_ && (!steam_version || window_ == Role::SavedGames || window_ == Role::NewCharacter);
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

    void open(Role window, std::size_t page = 0) {
        if (window == Role::Inventory && steam_pack_) {
            // Steam `00453d80`.
            if (bags_.empty()) {
                bags_ = {0, 1, 3, 4, 5, 2};
            }
            return;
        }
        window_ = window;
        page_ = page;
        quantity_of_.reset();
    }
    void open_quantity_box(std::size_t carried) { quantity_of_ = carried; }
    void close_quantity_box() { quantity_of_.reset(); }
    // Closes the window, and leaves the bags.
    void close() {
        window_.reset();
        quantity_of_.reset();
    }
    // Steam `0044c3e0`.
    void toggle_bag(std::size_t bag) {
        if (std::erase(bags_, bag) == 0) {
            bags_.push_back(bag);
        }
    }

    // What the key of a window does. Returns false when it does nothing.
    bool toggle(Role window, std::size_t page = 0) {
        const bool has_pages = window == Role::Character && steam_character_;
        if (window_ == Role::NewCharacter || (page != 0 && !has_pages)) {
            return false;
        }
        if (window == Role::Inventory && !bags_.empty()) {
            bags_.clear();
        } else if (window_ != window || (has_pages && page_ != page)) {
            open(window, page);
        } else {
            close_by_a_key();
        }
        return true;
    }
    // What Esc does. Returns false when nothing is open.
    bool escape() {
        const bool was_open = any();
        close_by_a_key();
        bags_.clear();
        return was_open;
    }

private:
    // No key closes a page of the Collector's Edition while its quantity box is open (1.5C `004e3480`).
    void close_by_a_key() {
        if (!quantity_of_) {
            close();
        }
    }

    std::optional<Role> window_;
    std::size_t page_ = 0;
    std::optional<std::size_t> quantity_of_;
    std::vector<std::size_t> bags_;
    bool steam_pack_ = false;
    bool steam_character_ = false;
};
