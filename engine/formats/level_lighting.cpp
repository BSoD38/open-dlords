#include "engine/formats/level_lighting.h"

#include "engine/formats/level_reading.h"

#include <cmath>

namespace odl::formats {

namespace {

constexpr std::size_t face_record_size = 24;
constexpr std::int32_t max_dimension = 0x7FFF;

constexpr std::size_t position_record_size = 16;
constexpr std::size_t colour_record_size = 4;
constexpr std::size_t intensity_record_size = 12;

// A sloped face whose normal has less Y than this is lit like a wall (1.5C 00404cd0).
constexpr double floor_normal_y = 0.95;

constexpr LightmapAxes wall_facing_x{2, 1};
constexpr LightmapAxes floor{0, 2};
constexpr LightmapAxes wall_facing_z{0, 1};

} // namespace

LevelLightmaps LevelLightmaps::parse(std::span<const std::byte> faces_file, std::span<const std::byte> samples_file) {
    ByteReader sample_reader(samples_file);
    const auto byte_count = sample_reader.read<std::uint32_t>();
    if (byte_count != sample_reader.remaining() || byte_count % 2 != 0) {
        throw FormatError("level lightmaps: sample file size does not match its header");
    }
    if (faces_file.size() % face_record_size != 0) {
        throw FormatError("level lightmaps: face file ends inside a record");
    }

    LevelLightmaps lightmaps;
    lightmaps.samples = read_u16_array(sample_reader, byte_count / 2);
    lightmaps.faces.reserve(faces_file.size() / face_record_size);
    ByteReader reader(faces_file);
    while (!reader.at_end()) {
        FaceLightmap face;
        face.s_min = reader.read<std::int32_t>();
        face.t_min = reader.read<std::int32_t>();
        face.width = reader.read<std::int32_t>();
        face.height = reader.read<std::int32_t>();
        const auto sample_count = reader.read<std::uint32_t>();
        const auto byte_offset = reader.read<std::int32_t>();
        if (face.width < 0 || face.height < 0 || face.width > max_dimension || face.height > max_dimension ||
            face.sample_count() != sample_count) {
            throw FormatError("level lightmaps: sample count does not match the rectangle");
        }
        if (face.lit()) {
            if (byte_offset < 0 || byte_offset % 2 != 0 || static_cast<std::size_t>(byte_offset) / 2 > lightmaps.samples.size() ||
                sample_count > lightmaps.samples.size() - static_cast<std::size_t>(byte_offset) / 2) {
                throw FormatError("level lightmaps: samples out of range");
            }
            face.first_sample = static_cast<std::uint32_t>(byte_offset) / 2;
        }
        lightmaps.faces.push_back(face);
    }
    return lightmaps;
}

std::span<const std::uint16_t> LevelLightmaps::samples_of(const FaceLightmap& face) const {
    if (face.first_sample > samples.size() || face.sample_count() > samples.size() - face.first_sample) {
        throw FormatError("level lightmaps: samples out of range");
    }
    return std::span(samples).subspan(face.first_sample, face.sample_count());
}

LightmapAxes lightmap_axes(const LevelBsp::Plane& plane) {
    switch (plane.type) {
    case 0:
    case 3:
        return wall_facing_x;
    case 1:
        return floor;
    case 2:
    case 5:
        return wall_facing_z;
    default:
        break;
    }
    if (static_cast<double>(std::abs(plane.normal.y)) >= floor_normal_y) {
        return floor;
    }
    return std::abs(plane.normal.x) > std::abs(plane.normal.z) ? wall_facing_x : wall_facing_z;
}

LevelLights LevelLights::parse(std::span<const std::byte> positions_file, std::span<const std::byte> colours_file,
                               std::span<const std::byte> intensities_file) {
    if (positions_file.size() % position_record_size != 0) {
        throw FormatError("level lights: position file ends inside a record");
    }
    const std::size_t count = positions_file.size() / position_record_size;
    if (!colours_file.empty() && colours_file.size() != count * colour_record_size) {
        throw FormatError("level lights: colour file does not match the light count");
    }
    // The intensity file starts with a count the game skips; it is not the number of lights.
    if (!intensities_file.empty() && intensities_file.size() != 4 + count * intensity_record_size) {
        throw FormatError("level lights: intensity file does not match the light count");
    }

    LevelLights result;
    result.lights.resize(count);
    ByteReader positions(positions_file);
    for (auto& light : result.lights) {
        light.position = read_vec3(positions);
        light.radius = positions.read<float>();
    }
    if (!colours_file.empty()) {
        ByteReader colours(colours_file);
        for (auto& light : result.lights) {
            for (auto& channel : light.colour) {
                channel = colours.read<std::uint8_t>();
            }
            colours.read<std::uint8_t>();
        }
    }
    if (!intensities_file.empty()) {
        ByteReader intensities(intensities_file);
        intensities.read<std::uint32_t>();
        for (auto& light : result.lights) {
            light.intensity = intensities.read<std::uint32_t>();
            light.entity_id = intensities.read<std::uint32_t>();
            light.link = intensities.read<std::uint32_t>();
        }
    }
    return result;
}

} // namespace odl::formats
