#pragma once

#include "engine/formats/level_bsp.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

// Levels for the tests that are put together from convex solids, in level units.

using Planes = std::vector<odl::formats::LevelBsp::Plane>;

// The planes of an axis-aligned box. The solid is the space behind all of them.
inline Planes box(const odl::formats::Vec3& low, const odl::formats::Vec3& high) {
    return {{{1, 0, 0}, high.x, 0}, {{-1, 0, 0}, -low.x, 3}, {{0, 1, 0}, high.y, 1},
            {{0, -1, 0}, -low.y, 4}, {{0, 0, 1}, high.z, 2}, {{0, 0, -1}, -low.z, 5}};
}

// Each list of solids becomes one model of the level. `water` goes into the first model.
inline odl::formats::LevelBsp solid_level(const std::vector<std::vector<Planes>>& models,
                                          const std::optional<Planes>& water = std::nullopt) {
    using odl::formats::LevelBsp;
    constexpr auto empty = LevelBsp::ClipNode::empty;
    constexpr auto solid = LevelBsp::ClipNode::solid;
    LevelBsp bsp;
    for (const auto& solids : models) {
        const auto first_node = static_cast<std::int32_t>(bsp.clip_nodes.size());
        for (std::size_t i = 0; i < solids.size(); ++i) {
            const auto next = static_cast<std::int32_t>(bsp.clip_nodes.size() + solids[i].size());
            const auto beside = i + 1 < solids.size() ? next : empty;
            for (const auto& plane : solids[i]) {
                const auto inside = static_cast<std::int32_t>(bsp.clip_nodes.size()) + 1;
                LevelBsp::ClipNode node;
                node.plane = static_cast<std::int32_t>(bsp.planes.size());
                node.children = {beside, inside < next ? inside : solid};
                bsp.clip_nodes.push_back(node);
                bsp.planes.push_back(plane);
            }
        }
        LevelBsp::Model model;
        model.mins = {-4000, -4000, -4000};
        model.maxs = {4000, 4000, 4000};
        model.head_nodes = {0, solids.empty() ? empty : first_node, empty, empty};
        bsp.models.push_back(model);
    }
    if (water) {
        const auto leaf = [](std::int32_t number) { return -(number + 1); };
        bsp.leaves.resize(2);
        bsp.leaves[0].contents = empty;
        bsp.leaves[1].contents = -3;
        for (const auto& plane : *water) {
            LevelBsp::Node node;
            node.plane = static_cast<std::int32_t>(bsp.planes.size());
            const bool last = bsp.nodes.size() + 1 == water->size();
            const auto inside = last ? leaf(1) : static_cast<std::int32_t>(bsp.nodes.size()) + 1;
            node.children = {leaf(0), inside};
            bsp.nodes.push_back(node);
            bsp.planes.push_back(plane);
        }
    }
    return bsp;
}
