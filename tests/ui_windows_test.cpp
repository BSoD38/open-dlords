#include <doctest/doctest.h>

#include "game/ui_windows.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace {

using Role = odl::data::UiRole;
using Answer = OpenWindows::Answer;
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

TEST_CASE("every window of the Collector's Edition is a page, and of those of Steam only the menus") {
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
        for (const auto window : {Role::SavedGames, Role::NewCharacter, Role::MainMenu}) {
            windows.open(window);
            CHECK(windows.has_a_page(steam));
            windows.close();
        }
    }
}

TEST_CASE("no key opens a window over the menus, the saved games and the new character") {
    for (const auto window : {Role::MainMenu, Role::NewCharacter, Role::SavedGames}) {
        OpenWindows windows;
        windows.open(window);
        CHECK(!windows.toggle(Role::Inventory));
        CHECK(windows.window() == window);
    }
}

TEST_CASE("the page of the mouse and the help take the place of a window, and no key opens one over them") {
    using Page = OpenWindows::CollectorsPage;
    for (const auto page : {Page::Mouse, Page::Help}) {
        OpenWindows windows;
        windows.open(Role::Quests);
        windows.open(page);
        CHECK(windows.collectors_page() == page);
        CHECK(!windows.window());
        CHECK(windows.any());
        CHECK(windows.has_a_page(false));
        CHECK(!windows.toggle(Role::Inventory));
        CHECK(windows.collectors_page() == page);
        CHECK(windows.escape());
        CHECK(!windows.any());
    }
}

TEST_CASE("Esc leads from the new character, the options and the saved games before a game to the main menu, which it "
          "does not close") {
    OpenWindows windows;
    CHECK(!windows.in_the_menu());
    for (const auto window : {Role::MainMenu, Role::NewCharacter, Role::Options, Role::SavedGames}) {
        windows.open(window, window == Role::SavedGames ? OpenWindows::list_before_a_game : 0);
        CHECK(windows.in_the_menu());
        CHECK(windows.escape());
        CHECK(windows.window() == Role::MainMenu);
    }
    for (const auto page : {OpenWindows::list_to_load, OpenWindows::menu_in_play}) {
        windows.open(Role::SavedGames, page);
        CHECK(!windows.in_the_menu());
        CHECK(windows.escape());
        CHECK(!windows.any());
    }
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

TEST_CASE("a text is a page in place of the window, which Escape closes before the bags and no key of a window but that of "
          "the quest log for a new quest") {
    using Text = OpenWindows::Text;
    constexpr Text letter{Text::Of::Item, 1020};
    constexpr Text new_quest{Text::Of::Quest, 5};
    OpenWindows windows;
    windows.open(Role::Inventory);
    windows.open_text(letter);
    CHECK(windows.text() == letter);
    CHECK(!windows.window());
    CHECK(windows.any());
    CHECK(windows.has_a_page(false));
    CHECK(!windows.toggle(Role::Quests));
    CHECK(!windows.toggle(Role::Inventory));
    CHECK(windows.text() == letter);
    CHECK(windows.escape());
    CHECK(!windows.any());

    windows.open_text(new_quest);
    CHECK(!windows.toggle(Role::Inventory));
    CHECK(windows.toggle(Role::Quests));
    CHECK(!windows.any());

    OpenWindows with_a_bag;
    with_a_bag.set_steam_parts(true, true);
    with_a_bag.toggle_bag(5);
    with_a_bag.open_text(letter);
    CHECK(with_a_bag.escape());
    CHECK(!with_a_bag.text());
    CHECK(bags_of(with_a_bag) == Bags{5});
}

TEST_CASE("with Steam's part a text lies over the windows and takes no key but Escape and that of the quest log") {
    constexpr OpenWindows::Text letter{OpenWindows::Text::Of::Item, 1020};
    OpenWindows windows;
    windows.set_steam_parts(true, true);
    windows.set_steam_texts(true);
    windows.open_text(letter);
    CHECK(!windows.any());
    CHECK(!windows.has_a_page(true));
    CHECK(!windows.has_a_page(false));
    CHECK(windows.toggle(Role::Character));
    CHECK(windows.toggle(Role::Inventory));
    CHECK(windows.text() == letter);
    windows.close();
    CHECK(windows.text() == letter);
    CHECK(windows.escape());
    CHECK(!windows.text());
    CHECK(windows.any());

    windows.open_text(letter);
    CHECK(windows.toggle(Role::Quests));
    CHECK(!windows.text());
    CHECK(windows.window() == Role::Quests);

    windows.open_text(letter);
    windows.set_steam_texts(false);
    CHECK(!windows.text());
}

TEST_CASE("whoever opens the message box gets the first answer, once the box has closed") {
    OpenWindows windows;
    std::optional<Answer> answer;
    const auto ask = [&] { windows.ask({.text = "Eat it?", .asks = true}, [&](Answer given) { answer = given; }); };
    ask();
    REQUIRE(windows.box() != nullptr);
    CHECK(windows.box()->text == "Eat it?");
    CHECK(windows.box()->asks);
    windows.advance(100.0F);
    CHECK(windows.box() != nullptr);

    CHECK(windows.answer_the_box(Answer::No, 0.5F));
    CHECK(!windows.answer_the_box(Answer::Yes, 0.5F));
    windows.advance(0.25F);
    CHECK(windows.box() != nullptr);
    CHECK(!answer);
    windows.advance(0.25F);
    CHECK(windows.box() == nullptr);
    CHECK(answer == Answer::No);

    ask();
    CHECK(windows.answer_the_box(Answer::Yes));
    windows.advance(0.0F);
    CHECK(windows.box() == nullptr);
    CHECK(answer == Answer::Yes);
}

TEST_CASE("one message box is open at a time, and an answer can open the next one") {
    OpenWindows windows;
    windows.ask({.text = "first"}, [&](Answer) { windows.ask({.text = "third"}); });
    windows.ask({.text = "second"});
    for (const auto* const text : {"first", "second", "third"}) {
        REQUIRE(windows.box() != nullptr);
        CHECK(windows.box()->text == text);
        windows.answer_the_box(Answer::Yes);
        windows.advance(0.0F);
    }
    CHECK(windows.box() == nullptr);
}

TEST_CASE("the message box is a page over the window that is open, which stays") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        OpenWindows windows;
        windows.ask({.text = "Hot"});
        CHECK(windows.has_a_page(steam));
        CHECK(!windows.any());
        windows.open(Role::Quests);
        windows.answer_the_box(Answer::Yes);
        windows.advance(0.0F);
        CHECK(windows.window() == Role::Quests);
        CHECK(windows.has_a_page(steam) != steam);
    }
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
