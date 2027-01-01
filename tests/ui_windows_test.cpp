#include <doctest/doctest.h>

#include "game/ui_windows.h"

#include <cstddef>
#include <vector>

namespace {

using Role = odl::data::UiRole;
using Bags = std::vector<std::size_t>;

Bags bags_of(const OpenWindows& windows) { return {windows.bags().begin(), windows.bags().end()}; }

} // namespace

TEST_CASE("each key opens its window in place of the one that is open, and closes it again") {
    OpenWindows windows;
    CHECK(!windows.any());
    CHECK(!windows.escape());
    for (const auto key : {Role::Quests, Role::Inventory, Role::Spells, Role::Character}) {
        CAPTURE(static_cast<int>(key));
        CHECK(windows.toggle(key));
        CHECK(windows.window() == key);
        CHECK(windows.any());
        CHECK(windows.toggle(key));
        CHECK(!windows.any());
        windows.toggle(key);
        CHECK(windows.escape());
        CHECK(!windows.any());
        windows.toggle(key);
    }
    CHECK(windows.window() == Role::Character);
    // Only Steam has a window for the classes and skills alone.
    CHECK(!windows.toggle(Role::Character, OpenWindows::classes_and_skills));
    CHECK(windows.window() == Role::Character);
}

TEST_CASE("every window of the Collector's Edition is a page, and of those of Steam only what stands in for the menu") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        OpenWindows windows;
        windows.set_steam_parts(steam, steam);
        CHECK(!windows.has_a_page(steam));
        for (const auto window : {Role::Quests, Role::Inventory, Role::Spells, Role::Character}) {
            CAPTURE(static_cast<int>(window));
            windows.open(window);
            REQUIRE(windows.any());
            CHECK(windows.has_a_page(steam) != steam);
            windows.escape();
        }
        for (const auto window : {Role::SavedGames, Role::NewCharacter}) {
            windows.open(window);
            CHECK(windows.has_a_page(steam));
            windows.escape();
        }
    }
}

TEST_CASE("no key opens a window over the creation of a character, and Esc closes it") {
    OpenWindows windows;
    windows.open(Role::NewCharacter);
    CHECK(!windows.toggle(Role::Inventory));
    CHECK(windows.window() == Role::NewCharacter);
    CHECK(windows.escape());
    CHECK(!windows.any());
}

TEST_CASE("the pack of the Collector's Edition opens on a tab, and its key closes it on any") {
    OpenWindows windows;
    windows.toggle(Role::Inventory);
    CHECK(windows.page() == OpenWindows::equip_tab);
    windows.open(Role::Inventory, 4);
    CHECK(windows.page() == 4);
    CHECK(windows.toggle(Role::Inventory));
    CHECK(!windows.any());
    windows.open(Role::Inventory, OpenWindows::keys_tab);
    windows.toggle(Role::Character);
    CHECK(windows.page() == 0);
    windows.toggle(Role::Inventory);
    CHECK(windows.page() == OpenWindows::equip_tab);
}

TEST_CASE("while the quantity box is open neither Esc nor the key of the pack closes the page") {
    OpenWindows windows;
    windows.toggle(Role::Inventory);
    windows.open_quantity_box(7);
    CHECK(windows.quantity_of() == 7);
    CHECK(windows.escape());
    CHECK(windows.toggle(Role::Inventory));
    CHECK(windows.window() == Role::Inventory);
    CHECK(windows.quantity_of() == 7);
    windows.close_quantity_box();
    CHECK(windows.window() == Role::Inventory);
    CHECK(windows.escape());
    CHECK(!windows.any());

    windows.open(Role::Inventory);
    windows.open_quantity_box(7);
    windows.toggle(Role::Character);
    CHECK(windows.window() == Role::Character);
    CHECK(!windows.quantity_of());
}

TEST_CASE("Steam has one window at a time and beside it the bags in the order in which they were opened") {
    OpenWindows windows;
    windows.set_steam_parts(true, true);
    CHECK(windows.toggle(Role::Character));
    CHECK(windows.page() == OpenWindows::equipment);
    CHECK(windows.toggle(Role::Character, OpenWindows::classes_and_skills));
    CHECK(windows.window() == Role::Character);
    CHECK(windows.page() == OpenWindows::classes_and_skills);
    CHECK(windows.toggle(Role::Inventory));
    CHECK(windows.window() == Role::Character);
    CHECK(bags_of(windows) == Bags{0, 1, 3, 4, 5, 2});
    CHECK(windows.toggle(Role::Character, OpenWindows::classes_and_skills));
    CHECK(!windows.window());
    CHECK(windows.any());

    windows.toggle_bag(1);
    windows.toggle_bag(0);
    windows.toggle_bag(1);
    CHECK(bags_of(windows) == Bags{3, 4, 5, 2, 1});
    CHECK(windows.toggle(Role::Inventory));
    CHECK(!windows.any());

    windows.toggle_bag(5);
    windows.toggle(Role::Quests);
    CHECK(windows.escape());
    CHECK(!windows.any());

    windows.toggle_bag(5);
    windows.open(Role::Inventory);
    CHECK(bags_of(windows) == Bags{5});
}

TEST_CASE("a window closes when another part comes to show it, and no other window does") {
    OpenWindows windows;
    windows.open(Role::NewCharacter);
    windows.set_steam_parts(true, true);
    CHECK(windows.window() == Role::NewCharacter);
    windows.close();
    windows.open(Role::Inventory);
    windows.toggle(Role::Character);
    windows.set_steam_parts(false, true);
    CHECK(bags_of(windows).empty());
    CHECK(windows.window() == Role::Character);
    windows.set_steam_parts(false, false);
    CHECK(!windows.any());
    windows.open(Role::Inventory);
    windows.open_quantity_box(0);
    windows.set_steam_parts(false, false);
    CHECK(windows.window() == Role::Inventory);
    CHECK(!windows.quantity_of());
}
