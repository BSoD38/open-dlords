#pragma once

#include "ui_pointer.h"

#include "engine/data/character.h"

#include <cstdint>
#include <optional>
#include <utility>

// What the pointer holds over the bags, the worn gear and the quick slots of the Steam version (steam `00453d80`): an
// item to move or to drop, a repair kit to mend with, or what goes onto a quick slot, which is still in the pack. That
// comes off another quick slot, or is a spell of the spellbook. The first two are known by their `data::PackSlot`, as
// `Character::carried` changes its order.
class HeldItem {
public:
    using Slot = std::uint16_t;
    struct Asked {
        enum class Action : std::uint8_t { Move, Drop, Mend, Use };
        Action action;
        // Of the item that is moved, dropped or used, and of the kit.
        Slot from;
        // Where the item is moved, and what is mended.
        Slot to;

        bool operator==(const Asked&) const = default;
    };

    // The slot of the item on the pointer, and that of the kit while the pointer mends.
    std::optional<Slot> item() const { return !mends_ ? slot_ : std::nullopt; }
    std::optional<Slot> kit() const { return mends_ ? slot_ : std::nullopt; }
    // The number of the item that goes onto a quick slot, 0 for none.
    std::int32_t quick_item() const { return !slot_ ? item_ : 0; }
    bool is_empty() const { return item_ == 0; }

    // `is_dragged` says that a press of the left button took it, whose release over a quick slot puts it down.
    void take_quick_item(std::int32_t item, bool is_dragged = false) {
        let_go();
        item_ = item;
        is_dragged_ = is_dragged;
    }
    // Whether the event puts down what it holds where the pointer is: a left press, or the release that ends a drag.
    bool puts_down(const Pointer& pointer) {
        return pointer.pressed == Pointer::Button::Left ||
               (pointer.released == Pointer::Button::Left && std::exchange(is_dragged_, false));
    }
    void mend_with(Slot kit, const odl::data::Character& character) {
        pick_up(kit, character);
        mends_ = slot_.has_value();
    }
    // The item stays in its slot.
    void let_go() { *this = {}; }
    // Lets go of an item that is no longer in its slot, or that the player no longer has.
    void check(const odl::data::Character& character) {
        if (slot_ ? item_in(*slot_, character) != item_ : !is_empty() && !character.carries(item_)) {
            let_go();
        }
    }

    // What an event of the mouse asks for, with the pointer over the slot `over` or beside the slots.
    std::optional<Asked> use(const Pointer& pointer, std::optional<Slot> over, const odl::data::Character& character) {
        using Action = Asked::Action;
        check(character);
        const bool is_over_item = over && item_in(*over, character) != 0;
        if (pointer.pressed == Pointer::Button::Right) {
            const auto held = item();
            const bool was_empty = is_empty();
            let_go();
            if (held) {
                return Asked{Action::Drop, *held, *held};
            }
            return was_empty && is_over_item ? std::optional(Asked{Action::Use, *over, *over}) : std::nullopt;
        }
        if (quick_item() != 0) {
            is_dragged_ = is_dragged_ && pointer.released != Pointer::Button::Left;
            return std::nullopt;
        }
        if (pointer.pressed == Pointer::Button::Left && over) {
            if (mends_) {
                return is_over_item ? std::optional(Asked{Action::Mend, *slot_, *over}) : std::nullopt;
            }
            if (slot_) {
                return put_down(*over);
            }
            pick_up(*over, character);
            is_dragged_ = slot_.has_value();
        } else if (pointer.released == Pointer::Button::Left && std::exchange(is_dragged_, false) && over &&
                   over != slot_) {
            return put_down(*over);
        }
        return std::nullopt;
    }

private:
    // 0 for an empty slot.
    static std::int32_t item_in(Slot slot, const odl::data::Character& character) {
        const auto place = character.place_in(slot);
        return place ? character.carried[*place].item : 0;
    }
    void pick_up(Slot slot, const odl::data::Character& character) {
        let_go();
        item_ = item_in(slot, character);
        slot_ = item_ != 0 ? std::optional(slot) : std::nullopt;
    }
    std::optional<Asked> put_down(Slot to) {
        const Slot from = *slot_;
        let_go();
        return from != to ? std::optional(Asked{Asked::Action::Move, from, to}) : std::nullopt;
    }

    std::optional<Slot> slot_;
    // The number of the item that was in the slot, or that goes onto a quick slot. 0 when the pointer holds nothing.
    std::int32_t item_ = 0;
    bool mends_ = false;
    // The left button has been down since it picked the item up.
    bool is_dragged_ = false;
};
