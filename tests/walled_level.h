#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/level_navigation.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

// Where creatures walk in the tests, in level units: a floor at a height of 0, a wall across it
// from x = -10 to 10 as far as z = 100, and a pit from x = 400 to 600 whose bottom is at -500.
inline odl::formats::LevelBsp walled_level() {
    using odl::formats::LevelBsp;
    constexpr auto empty = LevelBsp::ClipNode::empty;
    constexpr auto solid = LevelBsp::ClipNode::solid;
    LevelBsp bsp;
    bsp.planes = {{{1, 0, 0}, 10, 0}, {{1, 0, 0}, -10, 0}, {{0, 0, 1}, 100, 2}, {{0, 1, 0}, 0, 1},
                  {{1, 0, 0}, 400, 0}, {{1, 0, 0}, 600, 0}, {{0, 1, 0}, -500, 1}};
    bsp.clip_nodes = {{3, {4, 1}},         {4, {2, solid}}, {5, {solid, 3}},     {6, {empty, solid}},
                      {0, {empty, 5}},     {1, {6, empty}}, {2, {empty, solid}}};
    const auto leaf = [](std::int32_t number) { return -(number + 1); };
    bsp.leaves.resize(2);
    bsp.leaves[0].contents = solid;
    bsp.leaves[1].contents = empty;
    bsp.nodes.resize(3);
    bsp.nodes[0].plane = 0;
    bsp.nodes[0].children = {leaf(1), 1};
    bsp.nodes[1].plane = 1;
    bsp.nodes[1].children = {2, leaf(1)};
    bsp.nodes[2].plane = 2;
    bsp.nodes[2].children = {leaf(1), leaf(0)};
    LevelBsp::Model world;
    world.mins = {-3000, -600, -3000};
    world.maxs = {3000, 1000, 3000};
    world.head_nodes = {0, 0, empty, empty};
    bsp.models.push_back(world);
    return bsp;
}

struct WaypointAt {
    odl::formats::Vec3 position; // in level units
    std::vector<std::int16_t> links;
    std::uint16_t flags = 0;
};

// Their ids are 100 above their indices.
inline odl::formats::LevelNavigation waypoints_at(const std::vector<WaypointAt>& waypoints) {
    using odl::formats::LevelNavigation;
    LevelNavigation navigation;
    for (const auto& waypoint : waypoints) {
        LevelNavigation::Node node;
        node.position = waypoint.position;
        node.links.fill(LevelNavigation::none);
        for (std::size_t i = 0; i < waypoint.links.size(); ++i) {
            node.links[i] = waypoint.links[i];
        }
        node.flags = waypoint.flags;
        node.id = static_cast<std::uint16_t>(100 + navigation.nodes.size());
        navigation.nodes.push_back(node);
    }
    return navigation;
}

// A path around the end of the wall, from one side to the other. Waypoints 0 and 3 have the same z.
inline odl::formats::LevelNavigation round_the_wall() {
    return waypoints_at(
        {{{-200, 64, 0}, {1}}, {{-200, 64, 200}, {0, 2}}, {{200, 64, 200}, {1, 3}}, {{200, 64, 0}, {2}}});
}
