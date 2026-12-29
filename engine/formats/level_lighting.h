#pragma once

#include "engine/formats/level_bsp.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats {

// .lf and .ls: one lightmap rectangle per BSP face and the samples the rectangles index.
struct LevelLightmaps {
    static constexpr std::int32_t luxel_size = 64; // level units per sample

    struct FaceLightmap {
        std::int32_t s_min = 0; // where the first sample lies on the face's lightmap axes, in level units
        std::int32_t t_min = 0;
        std::int32_t width = 0; // in samples
        std::int32_t height = 0;
        std::uint32_t first_sample = 0;

        bool lit() const { return width > 0 && height > 0; }
        std::size_t sample_count() const { return static_cast<std::size_t>(width) * static_cast<std::size_t>(height); }
    };

    std::vector<FaceLightmap> faces;
    std::vector<std::uint16_t> samples; // RGB565, rows of width samples

    static LevelLightmaps parse(std::span<const std::byte> faces_file, std::span<const std::byte> samples_file);

    std::span<const std::uint16_t> samples_of(const FaceLightmap& face) const;
};

// The coordinate axes (0 = x, 1 = y, 2 = z) a lightmap's s and t run along.
struct LightmapAxes {
    int s = 0;
    int t = 0;

    bool operator==(const LightmapAxes&) const = default;
};

LightmapAxes lightmap_axes(const LevelBsp::Plane& plane);

// .lgt, .rgb and .int: the point lights of one level.
struct LevelLights {
    struct Light {
        Vec3 position;
        float radius = 0; // the game multiplies it by 20
        std::array<std::uint8_t, 3> colour{255, 255, 255};
        std::uint32_t intensity = 0;
        std::uint32_t entity_id = 0;
        std::uint32_t link = 0;
    };

    std::vector<Light> lights;

    // An empty span for the colour or intensity file means that the file is missing.
    static LevelLights parse(std::span<const std::byte> positions_file, std::span<const std::byte> colours_file,
                             std::span<const std::byte> intensities_file);
};

} // namespace odl::formats
