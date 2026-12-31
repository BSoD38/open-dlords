#include "inhabitants.h"

#include "engine/level/creatures.h"
#include "engine/level/gear.h"
#include "engine/model/world_transform.h"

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

MonsterRecord record_with(std::vector<MonsterRecord::Gear> gear, std::int16_t body_type = 0) {
    MonsterRecord record;
    record.body_type = body_type;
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
    data::BodyTextureTable textures;

    level::GearTables gear() const { return {items, models, attachments, textures}; }
};

// Body type 0 has a shield and its shoulders high; body type 1 has no shield, its shoulders low, a sword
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
    made.attachments.body_types = {{true, std::uint8_t{3}, 12, 11}, {false, std::nullopt, 17, 16}};
    made.attachments.other_body_types = {true, std::uint8_t{2}, 12, 11};
    made.attachments.replacements = {{1, 1, 11}};
    made.attachments.shoulder_pairs = {{0, 6, 13, 14}};
    return made;
}

std::vector<Attachment> shown(const Tables& tables, std::vector<std::uint16_t> worn, std::int16_t body_type = 0,
                              std::vector<MonsterRecord::Gear> gear = {}) {
    return level::attachments_of(record_with(std::move(gear), body_type), worn, tables.gear());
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
        REQUIRE(worn.size() == level::max_worn);
        CHECK(worn.front() == 21);
        CHECK(worn.back() == 30);
    }
}

TEST_CASE("the rating of a monster's shield is that of the one it wears") {
    data::ItemTable items;
    items.items = {item(ItemRecord::Armour, 0, 1), item(ItemRecord::Shield, 0, 1)};
    items.items[0].armour = 7;
    items.items[1].armour = 5;
    CHECK(level::shield_rating(std::vector<std::uint16_t>{1, 2}, items) == 5);
    CHECK(level::shield_rating(std::vector<std::uint16_t>{1}, items) == 0);
    CHECK(level::shield_rating(std::vector<std::uint16_t>{0, 9}, items) == 0);
}

TEST_CASE("how far a monster strikes is the reach of the weapon in its hand, or how far that shoots") {
    data::ItemTable items;
    items.items = {item(ItemRecord::Weapon, 0, 1), item(ItemRecord::Weapon, 2, 1), item(ItemRecord::Shield, 0, 1)};
    for (auto& one : items.items) {
        one.reach = 1500;
        one.range = 9000;
    }
    const auto reach = [&](std::vector<MonsterRecord::Gear> gear, std::vector<std::uint16_t> worn) {
        return level::weapon_reach(record_with(std::move(gear)), worn, items);
    };
    CHECK(reach({{1, 100, 1}}, {1}) == 1500.0F);
    CHECK(reach({{1, 100, 2}}, {2}) == 9000.0F);
    CHECK(reach({{2, 100, 3}, {1, 100, 1}}, {3, 1}) == 1500.0F);
    CHECK(reach({}, {}) == 0.0F);
    // No reach: the monster did not roll the item, it is not a weapon, it is in the other hand or put away, or it
    // does not exist.
    CHECK(reach({{1, 100, 1}}, {}) == 0.0F);
    CHECK(reach({{1, 100, 3}}, {3}) == 0.0F);
    CHECK(reach({{2, 100, 1}}, {1}) == 0.0F);
    CHECK(reach({{6, 100, 2}}, {2}) == 0.0F);
    CHECK(reach({{1, 100, 9}}, {9}) == 0.0F);
}

TEST_CASE("a monster keeps its bow or thrown weapon put away, with the arrow of a bow") {
    enum : std::uint16_t { blade = 1, bow, arrow, knife, unseen_knife };
    auto made = tables();
    made.items.items = {item(ItemRecord::Weapon, 0, 1), item(ItemRecord::Weapon, 2, 2),
                        item(ItemRecord::Ammunition, 1, 3, 0), item(ItemRecord::Weapon, 1, 4),
                        item(ItemRecord::Weapon, 1, 5, 0)};
    made.items.items[bow - 1].projectile_item = arrow;
    const auto& items = made.items;
    const auto both = record_with({{1, 100, blade}, {6, 100, bow}});
    const std::vector<std::uint16_t> worn{blade, bow};
    CHECK(level::weapon_of(both, worn, items) == blade);
    CHECK(level::ranged_weapon_of(both, worn, items) == bow);
    CHECK(level::ranged_weapon_of(both, std::vector<std::uint16_t>{blade}, items) == 0);
    CHECK(level::ranged_weapon_of(record_with({{6, 100, blade}}), worn, items) == 0);
    // Only the blade is drawn at first.
    CHECK(level::attachments_of(both, worn, made.gear()) == std::vector<Attachment>{{blade, 1, level::RightHand}});
    CHECK(level::put_away_of(both, bow, made.gear()) ==
          std::vector<Attachment>{{bow, 2, level::RightHand}, {arrow, 3, level::LeftHand}});
    CHECK(level::put_away_of(both, 0, made.gear()).empty());

    // A thrown weapon goes in the hand that the body type throws with, whether the item is one shown or not.
    const auto throws_with = [&](std::int16_t body_type, std::uint16_t weapon) {
        return level::put_away_of(record_with({{6, 100, weapon}}, body_type), weapon, made.gear());
    };
    CHECK(throws_with(0, knife) == std::vector<Attachment>{{knife, 4, level::RightHand}});
    CHECK(throws_with(77, knife) == std::vector<Attachment>{{knife, 4, level::LeftHand}});
    CHECK(throws_with(61, knife) == std::vector<Attachment>{{knife, 4, std::uint8_t{7}}});
    CHECK(throws_with(0, unseen_knife) == std::vector<Attachment>{{unseen_knife, 5, level::RightHand}});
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
        // A weapon that the record keeps for shooting stays out of the hands.
        CHECK(shown(made, {Sword}, 0, {{6, 100, Sword}, {1, 100, Sword}}).empty());
    }
    SUBCASE("a shield at the socket of the body type, where the body type has one") {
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
        // A body type without shoulder pieces of its own shows the item's model on both shoulders.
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
    SUBCASE("of ten items at the most, as sixteen attachments at the most") {
        std::vector<std::uint16_t> worn(12, Sword);
        CHECK(shown(made, worn).size() == level::max_worn);
        worn.assign(12, Pauldrons);
        CHECK(shown(made, worn).size() == level::max_attachments);
    }
}

namespace {

enum Garment : std::uint16_t {
    Jerkin = 1,
    Breeches,
    Gauntlets,
    Clogs,
    Sash,
    Mane,
    OpenHelm,
    FullHelm,
    Hauberk,
    StowedHelm,
    Locks,
    Braids,
    Ring,
    OddHelm,
    HiddenJerkin,
    Mark = 936,
};

// Body types 78 and 81 have hair of their own; body type 80 has textures of armour of its own, and body type
// 25 has variants.
Tables wardrobe() {
    Tables made;
    made.items.items.resize(Mark);
    const auto set = [&](Garment number, ItemRecord record, std::uint16_t stance = 0) {
        record.stance = stance;
        made.items.items[number - 1U] = record;
    };
    set(Jerkin, item(ItemRecord::Armour, 0, 0, ItemRecord::ShownOnCharacter, 3));
    set(Breeches, item(ItemRecord::Armour, 1, 0, ItemRecord::ShownOnCharacter, 8));
    set(Gauntlets, item(ItemRecord::Armour, 3, 0, ItemRecord::ShownOnCharacter, 18));
    set(Clogs, item(ItemRecord::Armour, 4, 0, ItemRecord::ShownOnCharacter, 19));
    set(Sash, item(ItemRecord::Jewellery, 2, 0, ItemRecord::ShownOnCharacter, 2));
    set(Mane, item(ItemRecord::Armour, 6, 4, ItemRecord::ShownOnCharacter | ItemRecord::WornInPlaceOfHair, 1));
    set(OpenHelm, item(ItemRecord::Armour, 5, 3), 1);
    set(FullHelm, item(ItemRecord::Armour, 5, 3), 2);
    set(Hauberk, item(ItemRecord::Armour, 0, 0, ItemRecord::ShownOnCharacter, 5));
    set(StowedHelm, item(ItemRecord::Armour, 5, 3, 0), 1);
    set(Locks, item(ItemRecord::Armour, 6, 5, 0));
    set(Braids, item(ItemRecord::Armour, 6, 4, ItemRecord::WornInPlaceOfHair));
    set(Ring, item(ItemRecord::Jewellery, 0, 0, ItemRecord::ShownOnCharacter, 7));
    set(OddHelm, item(ItemRecord::Armour, 5, 3), 6);
    set(HiddenJerkin, item(ItemRecord::Armour, 0, 0, 0, 2));
    set(Mark, item(ItemRecord::Special, 0, 0, 0));
    for (std::size_t i = 0; i < 8; ++i) {
        made.models.models.push_back({"piece" + std::to_string(i) + ".gr2", 1.0F});
    }
    for (std::size_t i = 0; i <= level::Hair; ++i) {
        made.attachments.sockets.push_back("Socket" + std::to_string(i));
    }
    made.attachments.body_types.assign(83, {true, std::uint8_t{2}, 12, 11, {}});
    made.attachments.body_types[78].hair = {Locks, Braids, 0, Locks, 0, Locks};
    made.attachments.body_types[81].hair = {Braids, 0, 0, 0, 0, 0};
    // Hair for a body type that the game does not dress like a player character.
    made.attachments.body_types[0].hair = {Locks, Locks, Locks, Locks, Locks, Locks};
    made.attachments.other_body_types = {true, std::uint8_t{2}, 12, 11, {}};

    const auto armour = [](const std::string& letter) {
        constexpr std::array<const char*, 5> parts = {"Torso", "Legs", "Hands", "Feet", "Waist"};
        data::BodyTextureTable::ArmourSet armour_set;
        for (std::size_t kind = 0; kind < armour_set.size(); ++kind) {
            for (std::size_t part = 0; part < parts.size(); ++part) {
                armour_set[kind][part] = {letter + parts[part], "armour/" + letter + "/",
                                          letter + std::to_string(kind + 1) + parts[part]};
            }
        }
        return armour_set;
    };
    made.textures.armour_sets = {armour("m"), armour("w")};
    made.textures.armour_set_of.assign(83, 0);
    made.textures.armour_set_of[80] = 1;
    made.textures.variant_folder = "textures/monster/";
    data::BodyTextureTable::Variants ogre;
    ogre.body_type = 25;
    ogre.slots[data::BodyTextureTable::Head] = {"ogrehead", {"ogreheadhair"}};
    ogre.slots[data::BodyTextureTable::Chest] = {"ogrechest", {"", "", "ogrechestfur"}};
    ogre.slots[data::BodyTextureTable::Belt] = {"ogrebelt", {"", "ogrebeltrope"}};
    ogre.slots[data::BodyTextureTable::Face] = {"ogreface", {"ogrefacescar", "ogrefaceold", "ogrefacewart"}};
    made.textures.variants = {ogre};
    return made;
}

std::vector<data::TextureSwap> swaps(const Tables& tables, std::vector<std::uint16_t> worn, std::int16_t body_type,
                                     std::uint16_t kind = 400, std::uint16_t npc = 0) {
    auto record = record_with({}, body_type);
    record.npc = npc;
    return level::texture_swaps_of(record, kind, worn, tables.gear());
}

} // namespace

TEST_CASE("a monster of a body type that the game dresses as the player has the hair of its body type") {
    const auto made = wardrobe();
    using Shown = std::vector<Attachment>;
    const Attachment helm{OpenHelm, 3, level::Helm};

    SUBCASE("on a bare head, at the socket of the hair") {
        CHECK(shown(made, {}, 78) == Shown{{Locks, 5, level::Hair}});
        CHECK(level::Hair == 23);
    }
    SUBCASE("by what the helm it shows leaves of the hair, after everything else") {
        CHECK(shown(made, {OpenHelm}, 78) == Shown{helm, {Braids, 4, std::nullopt}});
        CHECK(shown(made, {FullHelm}, 78) == Shown{{FullHelm, 3, level::Helm}});
        // A helm that is not shown leaves the head bare, and so does one of no kind of helm.
        CHECK(shown(made, {StowedHelm}, 78) == Shown{{Locks, 5, level::Hair}});
        CHECK(shown(made, {OddHelm}, 78) == Shown{{OddHelm, 3, level::Helm}});
        CHECK(shown(made, {FullHelm, OpenHelm}, 78) ==
              Shown{{FullHelm, 3, level::Helm}, helm, {Braids, 4, std::nullopt}});
    }
    SUBCASE("in place of its hair when the item is worn so") {
        CHECK(shown(made, {}, 81) == Shown{{Braids, 4, std::nullopt}});
        CHECK(shown(made, {OpenHelm}, 81) == Shown{helm});
    }
    SUBCASE("beside the hair it wears") {
        CHECK(shown(made, {Mane}, 78) == Shown{{Mane, 4, std::nullopt}, {Locks, 5, level::Hair}});
    }
    SUBCASE("none where its body type has none, and none on a body type that is not dressed so") {
        CHECK(shown(made, {}, 80).empty());
        CHECK(shown(made, {}, 82).empty());
        CHECK(shown(made, {}, 0).empty());
        CHECK(shown(made, {}, 25).empty());
        CHECK(level::dressed_as_a_player(78));
        CHECK(level::dressed_as_a_player(80));
        CHECK(level::dressed_as_a_player(81));
        CHECK(level::dressed_as_a_player(82));
        CHECK(!level::dressed_as_a_player(79));
        CHECK(!level::dressed_as_a_player(25));
    }
    SUBCASE("none that is no item, has no model or has no socket in the table") {
        auto changed = made;
        changed.attachments.body_types[78].hair[0] = Mark + 1;
        CHECK(shown(changed, {}, 78).empty());
        changed = made;
        changed.items.items[Locks - 1U].world_model = 0;
        CHECK(shown(changed, {}, 78).empty());
        changed = made;
        changed.attachments.sockets.pop_back();
        CHECK(shown(changed, {}, 78).empty());
        CHECK(shown(changed, {OpenHelm}, 78) == Shown{helm, {Braids, 4, std::nullopt}});
    }
}

TEST_CASE("a player character has the hair of its looks") {
    auto made = wardrobe();
    AttachmentTable::PickedHair picked;
    picked.body_type = 78;
    picked.of_a_look.fill(made.attachments.body_types[78].hair);
    picked.of_a_look[data::Look{1, 2, 3}.number()] = {Braids, 0, Locks, 0, 0, Mark + 1};
    made.attachments.picked_hair = {picked};
    const auto gear = made.gear();
    const std::optional<Attachment> in_place = Attachment{Braids, 4, std::nullopt};
    const std::optional<Attachment> at_the_socket = Attachment{Locks, 5, level::Hair};

    CHECK(level::hair_of(78, {1, 2, 3}, 0, gear) == in_place);
    CHECK(level::hair_of(78, {1, 2, 3}, 2, gear) == at_the_socket);
    CHECK(level::hair_of(78, {1, 2, 3}, 1, gear) == std::nullopt);
    CHECK(level::hair_of(78, {1, 2, 3}, 5, gear) == std::nullopt);
    CHECK(level::hair_of(78, {1, 2, 3}, 6, gear) == std::nullopt);
    CHECK(level::hair_of(78, {}, 0, gear) == at_the_socket);
    CHECK(level::hair_of(78, {1, 2, 2}, 1, gear) == in_place);
    // Looks that the game does not offer, and a body type whose hair does not depend on looks.
    CHECK(level::hair_of(78, {3, 2, 3}, 0, gear) == at_the_socket);
    CHECK(level::hair_of(81, {1, 2, 3}, 0, gear) == in_place);
    CHECK(level::hair_of(80, {1, 2, 3}, 0, gear) == std::nullopt);
}

TEST_CASE("a player character shows what it wears by rules of its own") {
    auto made = tables();
    const std::uint32_t shown_flags = ItemRecord::ShownOnCharacter;
    const std::uint16_t bow = 18, wand = 19, staff = 20, crown = 21;
    made.items.items.push_back(item(ItemRecord::Weapon, 1, 1));
    made.items.items.push_back(item(ItemRecord::Weapon, 3, 1));
    made.items.items.push_back(item(ItemRecord::Weapon, 3, 1, shown_flags | ItemRecord::MagicWeaponUsableInMelee));
    made.items.items.push_back(item(ItemRecord::Armour, 5, 3, shown_flags | ItemRecord::WornInPlaceOfHair));
    made.items.items[2].stance = 2;
    AttachmentTable::PlayerItemModel helm{3, {}};
    AttachmentTable::PlayerItemModel right{6, {}};
    AttachmentTable::PlayerItemModel left{6, {}};
    helm.shown_as[2] = {12, 15};
    right.shown_as[2] = {13, 13};
    left.shown_as[2] = {14, 14};
    made.attachments.player_helms = {helm};
    made.attachments.player_right_shoulders = {right};
    made.attachments.player_left_shoulders = {left};
    AttachmentTable::PickedHair picked{0, {}};
    picked.of_a_look[0] = {0, 0, 5, 0, 0, 0};
    made.attachments.picked_hair = {picked};
    for (std::size_t i = made.attachments.sockets.size(); i <= level::Hair; ++i) {
        made.attachments.sockets.push_back("Socket" + std::to_string(i));
    }
    const auto gear = made.gear();
    const auto worn_by = [&](std::vector<std::uint16_t> worn, std::uint8_t people = 2, bool is_female = false) {
        return level::attachments_of_player(0, {people, is_female, {}, worn}, gear);
    };

    SUBCASE("a helm and shoulder pieces as its people and its sex show them, and the hair that the helm leaves") {
        CHECK(worn_by({3, 6}) == std::vector<Attachment>{{3, 12, level::Helm},
                                                         {6, 13, level::RightShoulder},
                                                         {6, 14, level::LeftShoulder},
                                                         {5, 5, level::Hair}});
        CHECK(worn_by({3}, 2, true).front() == Attachment{3, 15, level::Helm});
        CHECK(worn_by({7}) ==
              std::vector<Attachment>{{7, 13, level::RightUpperArm}, {7, 14, level::LeftUpperArm}});
        // A people that the table gives no model.
        CHECK(worn_by({6}, 0).empty());
    }
    SUBCASE("a helm worn in place of its hair after everything else") {
        CHECK(worn_by({crown, 2}) == std::vector<Attachment>{{2, 2, level::PlayerShield}, {crown, 12, std::nullopt}});
    }
    SUBCASE("its shield at a socket of its own, whatever its body type, and a light in its other hand") {
        CHECK(level::attachments_of_player(1, {2, false, {}, std::vector<std::uint16_t>{2, 12}}, gear) ==
              std::vector<Attachment>{{2, 2, level::PlayerShield}, {12, 10, level::LeftHand}});
    }
    SUBCASE("the first melee weapon in one hand, the second in the other, and no other") {
        CHECK(worn_by({bow, 1, wand, staff, 1}) ==
              std::vector<Attachment>{{1, 1, level::RightHand}, {staff, 1, level::LeftHand}});
        CHECK(worn_by({13, 17}).empty());
    }
    SUBCASE("nothing of what a monster alone shows") {
        CHECK(worn_by({8, 9, 5, 4, 10, 11, 14, 15}).empty());
    }
}

TEST_CASE("a player character wears a kind of armour on each part of its body") {
    auto made = tables();
    made.items.items = {item(ItemRecord::Armour, 0, 1, 0, 2),    item(ItemRecord::Armour, 1, 1, 0, 3),
                        item(ItemRecord::Armour, 3, 1, 0, 19),   item(ItemRecord::Armour, 4, 1, 0, 18),
                        item(ItemRecord::Jewellery, 2, 1, 0, 7), item(ItemRecord::Armour, 0, 1, 0, 9),
                        item(ItemRecord::Jewellery, 1, 1, 0, 4), item(ItemRecord::Armour, 5, 1, 0, 6)};
    const auto gear = made.gear();
    const auto armour = [&](std::vector<std::uint16_t> worn) { return level::armour_of_player(worn, gear); };

    CHECK(armour({}) == level::WornArmour{});
    CHECK(armour({1, 2, 4, 5}) == level::WornArmour{2, 3, 0, 18, 7});
    // Of two items on one part, the later one counts. A kind past the game's last one gives no armour.
    CHECK(armour({1, 6, 3}) == level::WornArmour{9, 0, 0, 0, 0});
    // A ring and a helm cover no part.
    CHECK(armour({7, 8, 9}) == level::WornArmour{});
}

TEST_CASE("a player character swaps textures on its body by its looks and its armour") {
    using data::TextureSwap;
    auto made = wardrobe();
    data::BodyTextureTable::PlayerBody player_body;
    player_body.body_type = 30;
    for (std::size_t skin = 0; skin < player_body.armour.size(); ++skin) {
        for (std::size_t kind = 0; kind < player_body.armour[skin].size(); ++kind) {
            for (std::size_t part = 0; part < player_body.armour[skin][kind].size(); ++part) {
                player_body.armour[skin][kind][part] = {
                    "part" + std::to_string(part), "skin" + std::to_string(skin) + "/", "kind" + std::to_string(kind)};
            }
        }
    }
    player_body.head[1][2] = {{"face", "heads/", "tanned"},
                              {"PCHF_DEFAULT_EYES_O", "heads/", "hers"},
                              {"PCUM_DEFAULT_EYES_O", "heads/", "tusked"},
                              {"pchf_default_eyes_o", "heads/", "other"},
                              {"face", "heads/", "later"}};
    made.textures.player_bodies = {player_body};

    SUBCASE("the later of the game's first, with the eyes of two body types by the names of their textures") {
        const auto swaps = level::texture_swaps_of_player(30, {1, 6, 2}, {2, 0, 19, 18, 1}, made.textures);
        CHECK(swaps == std::vector<TextureSwap>{{"face", "heads/", "later"},
                                                {"pchf_default_eyes_o", "heads/", "other"},
                                                {"PCUM_DEFAULT_FACEA_EYES_", "heads/", "tusked"},
                                                {"PCHF_DEFAULT_FACE_EYES_O", "heads/", "hers"},
                                                {"face", "heads/", "tanned"},
                                                {"part4", "skin1/", "kind1"},
                                                {"part3", "skin1/", "kind18"},
                                                {"part2", "skin1/", "kind0"},
                                                {"part1", "skin1/", "kind0"},
                                                {"part0", "skin1/", "kind2"}});
    }
    SUBCASE("of a head that takes no textures, those of its armour alone") {
        const auto swaps = level::texture_swaps_of_player(30, {}, {}, made.textures);
        REQUIRE(swaps.size() == 5);
        CHECK(swaps[0] == TextureSwap{"part4", "skin0/", "kind0"});
        CHECK(swaps[4] == TextureSwap{"part0", "skin0/", "kind0"});
    }
    SUBCASE("none for a body type that no player has, and none for looks that the game does not offer") {
        CHECK(level::texture_swaps_of_player(31, {1, 0, 2}, {}, made.textures).empty());
        CHECK(level::texture_swaps_of_player(30, {3, 0, 0}, {}, made.textures).empty());
        CHECK(level::texture_swaps_of_player(30, {0, 7, 0}, {}, made.textures).empty());
        CHECK(level::texture_swaps_of_player(30, {0, 0, 4}, {}, made.textures).empty());
    }
}

TEST_CASE("a monster swaps textures on its body by what it wears") {
    using data::TextureSwap;
    using Swaps = std::vector<TextureSwap>;
    const auto made = wardrobe();

    SUBCASE("those of its armour on a body type that the game dresses as the player, part after part") {
        CHECK(swaps(made, {Sash, Gauntlets, Breeches, Jerkin}, 78) ==
              Swaps{{"mTorso", "armour/m/", "m3Torso"},
                    {"mLegs", "armour/m/", "m8Legs"},
                    {"mHands", "armour/m/", "m18Hands"},
                    {"mWaist", "armour/m/", "m2Waist"}});
        CHECK(swaps(made, {Jerkin}, 80) == Swaps{{"wTorso", "armour/w/", "w3Torso"}});
        CHECK(swaps(made, {Jerkin}, 82) == Swaps{{"mTorso", "armour/m/", "m3Torso"}});
        CHECK(swaps(made, {}, 78).empty());
    }
    SUBCASE("of two items on one part, the later") {
        CHECK(swaps(made, {Jerkin, Hauberk}, 81) == Swaps{{"mTorso", "armour/m/", "m5Torso"}});
        CHECK(swaps(made, {Hauberk, Jerkin}, 81) == Swaps{{"mTorso", "armour/m/", "m3Torso"}});
    }
    SUBCASE("of what is not shown on a creature too") {
        CHECK(swaps(made, {HiddenJerkin}, 78) == Swaps{{"mTorso", "armour/m/", "m2Torso"}});
    }
    SUBCASE("none for a kind of armour past those the game has, nor for what covers no part") {
        CHECK(swaps(made, {Clogs}, 78).empty());
        CHECK(swaps(made, {Ring, OpenHelm, Mane}, 78).empty());
    }
    SUBCASE("the variants of the one body type that has them, by its hair and what it wears") {
        CHECK(swaps(made, {Mane}, 25) == Swaps{{"ogrehead", "textures/monster/", "ogreheadhair"}});
        CHECK(swaps(made, {Sash, Jerkin, Mane}, 25) == Swaps{{"ogrehead", "textures/monster/", "ogreheadhair"},
                                                             {"ogrechest", "textures/monster/", "ogrechestfur"},
                                                             {"ogrebelt", "textures/monster/", "ogrebeltrope"}});
        // A variant without a substitute, and a part without variants.
        CHECK(swaps(made, {Hauberk, Breeches}, 25).empty());
        CHECK(swaps(made, {}, 25).empty());
    }
    SUBCASE("none on any other body type") {
        CHECK(swaps(made, {Mane, Jerkin, Sash}, 24).empty());
        CHECK(swaps(made, {Mane, Jerkin, Sash}, 0).empty());
        auto with_others = made;
        with_others.textures.variants.front().body_type = 26;
        CHECK(swaps(with_others, {Mane}, 26).empty());
        CHECK(swaps(with_others, {Mane}, 25).empty());
    }
    SUBCASE("those of its mark before the others, by whom it talks as or by its record") {
        const Swaps scarred{{"PCEM_Emindor_Face", "textures/monster/", "PCEM_Emindor_FaceScarred"},
                            {"PCEM_Emindor_Eyes_O", "textures/monster/", "PCEM_Emindor_Eyes_Scarred"}};
        CHECK(swaps(made, {Mark}, 60, 607, 99) == scarred);
        CHECK(swaps(made, {Mark}, 60, 607, 50) == scarred);
        const TextureSwap brane{"PCWM_DEFAULT_TORSO", "textures/monster/", "PCWM_Maloke_Torso"};
        CHECK(swaps(made, {Mark}, 81, 811, 155) == Swaps{brane});
        CHECK(swaps(made, {Mark}, 81, 814) == Swaps{brane});
        CHECK(swaps(made, {Mark}, 82, 813) ==
              Swaps{{"PCZM_DEFAULT_TORSO", "textures/monster/", "PCZM_DarkLeather_Torso"}});
        CHECK(swaps(made, {Jerkin, Mark}, 81, 814) == Swaps{brane, {"mTorso", "armour/m/", "m3Torso"}});
        // The character that the creature talks as takes precedence over its record.
        CHECK(swaps(made, {Mark}, 82, 813, 99) == scarred);
    }
    SUBCASE("none of its mark without the mark, for another creature, or when the mark is shown") {
        CHECK(swaps(made, {}, 60, 607, 99).empty());
        CHECK(swaps(made, {Mark}, 60, 607, 98).empty());
        CHECK(swaps(made, {Mark}, 81, 812).empty());
        CHECK(swaps(made, {Mark - 1}, 60, 607, 99).empty());
        auto shown_mark = made;
        shown_mark.items.items[Mark - 1U].flags = ItemRecord::ShownOnCharacter;
        CHECK(swaps(shown_mark, {Mark}, 60, 607, 99).empty());
        auto another_thing = made;
        another_thing.items.items[Mark - 1U].category = ItemRecord::Food;
        CHECK(swaps(another_thing, {Mark}, 60, 607, 99).empty());
        auto a_key = made;
        a_key.items.items[Mark - 1U].category = ItemRecord::Key;
        CHECK(swaps(a_key, {Mark}, 60, 607, 99).size() == 2);
    }
}

TEST_CASE("a monster of an odd number is drawn mirrored unless its body type is never mirrored") {
    const auto made = tables();
    CHECK(level::mirrored(9, 0, made.attachments));
    CHECK(!level::mirrored(10, 0, made.attachments));
    CHECK(!level::mirrored(9, 1, made.attachments));
    CHECK(level::mirrored(9, 30, made.attachments));
    CHECK(level::mirrored(9, -1, made.attachments));
    // The players come before the monsters.
    CHECK(!level::mirrored(7, 0, made.attachments));
    CHECK(level::first_placed_creature == 8);
}

TEST_CASE("a monster is made with its number, mirrored and dressed where the gear's tables are given") {
    const auto made = tables();
    const auto gear = made.gear();
    const auto monsters =
        monsters_of({{0, 0, 0, 0, {{1, 100, Sword}, {4, 100, Buckler}}}, {1, 0, 0, 0, {{1, 100, Sword}}}});
    const auto bodies = bodies_of({2.0F, 3.0F});
    const level::RestingPosition nowhere = [](const formats::Vec3&) { return std::optional<formats::Vec3>(); };
    const formats::Vec3 place{100.0F, 20.0F, -40.0F};
    const formats::Vec3 turned{0.0F, 300.0F, 0.0F};

    SUBCASE("an even one as its body type is, with what its record's gear gives it") {
        const auto creature = level::spawned({1, place, turned, 0, 12}, monsters, bodies, false, nowhere, &gear);
        REQUIRE(creature);
        CHECK(creature->number == 12);
        CHECK(!creature->mirrored);
        CHECK(creature->transform == model::world_transform(place, turned, 2.0F));
        CHECK(creature->gear ==
              std::vector<Attachment>{{Sword, 1, level::RightHand}, {Buckler, 2, std::uint8_t{3}}});
    }
    SUBCASE("an odd one with its X axis negated") {
        const auto creature = level::spawned({1, place, turned, 0, 13}, monsters, bodies, false, nowhere, &gear);
        REQUIRE(creature);
        CHECK(creature->mirrored);
        CHECK(creature->transform == model::mirrored(model::world_transform(place, turned, 2.0F)));
        const auto left_as_it_is = level::spawned({2, place, turned, 0, 13}, monsters, bodies, false, nowhere, &gear);
        CHECK(!left_as_it_is->mirrored);
        CHECK(left_as_it_is->transform == model::world_transform(place, turned, 3.0F));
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
    SUBCASE("bare and as its body type is without them") {
        const auto creature = level::spawned({1, place, turned, 0, 13}, monsters, bodies, false, nowhere);
        CHECK(creature->number == 13);
        CHECK(!creature->mirrored);
        CHECK(creature->gear.empty());
        CHECK(creature->transform == model::world_transform(place, turned, 2.0F));
    }
    SUBCASE("with the texture swaps of its body by what its rolls bring it, the record's number being its kind") {
        const auto clothes = wardrobe();
        const auto dressing = clothes.gear();
        auto many_bodies = bodies;
        many_bodies.body_types.resize(83, bodies.body_types.front());
        std::vector<MonsterOf> records(814, MonsterOf{81, 0, 0, 0, {{7, 100, Jerkin}, {8, 100, Mark}}});
        records[0] = {25, 0, 0, 0, {{7, 100, Mane}, {8, 0, Jerkin}}};
        records[1] = {78, 0, 0, 0, {}};
        const auto kinds = monsters_of(records);
        const auto ogre = level::spawned({1, place, turned, 0, 12}, kinds, many_bodies, false, nowhere, &dressing);
        REQUIRE(ogre);
        CHECK(ogre->swaps == std::vector<data::TextureSwap>{{"ogrehead", "textures/monster/", "ogreheadhair"}});
        CHECK(ogre->gear == std::vector<Attachment>{{Mane, 4, std::nullopt}});
        const auto thrall = level::spawned({2, place, turned, 0, 12}, kinds, many_bodies, false, nowhere, &dressing);
        CHECK(thrall->swaps.empty());
        CHECK(thrall->gear == std::vector<Attachment>{{Locks, 5, level::Hair}});
        const auto marked = level::spawned({814, place, turned, 0, 12}, kinds, many_bodies, false, nowhere, &dressing);
        CHECK(marked->swaps ==
              std::vector<data::TextureSwap>{{"PCWM_DEFAULT_TORSO", "textures/monster/", "PCWM_Maloke_Torso"},
                                             {"mTorso", "armour/m/", "m3Torso"}});
        const auto unmarked =
            level::spawned({812, place, turned, 0, 12}, kinds, many_bodies, false, nowhere, &dressing);
        CHECK(unmarked->swaps == std::vector<data::TextureSwap>{{"mTorso", "armour/m/", "m3Torso"}});
        CHECK(level::spawned({1, place, turned, 0, 12}, kinds, many_bodies, false, nowhere)->swaps.empty());
    }
}

TEST_CASE("the monsters of a level are numbered in the order of its file, the ones it cannot make too") {
    const auto made = tables();
    const auto gear = made.gear();
    const auto monsters = monsters_of({{0}});
    const auto bodies = bodies_of({1.0F});
    formats::LevelBsp bsp;
    LevelObjects objects;
    objects.objects = {{Kind::Monster, 1, {}, {}, {level::KeepsPosition, 0, 0, 0}},
                       {Kind::Prop, 1, {}, {}, {}},
                       {Kind::Monster, 7, {}, {}, {level::KeepsPosition, 0, 0, 0}},
                       {Kind::Item, 1, {}, {}, {}},
                       {Kind::Monster, 1, {}, {}, {level::KeepsPosition, 0, 0, 0}},
                       {Kind::Monster, 1, {}, {}, {level::KeepsPosition, 0, 0, 0}}};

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
