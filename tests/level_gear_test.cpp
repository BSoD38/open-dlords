#include "inhabitants.h"

#include "engine/level/creatures.h"
#include "engine/level/gear.h"
#include "engine/model/placement.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace odl;
using data::AttachmentTable;
using data::ItemRecord;
using formats::LevelObjects;
using formats::MonsterRecord;
using level::Attachment;
using Kind = formats::LevelObjects::Kind;

namespace {

// The numbers given, one after another, and after them 99s. `made` counts the rolls.
level::Roll rolls(std::vector<std::uint32_t> numbers, std::size_t* made = nullptr) {
    return [numbers = std::move(numbers), next = std::size_t{0}, made]() mutable {
        if (made != nullptr) {
            ++*made;
        }
        return next < numbers.size() ? numbers[next++] : 99U;
    };
}

MonsterRecord record_with(std::vector<MonsterRecord::Gear> gear, std::int16_t body = 0) {
    MonsterRecord record;
    record.body = body;
    record.gear = std::move(gear);
    return record;
}

enum Item : std::uint16_t {
    Sword = 1,
    Buckler,
    Helmet,
    Wig,
    Feathers,
    Pauldrons,
    ArmBands,
    RightPauldron,
    LeftPauldron,
    Ruby,
    DoorKey,
    Torch,
    HiddenSword,
    Charm,
    Loaf,
    Mist,
    Phantom,
};

ItemRecord item(ItemRecord::Category category, std::uint16_t kind, std::uint16_t world_model,
                std::uint32_t flags = ItemRecord::ShownOnCharacter, std::uint16_t body_variant = 0) {
    ItemRecord record;
    record.category = category;
    record.kind = kind;
    record.world_model = world_model;
    record.flags = flags;
    record.body_variant = body_variant;
    return record;
}

struct Tables {
    data::ItemTable items;
    data::ItemModelTable models;
    AttachmentTable attachments;

    level::GearTables gear() const { return {items, models, attachments}; }
};

// Body 0 has a shield and its shoulders high; body 1 has no shield, its shoulders low, a sword
// of its own and no shoulder pieces of its own, and is never mirrored.
Tables tables() {
    Tables made;
    made.items.items = {item(ItemRecord::Weapon, 0, 1),
                        item(ItemRecord::Shield, 0, 2),
                        item(ItemRecord::Armour, 5, 3),
                        item(ItemRecord::Armour, 6, 4, ItemRecord::ShownOnCharacter | ItemRecord::WornInPlaceOfHair),
                        item(ItemRecord::Armour, 6, 5),
                        item(ItemRecord::Armour, 7, 6),
                        item(ItemRecord::Armour, 7, 6, ItemRecord::ShownOnCharacter, 6),
                        item(ItemRecord::Armour, 8, 7),
                        item(ItemRecord::Armour, 9, 8),
                        item(ItemRecord::Key, 1, 9),
                        item(ItemRecord::Key, 0, 9),
                        item(ItemRecord::Light, 0, 10),
                        item(ItemRecord::Weapon, 0, 1, 0),
                        item(ItemRecord::Special, 1, 9),
                        item(ItemRecord::Food, 0, 1),
                        item(ItemRecord::Weapon, 0, 0),
                        item(ItemRecord::Weapon, 0, 40)};
    for (std::size_t i = 0; i < 16; ++i) {
        made.models.models.push_back({"piece" + std::to_string(i) + ".gr2", 1.0F});
    }
    for (std::size_t i = 0; i <= level::Gem; ++i) {
        made.attachments.sockets.push_back("Socket" + std::to_string(i));
    }
    made.attachments.bodies = {{true, std::uint8_t{3}, 12, 11}, {false, std::nullopt, 17, 16}};
    made.attachments.other_bodies = {true, std::uint8_t{2}, 12, 11};
    made.attachments.replacements = {{1, 1, 11}};
    made.attachments.shoulder_pairs = {{0, 6, 13, 14}};
    return made;
}

std::vector<Attachment> shown(const Tables& tables, std::vector<std::uint16_t> worn, std::int16_t body = 0,
                              std::vector<MonsterRecord::Gear> gear = {}) {
    return level::attachments_of(record_with(std::move(gear), body), worn, tables.gear());
}

} // namespace

TEST_CASE("a monster starts with the pieces of its record's gear that its rolls bring") {
    SUBCASE("each by its chance, with a roll for every piece that has a placement") {
        const auto record = record_with({{1, 100, 5}, {4, 50, 6}, {0, 100, 7}, {6, 25, 8}});
        std::size_t made = 0;
        CHECK(level::rolled_gear(record, rolls({0, 49, 24}, &made)) == std::vector<std::uint16_t>{5, 6, 8});
        CHECK(made == 3);
        CHECK(level::rolled_gear(record, rolls({99, 50, 25})) == std::vector<std::uint16_t>{5});
    }
    SUBCASE("of two pieces for one placement the later that comes up, where the first came") {
        const auto record = record_with({{4, 100, 6}, {1, 100, 5}, {4, 50, 7}});
        CHECK(level::rolled_gear(record, rolls({0, 0, 0})) == std::vector<std::uint16_t>{7, 5});
        CHECK(level::rolled_gear(record, rolls({0, 0, 99})) == std::vector<std::uint16_t>{6, 5});
        CHECK(level::rolled_gear(record_with({{1, 100, 5}, {1, 100, 0}}), rolls({0, 0})).empty());
    }
    SUBCASE("the chance is a signed byte") {
        CHECK(level::rolled_gear(record_with({{1, 200, 5}, {2, 0, 6}, {3, 1, 7}}), rolls({0, 0, 0})) ==
              std::vector<std::uint16_t>{7});
    }
    SUBCASE("a placement past those the game keeps is rolled for and brings nothing") {
        std::size_t made = 0;
        CHECK(level::rolled_gear(record_with({{16, 100, 5}, {15, 100, 6}}), rolls({0, 0}, &made)) ==
              std::vector<std::uint16_t>{6});
        CHECK(made == 2);
    }
    SUBCASE("no more than a creature wears") {
        std::vector<MonsterRecord::Gear> gear;
        for (std::uint8_t placement = 1; placement <= 12; ++placement) {
            gear.push_back({placement, 100, static_cast<std::uint16_t>(20 + placement)});
        }
        const auto worn = level::rolled_gear(record_with(gear), rolls(std::vector<std::uint32_t>(12, 0)));
        REQUIRE(worn.size() == level::most_worn);
        CHECK(worn.front() == 21);
        CHECK(worn.back() == 30);
    }
}

TEST_CASE("seeded rolls are from 0 to 99 and the same for the same seed") {
    const auto one = level::seeded_roll(77);
    const auto same = level::seeded_roll(77);
    const auto other = level::seeded_roll(78);
    bool differs = false;
    std::vector<bool> came(100, false);
    for (int i = 0; i < 4000; ++i) {
        const auto roll = one();
        REQUIRE(roll < 100);
        CHECK(same() == roll);
        differs = differs || other() != roll;
        came[roll] = true;
    }
    CHECK(differs);
    CHECK(came == std::vector<bool>(100, true));
}

TEST_CASE("a creature shows what it wears where the game attaches it") {
    const auto made = tables();

    SUBCASE("a weapon in the hand that the record's gear gives it") {
        CHECK(shown(made, {Sword}) == std::vector<Attachment>{{Sword, 1, level::RightHand}});
        CHECK(shown(made, {Sword}, 0, {{1, 100, Sword}}) == std::vector<Attachment>{{Sword, 1, level::RightHand}});
        CHECK(shown(made, {Sword}, 0, {{4, 100, Sword}, {2, 100, Sword}, {1, 100, Sword}}) ==
              std::vector<Attachment>{{Sword, 1, level::LeftHand}});
        // One that the record keeps for shooting stays out of the hands.
        CHECK(shown(made, {Sword}, 0, {{6, 100, Sword}, {1, 100, Sword}}).empty());
    }
    SUBCASE("a shield at the socket of the body, where the body has one") {
        CHECK(shown(made, {Buckler}) == std::vector<Attachment>{{Buckler, 2, std::uint8_t{3}}});
        CHECK(shown(made, {Buckler}, 1).empty());
        CHECK(shown(made, {Buckler}, 9) == std::vector<Attachment>{{Buckler, 2, std::uint8_t{2}}});
    }
    SUBCASE("a helm on the head, and a head piece there or in place of the hair") {
        CHECK(shown(made, {Helmet, Wig, Feathers}) ==
              std::vector<Attachment>{{Helmet, 3, level::Helm}, {Wig, 4, std::nullopt}, {Feathers, 5, level::Helm}});
    }
    SUBCASE("a pair of shoulder pieces as the model of each side, the left before the right") {
        CHECK(shown(made, {Pauldrons}) ==
              std::vector<Attachment>{{Pauldrons, 14, std::uint8_t{12}}, {Pauldrons, 13, std::uint8_t{11}}});
        // A body that the game has no pieces of its own for shows the item's model on both.
        CHECK(shown(made, {Pauldrons}, 1) ==
              std::vector<Attachment>{{Pauldrons, 6, std::uint8_t{17}}, {Pauldrons, 6, std::uint8_t{16}}});
        CHECK(shown(made, {ArmBands}) == std::vector<Attachment>{{ArmBands, 13, level::RightUpperArm},
                                                                 {ArmBands, 14, level::LeftUpperArm}});
    }
    SUBCASE("a single shoulder piece on its side") {
        CHECK(shown(made, {RightPauldron, LeftPauldron}, 1) ==
              std::vector<Attachment>{{RightPauldron, 7, std::uint8_t{16}}, {LeftPauldron, 8, std::uint8_t{17}}});
    }
    SUBCASE("a gem at its socket, and a key or a light in the left hand") {
        CHECK(shown(made, {Ruby, DoorKey, Torch, Charm}) ==
              std::vector<Attachment>{{Ruby, 9, level::Gem},
                                      {DoorKey, 9, level::LeftHand},
                                      {Torch, 10, level::LeftHand},
                                      {Charm, 9, level::Gem}});
    }
    SUBCASE("as the model that the game shows on the body in place of the item's") {
        CHECK(shown(made, {Sword}, 1) == std::vector<Attachment>{{Sword, 11, level::RightHand}});
    }
    SUBCASE("nothing of what is not shown on a creature, is no item or has no model") {
        CHECK(shown(made, {HiddenSword, Loaf, Mist, Phantom, 0, 18}).empty());
    }
    SUBCASE("nothing at a socket that the table does not have") {
        auto fewer = made;
        fewer.attachments.sockets.resize(level::Helm);
        CHECK(shown(fewer, {Helmet, Sword, Pauldrons}) == std::vector<Attachment>{{Sword, 1, level::RightHand}});
    }
    SUBCASE("of ten items at the most, in sixteen places at the most") {
        std::vector<std::uint16_t> worn(12, Sword);
        CHECK(shown(made, worn).size() == level::most_worn);
        worn.assign(12, Pauldrons);
        CHECK(shown(made, worn).size() == level::most_attachments);
    }
}

TEST_CASE("a monster of an odd number is drawn mirrored unless its body is left as it is") {
    const auto made = tables();
    CHECK(level::mirrored(9, 0, made.attachments));
    CHECK(!level::mirrored(10, 0, made.attachments));
    CHECK(!level::mirrored(9, 1, made.attachments));
    CHECK(level::mirrored(9, 30, made.attachments));
    CHECK(level::mirrored(9, -1, made.attachments));
    // The party's members come before the monsters.
    CHECK(!level::mirrored(7, 0, made.attachments));
    CHECK(level::first_placed_creature == 8);
}

TEST_CASE("a monster is made with its number, mirrored and dressed where the gear's tables are given") {
    const auto made = tables();
    const auto gear = made.gear();
    const auto monsters =
        monsters_of({{0, 0, 0, 0, {{1, 100, Sword}, {4, 100, Buckler}}}, {1, 0, 0, 0, {{1, 100, Sword}}}});
    const auto bodies = bodies_of({2.0F, 3.0F});
    const level::RestingPlace nowhere = [](const formats::Vec3&) { return std::optional<formats::Vec3>(); };
    const formats::Vec3 place{100.0F, 20.0F, -40.0F};
    const formats::Vec3 turned{0.0F, 300.0F, 0.0F};

    SUBCASE("an even one as its body is, with what its record's gear gives it") {
        const auto creature = level::spawned({1, place, turned, 0, 12}, monsters, bodies, false, nowhere, &gear);
        REQUIRE(creature);
        CHECK(creature->number == 12);
        CHECK(!creature->mirrored);
        CHECK(creature->placement == model::placement(place, turned, 2.0F));
        CHECK(creature->gear ==
              std::vector<Attachment>{{Sword, 1, level::RightHand}, {Buckler, 2, std::uint8_t{3}}});
    }
    SUBCASE("an odd one with its first axis turned round") {
        const auto creature = level::spawned({1, place, turned, 0, 13}, monsters, bodies, false, nowhere, &gear);
        REQUIRE(creature);
        CHECK(creature->mirrored);
        CHECK(creature->placement == model::mirrored(model::placement(place, turned, 2.0F)));
        const auto left_as_it_is = level::spawned({2, place, turned, 0, 13}, monsters, bodies, false, nowhere, &gear);
        CHECK(!left_as_it_is->mirrored);
        CHECK(left_as_it_is->placement == model::placement(place, turned, 3.0F));
        CHECK(left_as_it_is->gear == std::vector<Attachment>{{Sword, 11, level::RightHand}});
    }
    SUBCASE("dressed the same each time it is made") {
        const auto by_chance = monsters_of({{0, 0, 0, 0, {{1, 50, Sword}, {4, 50, Buckler}, {7, 50, Helmet}}}});
        std::vector<std::vector<Attachment>> dressed;
        for (std::uint32_t number = 8; number < 40; ++number) {
            const auto once = level::spawned({1, place, turned, 0, number}, by_chance, bodies, false, nowhere, &gear);
            const auto again = level::spawned({1, place, turned, 0, number}, by_chance, bodies, false, nowhere, &gear);
            CHECK(once->gear == again->gear);
            dressed.push_back(once->gear);
        }
        // And not all alike.
        CHECK(std::adjacent_find(dressed.begin(), dressed.end(), std::not_equal_to<>()) != dressed.end());
    }
    SUBCASE("bare and as its body is without them") {
        const auto creature = level::spawned({1, place, turned, 0, 13}, monsters, bodies, false, nowhere);
        CHECK(creature->number == 13);
        CHECK(!creature->mirrored);
        CHECK(creature->gear.empty());
        CHECK(creature->placement == model::placement(place, turned, 2.0F));
    }
}

TEST_CASE("the monsters of a level are numbered in the order of its file, the ones it cannot make too") {
    const auto made = tables();
    const auto gear = made.gear();
    const auto monsters = monsters_of({{0}});
    const auto bodies = bodies_of({1.0F});
    formats::LevelBsp bsp;
    LevelObjects objects;
    objects.objects = {{Kind::Monster, 1, {}, {}, {level::KeepsItsPlace, 0, 0, 0}},
                       {Kind::Prop, 1, {}, {}, {}},
                       {Kind::Monster, 7, {}, {}, {level::KeepsItsPlace, 0, 0, 0}},
                       {Kind::Item, 1, {}, {}, {}},
                       {Kind::Monster, 1, {}, {}, {level::KeepsItsPlace, 0, 0, 0}},
                       {Kind::Monster, 1, {}, {}, {level::KeepsItsPlace, 0, 0, 0}}};

    const auto placed = level::placed_creatures(objects, monsters, bodies, bsp, false, &gear);
    CHECK(placed.refused == 1);
    REQUIRE(placed.creatures.size() == 3);
    CHECK(placed.creatures[0].number == 8);
    CHECK(placed.creatures[1].number == 10);
    CHECK(placed.creatures[2].number == 11);
    CHECK(!placed.creatures[0].mirrored);
    CHECK(placed.creatures[2].mirrored);

    SUBCASE("from the number that the levels loaded before it leave") {
        const auto later = level::placed_creatures(objects, monsters, bodies, bsp, false, &gear, 21);
        CHECK(later.creatures[0].number == 21);
        CHECK(later.creatures[0].mirrored);
        CHECK(later.creatures[1].number == 23);
    }
}
