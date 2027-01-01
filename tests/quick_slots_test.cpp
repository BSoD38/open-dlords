#include "game_data.h"
#include "installs.h"

#include "engine/rules/quick_slots.h"

#include "engine/data/character_rules.h"
#include "engine/formats/io.h"
#include "engine/rules/making.h"
#include "engine/rules/spell_book.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <random>

namespace {

using odl::data::Character;
using odl::data::ItemRecord;
using Carried = Character::Carried;
using Place = std::optional<std::size_t>;
using Count = std::optional<int>;

constexpr std::uint16_t ward = 7;
constexpr std::uint8_t stone_kind = 2;

struct Player {
    bool steam;
    odl::data::ItemTable items{};
    odl::data::SpellTable spells{};
    Character character{};

    ItemRecord& record(std::int32_t item) { return items.items[static_cast<std::size_t>(item) - 1]; }
    // Adds an item of its own to the table, and returns its number.
    std::int32_t make(std::uint16_t category, std::uint32_t quantity = 1) {
        ItemRecord added;
        added.category = category;
        added.quantity = quantity;
        items.items.push_back(added);
        return static_cast<std::int32_t>(items.items.size());
    }
    std::size_t carry(const Carried& carried) {
        character.carried.push_back(carried);
        return character.carried.size() - 1;
    }

    bool fits(const Carried& carried) const { return odl::rules::fits_a_quick_slot(carried, items, steam); }
    bool put(std::size_t slot, std::size_t place) {
        return odl::rules::put_on_quick_slot(character, slot, place, items, steam);
    }
    std::int32_t item_on(std::size_t slot) const {
        return odl::rules::item_on_quick_slot(character, slot, items, steam);
    }
    Place place_of(std::size_t slot) const {
        return odl::rules::place_of_quick_slot(character, slot, items, steam);
    }
    Count count_on(std::size_t slot) const {
        return odl::rules::count_on_quick_slot(character, slot, items, spells, steam);
    }
    void empty_gone() { odl::rules::empty_gone_quick_slots(character, items, steam); }
};

} // namespace

TEST_CASE("a quick slot takes what can be used of the pack, and in the Steam version spells only from the book") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Player player{steam};
        for (std::uint16_t category = 1; category <= ItemRecord::ClassAbility; ++category) {
            CAPTURE(category);
            const auto item = player.make(category);
            const bool in_both = category == ItemRecord::Potion || category == ItemRecord::Scroll ||
                                 category == ItemRecord::Food || category == ItemRecord::Light;
            const bool is_a_spell = category == ItemRecord::ArcaneSpell || category == ItemRecord::Crystal ||
                                    category == ItemRecord::NetherSpell || category == ItemRecord::RuneSpell;
            CHECK(player.fits({.item = item}) == (in_both || (!steam && is_a_spell)));
            CHECK(player.fits({.item = item, .learned = true}));
            CHECK(!player.fits({.item = item, .duplicate = true}));
            player.record(item).invoke = 1;
            CHECK(player.fits({.item = item}));
        }
        const auto mana_crystal = player.make(ItemRecord::Crystal);
        player.record(mana_crystal).use_effect = ItemRecord::RestoreMagic;
        CHECK(player.fits({.item = mana_crystal}));
    }
}

TEST_CASE("an item leaves its quick slot for another one in the Collector's Edition, and is on both in Steam") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Player player{steam};
        const auto potion = player.make(ItemRecord::Potion);
        const auto scroll = player.make(ItemRecord::Scroll);
        player.carry({.item = potion, .amount = 3});
        player.carry({.item = scroll});
        player.carry({.item = player.make(ItemRecord::Key)});

        CHECK(player.put(0, 0));
        CHECK(player.put(7, 1));
        CHECK(player.item_on(0) == potion);
        CHECK(player.item_on(7) == scroll);
        // The potion takes the place of the scroll.
        CHECK(player.put(7, 0));
        CHECK(player.item_on(0) == (steam ? potion : 0));
        CHECK(player.item_on(7) == potion);
        CHECK(player.put(7, 0));
        CHECK(player.item_on(7) == potion);

        const auto before = player.character.quick_slots;
        CHECK(!player.put(1, 2));
        CHECK(!player.put(1, 3));
        CHECK(!player.put(24, 0));
        CHECK(player.character.quick_slots == before);
        CHECK(player.put(8, 1) == steam);
        CHECK(player.put(23, 1) == steam);
    }
}

TEST_CASE("the slot of an item that is gone is empty in the Collector's Edition, and waits for another in Steam") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Player player{steam};
        const auto potion = player.make(ItemRecord::Potion);
        const auto scroll = player.make(ItemRecord::Scroll);
        player.carry({.item = potion});
        player.carry({.item = scroll});
        REQUIRE(player.put(0, 0));
        REQUIRE(player.put(1, 1));

        player.empty_gone();
        CHECK(player.place_of(0) == 0);
        CHECK(player.place_of(1) == 1);
        player.character.carried.erase(player.character.carried.begin());
        CHECK(player.place_of(0) == std::nullopt);
        CHECK(player.count_on(0) == std::nullopt);
        CHECK(player.place_of(1) == 0);
        player.empty_gone();
        CHECK(player.item_on(0) == (steam ? potion : 0));
        CHECK(player.item_on(1) == scroll);

        player.carry({.item = potion, .amount = 2});
        CHECK(player.place_of(0) == (steam ? Place(1) : std::nullopt));
        CHECK(player.count_on(0) == (steam ? Count(2) : std::nullopt));
    }
}

TEST_CASE("a use of a quick slot takes the worn one of two rings, the spell of the book, and no duplicate") {
    Player player{true};
    const auto ring = player.make(ItemRecord::Jewellery);
    player.record(ring).invoke = ItemRecord::by_charges;
    const auto page = player.make(ItemRecord::ArcaneSpell);
    player.carry({.item = ring});
    player.carry({.item = page});
    player.character.quick_slots = {ring, page};
    CHECK(player.place_of(0) == 0);
    CHECK(player.place_of(1) == std::nullopt);
    player.carry({.item = page, .learned = true});
    player.carry({.item = ring, .worn = true});
    player.carry({.item = ring, .worn = true});
    CHECK(player.place_of(0) == 3);
    CHECK(player.place_of(1) == 2);

    player.steam = false;
    player.character.carried = {{.item = page, .duplicate = true}, {.item = page}};
    CHECK(player.place_of(1) == 1);
}

TEST_CASE("a quick slot of the Collector's Edition counts the uses that are left") {
    Player player{false};
    player.spells.spells.push_back({.number = ward, .school = odl::data::SpellSchool::Rune});
    player.spells.stones = {{ward, 0, {{stone_kind, 50}}}};
    const auto page = player.make(ItemRecord::ArcaneSpell, 2);
    const auto crystal = player.make(ItemRecord::Crystal, 300);
    player.record(crystal).charges_per_use = 100;
    const auto ring = player.make(ItemRecord::Jewellery, 9);
    player.record(ring).invoke = ItemRecord::by_charges;
    const auto rune = player.make(ItemRecord::RuneSpell);
    player.record(rune).use_effect = ItemRecord::OtherSpell;
    player.record(rune).use_parameter = ward;
    const auto stone = player.make(ItemRecord::Rune, 100);
    player.record(stone).kind = stone_kind;
    const auto food = player.make(ItemRecord::Food);
    const auto mixture = player.make(ItemRecord::NetherSpell);

    player.character.carried = {{.item = page, .amount = 2, .spent = 1}, {.item = crystal, .spent = 101},
                                {.item = ring, .spent = 9},              {.item = rune},
                                {.item = stone, .amount = 2, .spent = 20}, {.item = food, .amount = 4},
                                {.item = mixture, .amount = 0}};
    player.character.quick_slots = {page, crystal, ring, rune, food, mixture};
    const std::array<Count, 7> expected{3, 1, 0, 3, 4, 0, std::nullopt};
    for (std::size_t slot = 0; slot < expected.size(); ++slot) {
        CAPTURE(slot);
        CHECK(player.count_on(slot) == expected[slot]);
    }
}

TEST_CASE("a quick slot of Steam counts potions and scrolls alone") {
    Player player{true};
    for (const std::uint16_t category : {ItemRecord::Potion, ItemRecord::Scroll, ItemRecord::Food}) {
        player.carry({.item = player.make(category), .amount = 5});
        REQUIRE(player.put(player.character.carried.size() - 1, player.character.carried.size() - 1));
    }
    player.carry({.item = player.make(ItemRecord::ArcaneSpell), .learned = true});
    REQUIRE(player.put(3, 3));
    CHECK(player.count_on(0) == 5);
    CHECK(player.count_on(1) == 5);
    CHECK(player.count_on(2) == std::nullopt);
    CHECK(player.count_on(3) == std::nullopt);
}

TEST_CASE("a quick slot with a number that no item has counts as empty") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Player player{steam};
        const auto potion = player.make(ItemRecord::Potion);
        player.items.items.emplace_back();
        const auto undefined = static_cast<std::int32_t>(player.items.count());
        constexpr auto lowest = std::numeric_limits<std::int32_t>::min();
        constexpr auto highest = std::numeric_limits<std::int32_t>::max();
        player.character.quick_slots = {-1, undefined, undefined + 1, lowest, highest, potion};
        for (const auto item : player.character.quick_slots) {
            player.carry({.item = item});
        }
        for (std::size_t slot = 0; slot < 5; ++slot) {
            CAPTURE(slot);
            CHECK(player.item_on(slot) == 0);
            CHECK(player.place_of(slot) == std::nullopt);
            CHECK(player.count_on(slot) == std::nullopt);
            CHECK(!player.put(6, slot));
        }
        CHECK(player.place_of(5) == 5);
        player.character.quick_slots[23] = potion;
        CHECK(player.item_on(23) == (steam ? potion : 0));
        CHECK(player.item_on(24) == 0);
        CHECK(player.place_of(24) == std::nullopt);
        player.empty_gone();
        CHECK(player.item_on(5) == potion);
        CHECK((player.character.quick_slots[0] == 0) == !steam);
    }
}

TEST_CASE("a quick slot of Steam is shaded without what its item needs, and while the item cools down") {
    using odl::rules::CasterState;
    using odl::rules::SpellBook;
    Player player{true};
    const auto potion = player.make(ItemRecord::Potion);
    player.record(potion).cooldown_ms = 4000;
    const auto ring = player.make(ItemRecord::Jewellery);
    player.record(ring).invoke = ItemRecord::by_charges;
    player.carry({.item = potion, .cooldown = 1.0F});
    player.carry({.item = ring});
    player.carry({.item = player.make(ItemRecord::RuneSpell), .learned = true});
    player.carry({.item = player.make(ItemRecord::ClassAbility), .learned = true});
    for (std::size_t place = 0; place < 4; ++place) {
        REQUIRE(player.put(place, place));
    }
    const odl::data::Spell touch{.number = 115};
    const odl::data::Spell sneak{.number = odl::rules::sneak};
    const std::array spells{SpellBook::Entry{.place = 2, .spell = &touch, .casts = {}, .mana = 30},
                            SpellBook::Entry{.place = 3, .spell = &sneak, .casts = {}}};
    using State = odl::rules::QuickSlotState;
    const auto state = [&](std::size_t slot, const CasterState& now = {}) {
        return odl::rules::state_of_quick_slot(player.character, slot, player.items, spells, now);
    };
    const State usable{.is_usable = true};
    const State out_of_place{.is_out_of_place = true};
    CHECK(state(4) == State{});
    CHECK(state(0) == State{.is_usable = true, .wait = 0.25F});
    CHECK(state(1) == State{});
    player.character.carried[1].worn = true;
    CHECK(state(1) == usable);
    player.character.mana = 29;
    CHECK(state(2) == State{});
    player.character.mana = 30;
    CHECK(state(2) == usable);
    CHECK(state(2, {.target_in_reach = false}) == out_of_place);
    CHECK(state(2, {.has_a_target = false, .target_in_reach = false}) == usable);
    CHECK(state(3) == usable);
    CHECK(state(3, {.in_combat = true}) == out_of_place);
}

RELEASE_TEST_CASE("game data: the kit of each class fills quick slots of Steam with what can be used from there") {
    using odl::formats::read_file;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto imported = imported_from(root);
        const auto rules = odl::data::CharacterRules::parse(read_file(imported / odl::data::CharacterRules::file_name));
        const auto items = odl::data::ItemTable::parse(read_file(imported / odl::data::ItemTable::file_name));
        const auto spells = odl::data::SpellTable::parse(read_file(imported / odl::data::SpellTable::file_name));
        std::minstd_rand random;
        for (std::uint8_t first_class = 1; first_class <= 4; ++first_class) {
            CAPTURE(first_class);
            auto character = odl::rules::new_character(rules, items, steam, {"", 0, false, first_class}, random);
            odl::rules::SpellBook(steam, items, spells).learn_the_kit(character);
            std::size_t filled = 0;
            for (std::size_t slot = 0; slot < character.quick_slots.size(); ++slot) {
                CAPTURE(slot);
                const bool has_an_item = character.quick_slots[slot] != 0;
                CHECK(odl::rules::place_of_quick_slot(character, slot, items, steam).has_value() == has_an_item);
                filled += has_an_item ? 1 : 0;
            }
            CHECK((filled >= 4) == steam);
            CHECK((filled == 0) == !steam);
            // The potions of everyone's kit are on the keys − and =.
            CHECK((odl::rules::count_on_quick_slot(character, 10, items, spells, steam) == 3) == steam);
            CHECK((odl::rules::count_on_quick_slot(character, 11, items, spells, steam) == 1) == steam);
        }
    }
}
