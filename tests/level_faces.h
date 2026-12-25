#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstdint>
#include <initializer_list>

inline odl::formats::LevelBsp::TextureInfo texture_info(std::array<float, 4> s_axis, std::array<float, 4> t_axis,
                                                        odl::formats::Vec3 anchor, std::int32_t texture) {
    odl::formats::LevelBsp::TextureInfo info;
    info.s_axis = s_axis;
    info.t_axis = t_axis;
    info.anchor = anchor;
    info.texture = texture;
    return info;
}

// Adds a face with the given vertices, each with an edge of its own that every second vertex
// reads backwards. Edge 0 cannot be read backwards, so it stays unused.
inline void add_face(odl::formats::LevelBsp& bsp, std::initializer_list<odl::formats::Vec3> corners,
                     std::uint32_t info) {
    using odl::formats::LevelBsp;
    if (bsp.edges.empty()) {
        bsp.edges.push_back({});
    }
    LevelBsp::Face face;
    face.first_edge = static_cast<std::uint32_t>(bsp.surface_edges.size());
    face.edge_count = static_cast<std::uint32_t>(corners.size());
    face.texture_info = info;
    bool backwards = false;
    for (const auto& corner : corners) {
        const auto vertex = static_cast<std::uint32_t>(bsp.vertices.size());
        const auto edge = static_cast<std::int32_t>(bsp.edges.size());
        bsp.vertices.push_back(corner);
        bsp.vertices.push_back({-1, -1, -1});
        LevelBsp::Edge made;
        made.vertices =
            backwards ? decltype(made.vertices){vertex + 1, vertex} : decltype(made.vertices){vertex, vertex + 1};
        bsp.edges.push_back(made);
        bsp.surface_edges.push_back(backwards ? -edge : edge);
        backwards = !backwards;
    }
    bsp.faces.push_back(face);
}

inline void add_model(odl::formats::LevelBsp& bsp, std::uint32_t first_face, std::uint32_t face_count) {
    odl::formats::LevelBsp::Model model;
    model.first_face = first_face;
    model.face_count = face_count;
    bsp.models.push_back(model);
}
