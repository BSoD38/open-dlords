#include "engine/level/wall_light.h"

#include "engine/formats/level_lighting.h"
#include "engine/formats/rgb565.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace odl::level {

namespace {

using formats::LevelBsp;
using formats::Vec3;

constexpr float min_range = 1.0F;
constexpr auto sample_step = static_cast<float>(formats::LevelLightmaps::luxel_size);

// The game computes in integers, truncating the fraction.
std::int64_t truncated(float number) {
    constexpr float max_value = 1.0e9F;
    return static_cast<std::int64_t>(std::clamp(number, -max_value, max_value));
}

std::size_t paint_face(LevelMesh& mesh, const LevelBsp& bsp, const LightmapPatch& patch, const WallLight& light) {
    const auto plane_number = bsp.faces[patch.face].plane;
    if (plane_number >= bsp.planes.size()) {
        return 0;
    }
    const auto& plane = bsp.planes[plane_number];
    const float full_range = std::max(light.range, min_range);
    const float from_plane = dot(plane.normal, light.position) - plane.distance;
    // The spot's radius is the light's range less its distance from the wall's plane.
    const auto radius = truncated(static_cast<float>(truncated(full_range)) - std::abs(from_plane));
    if (radius < 1) {
        return 0;
    }
    const Vec3 foot = light.position - plane.normal * from_plane;
    const auto axes = formats::lightmap_axes(plane);
    const float foot_s = component(foot, axes.s) - static_cast<float>(patch.s_min);
    const float foot_t = component(foot, axes.t) - static_cast<float>(patch.t_min);
    std::array<float, 3> per_unit{};
    for (std::size_t channel = 0; channel < 3; ++channel) {
        per_unit[channel] = static_cast<float>(light.colour[channel]) / full_range;
    }

    std::size_t raised = 0;
    for (std::uint32_t row = 0; row < patch.height; ++row) {
        const auto along_t = std::abs(truncated(foot_t - static_cast<float>(row) * sample_step));
        auto* texel = &mesh.lightmap.rgba[(std::size_t{patch.y + row} * mesh.lightmap.width + patch.x) * 4];
        for (std::uint32_t column = 0; column < patch.width; ++column, texel += 4) {
            const auto along_s = std::abs(truncated(foot_s - static_cast<float>(column) * sample_step));
            // The game's distance metric between a sample and the foot of the light.
            const auto from_foot = std::max(along_s, along_t) + (std::min(along_s, along_t) >> 1);
            if (from_foot >= radius) {
                continue;
            }
            const auto left = static_cast<float>(radius - from_foot);
            const auto red = truncated(left * per_unit[0]);
            const auto green = truncated(left * per_unit[1]);
            const auto blue = truncated(left * per_unit[2]);
            // The game's samples are RGB565.
            const auto given =
                formats::rgb565_to_rgb888(static_cast<std::uint16_t>((red >> 3) << 11 | (green >> 2) << 5 | blue >> 3));
            bool brighter = false;
            for (std::size_t channel = 0; channel < 3; ++channel) {
                if (std::to_integer<std::uint8_t>(texel[channel]) < given[channel]) {
                    texel[channel] = static_cast<std::byte>(given[channel]);
                    brighter = true;
                }
            }
            raised += brighter ? 1 : 0;
        }
    }
    return raised;
}

} // namespace

std::size_t paint(LevelMesh& mesh, const LevelBsp& bsp, const WallLight& light) {
    const bool sound = std::isfinite(light.position.x) && std::isfinite(light.position.y) &&
                       std::isfinite(light.position.z) && std::isfinite(light.range);
    if (!sound || bsp.nodes.empty()) {
        return 0;
    }
    const auto patch_of = [&](std::size_t face) -> const LightmapPatch* {
        const auto found =
            std::lower_bound(mesh.patches.begin(), mesh.patches.end(), face,
                             [](const LightmapPatch& patch, std::size_t wanted) { return patch.face < wanted; });
        return found != mesh.patches.end() && found->face == face ? &*found : nullptr;
    };

    std::size_t raised = 0;
    std::vector<std::int32_t> waiting{0};
    while (!waiting.empty()) {
        auto node = waiting.back();
        waiting.pop_back();
        while (node >= 0 && static_cast<std::size_t>(node) < bsp.nodes.size()) {
            const auto& fork = bsp.nodes[static_cast<std::size_t>(node)];
            if (fork.plane < 0 || static_cast<std::size_t>(fork.plane) >= bsp.planes.size()) {
                break;
            }
            const auto& plane = bsp.planes[static_cast<std::size_t>(fork.plane)];
            const float from_plane = dot(plane.normal, light.position) - plane.distance;
            if (from_plane > light.range) {
                node = fork.children[0];
            } else if (from_plane < -light.range) {
                node = fork.children[1];
            } else {
                for (std::size_t i = 0; i < fork.face_count; ++i) {
                    const auto face = std::size_t{fork.first_face} + i;
                    if (const auto* patch = face < bsp.faces.size() ? patch_of(face) : nullptr) {
                        raised += paint_face(mesh, bsp, *patch, light);
                    }
                }
                waiting.push_back(fork.children[0]);
                node = fork.children[1];
            }
        }
    }
    return raised;
}

} // namespace odl::level
