#include "inhabitants.h"

#include "engine/level/creatures.h"
#include "engine/level/floor.h"
#include "engine/level/items.h"
#include "engine/model/world_transform.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <optional>
#include <vector>

using namespace odl;
using formats::LevelBsp;
using formats::LevelObjects;
using formats::MonsterRecord;
using Kind = formats::LevelObjects::Kind;

namespace {

constexpr float units = formats::world_units_per_level_unit;
constexpr float rest = level::plane_rest_distance;

// A level whose clip hull for falling objects has its floor at a height, in level units.
LevelBsp level_with_floor_at(float height) {
    LevelBsp bsp;
    bsp.planes.push_back({{0.0F, 1.0F, 0.0F}, height, 0});
    bsp.clip_nodes.push_back({0, {LevelBsp::ClipNode::empty, LevelBsp::ClipNode::solid}});
    LevelBsp::Model world;
    world.mins = {-1000.0F, height - 100.0F, -1000.0F};
    world.maxs = {1000.0F, height + 1000.0F, 1000.0F};
    world.head_nodes = {LevelBsp::ClipNode::empty, 0, LevelBsp::ClipNode::empty, LevelBsp::ClipNode::empty};
    bsp.models.push_back(world);
    return bsp;
}

// At a height, and as far along x from the object's stored position.
level::RestingPosition resting_position(float height, float along_x = 0.0F) {
    return [=](const formats::Vec3& place) { return std::optional(formats::Vec3{place.x + along_x, height, place.z}); };
}

const level::RestingPosition nowhere = [](const formats::Vec3&) { return std::optional<formats::Vec3>(); };

} // namespace

TEST_CASE("a monster is made as its record of the monster table has it") {
    const auto monsters = monsters_of({{2}, {1}, {40}});
    const auto bodies = bodies_of({1.0F, 7.5F, 3.0F});

    SUBCASE("of the body type its kind names, at that body type's scale") {
        const auto creature = level::spawned({2, {100.0F, 500.0F, -40.0F}, {}, 0}, monsters, bodies, false, nowhere);
        REQUIRE(creature);
        CHECK(creature->kind == 2);
        CHECK(creature->body_type == 1);
        CHECK(creature->position == formats::Vec3{100.0F, 500.0F, -40.0F});
        CHECK(creature->transform == model::world_transform({100.0F, 500.0F, -40.0F}, {}, 7.5F));
        CHECK(!creature->unseen);
        CHECK(!creature->dead);
        CHECK(level::spawned({1, {}, {}, 0}, monsters, bodies, false, nowhere)->body_type == 2);

        const auto bodiless = monsters_of({{-1}});
        const auto like_first = level::spawned({1, {}, {}, 0}, bodiless, bodies_of({4.0F, 7.5F}), false, nowhere);
        REQUIRE(like_first);
        CHECK(like_first->body_type == 0);
        CHECK(like_first->transform == model::world_transform({}, {}, 4.0F));
    }
    SUBCASE("of the first body type when its kind names one that the body table lacks") {
        const auto creature = level::spawned({3, {}, {}, 0}, monsters, bodies, false, nowhere);
        REQUIRE(creature);
        CHECK(creature->body_type == 40);
        CHECK(creature->transform == model::world_transform({}, {}, 1.0F));
    }
    SUBCASE("rotated by the record's heading alone, whatever its other angles") {
        const auto creature =
            level::spawned({2, {8.0F, 0.0F, 8.0F}, {100.0F, 300.0F, -50.0F}, 0}, monsters, bodies, false, nowhere);
        REQUIRE(creature);
        CHECK(creature->heading == 300.0F);
        CHECK(creature->transform == model::world_transform({8.0F, 0.0F, 8.0F}, {0.0F, 300.0F, 0.0F}, 7.5F));
    }
    SUBCASE("and not at all for a number that the table does not have") {
        CHECK(!level::spawned({0, {}, {}, 0}, monsters, bodies, false, nowhere));
        CHECK(!level::spawned({4, {}, {}, 0}, monsters, bodies, false, nowhere));
        CHECK(level::spawned({3, {}, {}, 0}, monsters, bodies, false, nowhere));
    }
}

TEST_CASE("a monster is set down where an object comes to rest under it") {
    const auto monsters = monsters_of({{1}});
    const auto bodies = bodies_of({1.0F, 2.0F});

    const auto set_down =
        level::spawned({1, {30.0F, 900.0F, 60.0F}, {}, 0}, monsters, bodies, false, resting_position(120.0F));
    REQUIRE(set_down);
    CHECK(set_down->position == formats::Vec3{30.0F, 120.0F, 60.0F});
    CHECK(set_down->transform == model::world_transform({30.0F, 120.0F, 60.0F}, {}, 2.0F));

    SUBCASE("from the position the record has, and to the side if that is where it comes to rest") {
        formats::Vec3 asked;
        level::spawned({1, {30.0F, 900.0F, 60.0F}, {}, 0}, monsters, bodies, false, [&](const formats::Vec3& place) {
            asked = place;
            return std::optional(place);
        });
        CHECK(asked == formats::Vec3{30.0F, 900.0F, 60.0F});
        const auto aside =
            level::spawned({1, {30.0F, 900.0F, 60.0F}, {}, 0}, monsters, bodies, false,
                           resting_position(120.0F, 25.0F));
        CHECK(aside->position == formats::Vec3{55.0F, 120.0F, 60.0F});
        CHECK(aside->transform == model::world_transform({55.0F, 120.0F, 60.0F}, {}, 2.0F));
    }
    SUBCASE("even higher than the record has it") {
        const auto raised =
            level::spawned({1, {30.0F, 100.0F, 60.0F}, {}, 0}, monsters, bodies, false, resting_position(120.0F));
        CHECK(raised->position.y == 120.0F);
    }
    SUBCASE("unless the record keeps its height, or nothing is under it") {
        const auto kept = level::spawned({1, {30.0F, 900.0F, 60.0F}, {}, level::KeepsPosition}, monsters, bodies,
                                         false, resting_position(120.0F, 25.0F));
        CHECK(kept->position == formats::Vec3{30.0F, 900.0F, 60.0F});
        const auto with_other_flags = level::spawned({1, {30.0F, 900.0F, 60.0F}, {}, 0x01 | 0x04 | 0x20}, monsters,
                                                     bodies, false, resting_position(120.0F));
        CHECK(with_other_flags->position.y == 120.0F);
        const auto over_void = level::spawned({1, {30.0F, 900.0F, 60.0F}, {}, 0}, monsters, bodies, false, nowhere);
        CHECK(over_void->position.y == 900.0F);
    }
}

TEST_CASE("a monster of a kind that is not seen, or one that hides, is made and not drawn") {
    const auto monsters = monsters_of({{1}, {1, MonsterRecord::Hidden}, {1, MonsterRecord::HidesUnderground},
                                       {1, 0x20 | 0x80 | 0x400000}});
    const auto bodies = bodies_of({1.0F, 2.0F});
    const auto unseen = [&](std::uint16_t monster, std::uint32_t flags, bool with_terrain) {
        return level::spawned({monster, {}, {}, flags}, monsters, bodies, with_terrain, nowhere)->unseen;
    };
    const auto hides = [&](std::uint16_t monster, std::uint32_t flags, bool with_terrain) {
        return level::spawned({monster, {}, {}, flags}, monsters, bodies, with_terrain, nowhere)->hides;
    };
    CHECK(!unseen(1, 0, false));
    CHECK(unseen(2, 0, false));
    CHECK(unseen(2, level::KeepsPosition, true));
    CHECK(!unseen(4, 0, false));

    SUBCASE("it hides where there is terrain, and elsewhere when the record asks for that as well") {
        CHECK(!hides(3, 0, true));
        CHECK(hides(3, level::Hides, true));
        CHECK(!hides(3, level::Hides, false));
        CHECK(hides(3, level::Hides | level::HidesIndoors, false));
        CHECK(!hides(3, level::HidesIndoors, false));
        CHECK(!hides(3, level::HidesIndoors, true));
        CHECK(!unseen(3, level::Hides, true));
    }
    SUBCASE("and comes out by itself unless the record says that it does not") {
        const auto comes_out = [&](std::uint32_t flags) {
            return level::spawned({3, {}, {}, flags}, monsters, bodies, true, nowhere)->wakes_on_approach;
        };
        CHECK(comes_out(level::Hides));
        CHECK(!comes_out(level::Hides | level::HidesUntilWoken));
        CHECK(!comes_out(0));
    }
    SUBCASE("only a kind that can hide does") {
        CHECK(!hides(1, level::Hides | level::HidesIndoors, true));
        CHECK(!hides(4, level::Hides, true));
    }
    SUBCASE("and a record can make it dead") {
        CHECK(level::spawned({1, {}, {}, level::Dead}, monsters, bodies, false, nowhere)->dead);
        CHECK(!level::spawned({1, {}, {}, 0xFF & ~level::Dead}, monsters, bodies, false, nowhere)->dead);
    }
}

TEST_CASE("a monster is dormant when its record says so, or while it hides") {
    const auto monsters = monsters_of({{1}, {1, MonsterRecord::HidesUnderground}});
    const auto bodies = bodies_of({1.0F, 2.0F});
    const auto dormant = [&](std::uint16_t monster, std::uint32_t flags, bool with_terrain) {
        return level::spawned({monster, {}, {}, flags}, monsters, bodies, with_terrain, nowhere)->dormant;
    };
    CHECK(dormant(1, level::Dormant, false));
    CHECK(!dormant(1, 0xFF & ~level::Dormant, true));
    CHECK(dormant(2, level::Hides, true));
    CHECK(!dormant(2, level::Hides, false));
}

TEST_CASE("a statue starts in the pose that its record picks, and any other monster by standing") {
    const auto monsters = monsters_of({{35}, {34}});
    const auto bodies = bodies_of({1.0F});
    const auto starts_with = [&](std::uint16_t monster, std::uint32_t instance) {
        const auto creature = level::spawned({monster, {}, {}, 0, 8, instance}, monsters, bodies, false, nowhere);
        CHECK(creature->instance == instance);
        return creature->action;
    };
    CHECK(starts_with(1, 99) == level::creature_action::statue);
    CHECK(starts_with(1, 98) == level::creature_action::second_statue);
    CHECK(starts_with(1, 1) == level::creature_action::stand);
    CHECK(starts_with(2, 99) == level::creature_action::stand);
}

TEST_CASE("a creature that has moved gets the transform that it would have been made with there") {
    const auto bodies = bodies_of({1.0F, 7.5F});
    level::Creature creature;
    creature.body_type = 1;
    creature.position = {100.0F, 20.0F, -40.0F};
    creature.heading = 300.0F;
    const auto transform = model::world_transform(creature.position, {0.0F, 300.0F, 0.0F}, 7.5F);
    CHECK(level::transform_of(creature, bodies) == transform);
    creature.mirrored = true;
    CHECK(level::transform_of(creature, bodies) == model::mirrored(transform));
    creature.mirrored = false;
    creature.pitch = 64.0F;
    CHECK(level::transform_of(creature, bodies) ==
          model::world_transform(creature.position, {64.0F, 300.0F, 0.0F}, 7.5F));
}

TEST_CASE("the monsters of a level stand on the floors of its hull") {
    const auto bsp = level_with_floor_at(12.0F);
    const auto monsters = monsters_of({{1}, {0, MonsterRecord::Hidden}});
    const auto bodies = bodies_of({1.0F, 2.0F});
    LevelObjects objects;
    objects.objects = {{Kind::Monster, 1, {320.0F, 800.0F, -160.0F}, {0.0F, 256.0F, 0.0F}, {0, 3, 0, 0}},
                       {Kind::Prop, 1, {0.0F, 800.0F, 0.0F}, {}, {}},
                       {Kind::Monster, 1, {0.0F, 800.0F, 0.0F}, {}, {level::KeepsPosition, 0, 0, 0}},
                       {Kind::Item, 1, {0.0F, 800.0F, 0.0F}, {}, {}},
                       {Kind::Monster, 9, {0.0F, 800.0F, 0.0F}, {}, {}},
                       {Kind::Monster, 2, {0.0F, 100.0F, 0.0F}, {}, {}},
                       {Kind::Monster, 1, {0.0F, 100.0F, 0.0F}, {}, {}}};

    const auto placed = level::placed_creatures(objects, monsters, bodies, bsp, false);
    CHECK(placed.refused == 1);
    REQUIRE(placed.creatures.size() == 4);
    const float floor = (12.0F + rest) * units;
    CHECK(placed.creatures[0].position.x == 320.0F);
    CHECK(placed.creatures[0].position.y == doctest::Approx(floor));
    CHECK(placed.creatures[0].position.z == -160.0F);
    CHECK(placed.creatures[0].heading == 256.0F);
    CHECK(placed.creatures[0].instance == 3);
    CHECK(placed.creatures[0].transform ==
          model::world_transform(placed.creatures[0].position, {0.0F, 256.0F, 0.0F}, 2.0F));
    CHECK(placed.creatures[1].position.y == 800.0F);
    CHECK(placed.creatures[2].unseen);
    CHECK(placed.creatures[2].body_type == 0);

    SUBCASE("and one that is stored in the solid is moved out of it and set down as well") {
        CHECK(placed.creatures[3].position.x == 0.0F);
        CHECK(placed.creatures[3].position.y == doctest::Approx(floor));
    }
    SUBCASE("a level's first option is what hides a monster, by whether its segment has terrain") {
        const auto hiding = monsters_of({{1, MonsterRecord::HidesUnderground}});
        LevelObjects asked;
        asked.objects = {{Kind::Monster, 1, {}, {}, {level::Hides, 0, 0, 0}},
                         {Kind::Monster, 1, {}, {}, {0, level::Hides, level::Hides, level::Hides}}};
        const auto indoors = level::placed_creatures(asked, hiding, bodies, bsp, false);
        CHECK(!indoors.creatures[0].hides);
        const auto outdoors = level::placed_creatures(asked, hiding, bodies, bsp, true);
        CHECK(outdoors.creatures[0].hides);
        CHECK(!outdoors.creatures[1].hides);
    }
}

TEST_CASE("where an object rests in a level is where `resting_position` has it, in world units") {
    const auto bsp = level_with_floor_at(12.0F);
    const auto resting = level::resting_position_in(bsp);
    const auto rested = resting({160.0F, 1600.0F, -80.0F});
    REQUIRE(rested);
    CHECK(rested->x == 160.0F);
    CHECK(rested->y == doctest::Approx((12.0F + rest) * units));
    CHECK(rested->z == -80.0F);

    LevelBsp open;
    open.models.emplace_back();
    open.models[0].head_nodes = {LevelBsp::ClipNode::empty, LevelBsp::ClipNode::empty, LevelBsp::ClipNode::empty,
                                 LevelBsp::ClipNode::empty};
    CHECK(level::resting_position_in(open)({160.0F, 1600.0F, -80.0F}) == std::nullopt);
}

TEST_CASE("an item lies in the world as the model its record names") {
    const auto items = items_of({2, 0, 1, 7, 3});
    const auto models = item_models_of({{"", 0.0F}, {"cup.gr2", 5.5F}, {"key.gr2", 6.0F}, {"", 0.0F}});

    const auto made = level::ground_item(1, {10.0F, 20.0F, 30.0F}, {64.0F, 128.0F, 256.0F}, items, models);
    REQUIRE(made.item);
    CHECK(made.item->item == 1);
    CHECK(made.item->model == 2);
    CHECK(made.item->position == formats::Vec3{10.0F, 20.0F, 30.0F});
    CHECK(made.item->angles == formats::Vec3{64.0F, 128.0F, 256.0F});
    CHECK(made.item->transform == model::world_transform({10.0F, 20.0F, 30.0F}, {64.0F, 128.0F, 256.0F}, 6.0F));
    CHECK(level::ground_item(3, {}, {}, items, models).item->model == 1);

    SUBCASE("there is none of a number that the item table does not have") {
        for (const std::int32_t number : {0, 6, -1, 70000}) {
            const auto refused = level::ground_item(number, {}, {}, items, models);
            CHECK(!refused.item);
            CHECK(refused.refused == level::GroundItemResult::Refused::NoSuchItem);
        }
    }
    SUBCASE("nor of a model that the table of item models does not have") {
        const auto refused = level::ground_item(4, {}, {}, items, models);
        CHECK(!refused.item);
        CHECK(refused.refused == level::GroundItemResult::Refused::NoSuchItem);
    }
    SUBCASE("and an item without a model has nothing to draw") {
        for (const std::int32_t number : {2, 5}) {
            const auto nothing = level::ground_item(number, {}, {}, items, models);
            CHECK(!nothing.item);
            CHECK(nothing.refused == level::GroundItemResult::Refused::NothingToDraw);
        }
    }
}

TEST_CASE("an item lies with the emitter that the game gives its model or its number, a little over it") {
    data::ItemTable items;
    items.items.resize(566);
    data::ItemModelTable models;
    models.models.assign(349, {"thing.gr2", 1.0F});
    const auto emitter_of = [&](std::uint16_t item, std::uint16_t model) {
        items.items[item - 1U].world_model = model;
        return level::ground_item(item, {}, {}, items, models).item->emitter;
    };
    const auto stars = [](std::uint16_t texture) {
        return std::optional(data::PropEmitterSetup{40, 1.0F, {{texture}}});
    };
    CHECK(!emitter_of(1, 11));
    CHECK(emitter_of(1, 12) == stars(107));
    CHECK(emitter_of(1, 141) == stars(107));
    CHECK(!emitter_of(1, 142));
    CHECK(!emitter_of(262, 12));
    CHECK(emitter_of(546, 11) == stars(107));
    CHECK(emitter_of(566, 11) == stars(107));
    CHECK(emitter_of(1, 146) == std::optional(level::item_smoke));
    CHECK(emitter_of(1, 348) == stars(120));

    items.items[0].world_model = 348;
    const auto vial = *level::ground_item(1, {10.0F, 20.0F, 30.0F}, {}, items, models).item;
    CHECK(level::carried_emitter(vial) == level::CarriedEmitter{{10.0F, 84.0F, 30.0F}, *stars(120)});
    items.items[0].world_model = 11;
    CHECK(!level::carried_emitter(*level::ground_item(1, {}, {}, items, models).item));
}

TEST_CASE("an item stays where it is stored unless whatever makes it sets it down") {
    const formats::Vec3 stored{50.0F, 400.0F, 70.0F};
    CHECK(level::level_item_position(stored, 0, resting_position(100.0F)) == stored);
    CHECK(level::level_item_position(stored, level::MayRise, resting_position(100.0F)) == stored);

    SUBCASE("set down, it rests one world unit over where an object comes to rest there") {
        CHECK(level::level_item_position(stored, level::SetDown, resting_position(100.0F)) ==
              formats::Vec3{50.0F, 101.0F, 70.0F});
        CHECK(level::level_item_position(stored, level::SetDown, resting_position(100.0F, 8.0F)) ==
              formats::Vec3{58.0F, 101.0F, 70.0F});
        CHECK(level::level_item_position(stored, level::SetDown, resting_position(399.0F)) ==
              formats::Vec3{50.0F, 400.0F, 70.0F});
    }
    SUBCASE("and no higher than its record has it, unless the record lets it rise") {
        CHECK(level::level_item_position(stored, level::SetDown, resting_position(399.5F, 8.0F)) == stored);
        CHECK(level::level_item_position(stored, level::SetDown | level::MayRise, resting_position(399.5F)) ==
              formats::Vec3{50.0F, 400.5F, 70.0F});
        CHECK(level::level_item_position(stored, level::SetDown | level::MayRise, resting_position(900.0F)) ==
              formats::Vec3{50.0F, 901.0F, 70.0F});
    }
    SUBCASE("where nothing is under it, it stays") {
        CHECK(level::level_item_position(stored, level::SetDown | level::MayRise, nowhere) == stored);
    }
}

TEST_CASE("the items of a level lie where its object file has them, and smoke where it says so") {
    const auto items = items_of({1, 0, 9});
    const auto models = item_models_of({{"", 0.0F}, {"cup.gr2", 5.5F}});
    LevelObjects objects;
    objects.objects = {{Kind::Item, 1, {320.0F, 800.0F, -160.0F}, {0.0F, 256.0F, 32.0F}, {0, 0, 0, 0}},
                       {Kind::Monster, 1, {0.0F, 800.0F, 0.0F}, {}, {}},
                       {Kind::Item, 1, {0.0F, 800.0F, 0.0F}, {}, {level::SetDown | level::item_smokes, 0, 0, 0}},
                       {Kind::Item, 2, {0.0F, 800.0F, 0.0F}, {}, {}},
                       {Kind::Item, 3, {0.0F, 800.0F, 0.0F}, {}, {}},
                       {Kind::Item, 4, {0.0F, 800.0F, 0.0F}, {}, {}},
                       {Kind::Item, 1, {0.0F, 800.0F, 0.0F}, {}, {0, level::item_smokes, 0xFF, 0xFF}}};

    const auto placed = level::placed_items(objects, items, models);
    CHECK(placed.without_model == 1);
    CHECK(placed.refused == 2);
    REQUIRE(placed.items.size() == 3);
    CHECK(placed.items[0].position == formats::Vec3{320.0F, 800.0F, -160.0F});
    CHECK(placed.items[0].transform == model::world_transform({320.0F, 800.0F, -160.0F}, {0.0F, 256.0F, 32.0F}, 5.5F));
    CHECK(!placed.items[0].emitter);
    CHECK(placed.items[1].position.y == 800.0F);
    CHECK(placed.items[1].emitter == std::optional(level::item_smoke));
    CHECK(!placed.items[2].emitter);
    CHECK(placed.items[0].object == 1);
    CHECK(placed.items[1].object == 3);
    CHECK(placed.items[2].object == 7);
}
