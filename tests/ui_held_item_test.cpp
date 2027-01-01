#include <doctest/doctest.h>

#include "game/ui_held_item.h"

#include "engine/data/character.h"

#include <algorithm>
#include <cstdint>
#include <optional>

namespace {

using odl::data::Character;
using Action = HeldItem::Asked::Action;
using Asked = HeldItem::Asked;
using Button = Pointer::Button;

// Invented items in the slots 3, 4 and 60.
Character player() {
    Character character;
    character.carried = {{.item = 11, .slot = 3}, {.item = 12, .slot = 4}, {.item = 13, .amount = 5, .slot = 60}};
    return character;
}

Pointer pressed(Button button) { return {.held = button == Button::Left, .pressed = button}; }
Pointer released() { return {.released = Button::Left}; }
constexpr std::optional<HeldItem::Slot> beside{};

} // namespace

TEST_CASE("an item that is picked up and let go over another slot is moved there") {
    const auto character = player();
    HeldItem held;
    CHECK(!held.use(pressed(Button::Left), 3, character));
    CHECK(held.item() == 3);
    // On its way.
    CHECK(!held.use({.held = true}, 7, character));
    CHECK(held.use(released(), 7, character) == Asked{Action::Move, 3, 7});
    CHECK(!held.item());
    // The next release is not of a drag.
    CHECK(!held.use(released(), 8, character));
}

TEST_CASE("an item that is let go over its own slot or beside the slots stays on the pointer until the next press on a "
          "slot") {
    const auto character = player();
    for (const auto over : {std::optional<HeldItem::Slot>(3), beside}) {
        CAPTURE(over.has_value());
        HeldItem held;
        held.use(pressed(Button::Left), 3, character);
        CHECK(!held.use(released(), over, character));
        CHECK(held.item() == 3);
        CHECK(!held.use({}, 4, character));
        CHECK(!held.use(pressed(Button::Left), beside, character));
        CHECK(!held.use(released(), 4, character));
        CHECK(held.item() == 3);

        auto put_back = held;
        CHECK(!put_back.use(pressed(Button::Left), 3, character));
        CHECK(!put_back.item());
        CHECK(!put_back.use(released(), 4, character));

        // The slot that it goes to can have an item, which is not picked up then.
        CHECK(held.use(pressed(Button::Left), 4, character) == Asked{Action::Move, 3, 4});
        CHECK(!held.item());
        CHECK(!held.use(released(), 5, character));
    }
}

TEST_CASE("nothing is picked up from an empty slot or beside the slots") {
    const auto character = player();
    HeldItem held;
    CHECK(!held.use(pressed(Button::Left), 5, character));
    CHECK(!held.use(pressed(Button::Left), beside, character));
    CHECK(!held.item());
    CHECK(!held.use(released(), 3, character));
}

TEST_CASE("a right press drops the item on the pointer wherever it is, and else asks to use the item under it") {
    const auto character = player();
    for (const auto over : {std::optional<HeldItem::Slot>(4), beside}) {
        CAPTURE(over.has_value());
        HeldItem held;
        held.use(pressed(Button::Left), 3, character);
        CHECK(held.use(pressed(Button::Right), over, character) == Asked{Action::Drop, 3, 3});
        CHECK(!held.item());
        CHECK(!held.use(released(), 7, character));
    }
    HeldItem held;
    CHECK(held.use(pressed(Button::Right), 60, character) == Asked{Action::Use, 60, 60});
    CHECK(!held.use(pressed(Button::Right), 61, character));
    CHECK(!held.use(pressed(Button::Right), beside, character));
    CHECK(!held.item());
}

TEST_CASE("the pointer mends each item that is pressed until a right press or until the kit is gone") {
    auto character = player();
    HeldItem held;
    held.mend_with(60, character);
    CHECK(held.kit() == 60);
    CHECK(!held.item());
    CHECK(held.use(pressed(Button::Left), 3, character) == Asked{Action::Mend, 60, 3});
    CHECK(!held.use(released(), 4, character));
    CHECK(held.use(pressed(Button::Left), 4, character) == Asked{Action::Mend, 60, 4});
    CHECK(!held.use(pressed(Button::Left), 5, character));
    CHECK(!held.use(pressed(Button::Left), beside, character));
    CHECK(held.kit() == 60);

    auto ended = held;
    CHECK(!ended.use(pressed(Button::Right), 3, character));
    CHECK(!ended.kit());
    CHECK(ended.use(pressed(Button::Right), 3, character) == Asked{Action::Use, 3, 3});

    character.carried.pop_back();
    held.check(character);
    CHECK(!held.kit());
    held.mend_with(60, character);
    CHECK(!held.kit());
}

TEST_CASE("what goes onto a quick slot is put down by the release that ends its drag, and then by a press alone") {
    const auto character = player();
    HeldItem held;
    held.take_quick_item(11, true);
    auto let_go_elsewhere = held;
    CHECK(held.puts_down(released()));
    CHECK(!held.puts_down(released()));

    CHECK(!let_go_elsewhere.use(released(), 7, character));
    CHECK(let_go_elsewhere.quick_item() == 11);
    CHECK(!let_go_elsewhere.puts_down(released()));
    CHECK(let_go_elsewhere.puts_down(pressed(Button::Left)));

    HeldItem off_a_slot;
    off_a_slot.take_quick_item(11);
    CHECK(!off_a_slot.puts_down(released()));
}

TEST_CASE("an item on the pointer is known by its slot, and is let go once it is not there") {
    auto character = player();
    HeldItem held;
    held.use(pressed(Button::Left), 3, character);
    std::ranges::reverse(character.carried);
    character.carried.front().amount = 1;
    held.check(character);
    CHECK(held.item() == 3);
    CHECK(held.use(released(), 9, character) == Asked{Action::Move, 3, 9});

    SUBCASE("because it is gone") {
        held.use(pressed(Button::Left), 3, character);
        character.carried.pop_back();
        CHECK(!held.use(released(), 9, character));
        CHECK(!held.item());
    }
    SUBCASE("because another item is in its place") {
        held.use(pressed(Button::Left), 3, character);
        character.carried.back().item = 14;
        held.check(character);
        CHECK(!held.item());
    }
    SUBCASE("because the window of the program has lost the focus") {
        held.use(pressed(Button::Left), 3, character);
        held.let_go();
        CHECK(!held.use(pressed(Button::Left), 9, character));
        CHECK(!held.item());
    }
}

TEST_CASE("what comes off a quick slot stays on the pointer over the slots of the pack, and a right press only lets it "
          "go") {
    auto character = player();
    HeldItem held;
    held.take_quick_item(12);
    CHECK(!held.item());
    CHECK(!held.use(pressed(Button::Left), 3, character));
    CHECK(!held.puts_down(released()));
    CHECK(held.quick_item() == 12);
    CHECK(!held.use(pressed(Button::Right), 3, character));
    CHECK(held.is_empty());

    held.take_quick_item(12);
    character.carried.erase(character.carried.begin() + 1);
    held.check(character);
    CHECK(held.is_empty());

    // An item of the pack is put down by the release that ends its drag, and then by a press.
    held.use(pressed(Button::Left), 3, character);
    CHECK(held.quick_item() == 0);
    CHECK(held.puts_down(released()));
    CHECK(!held.puts_down(released()));
    CHECK(held.puts_down(pressed(Button::Left)));
}
