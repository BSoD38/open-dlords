#include "odl/level/level_mesh.h"

#include "odl/formats/byte_reader.h"
#include "odl/formats/rgb565.h"

#include <cmath>
#include <map>
#include <stdexcept>

namespace odl::level {

using formats::FormatError;
using formats::LevelBsp;
using formats::Vec3;

namespace {

constexpr float texels_per_axis_unit = 4.0F;
constexpr float usual_axis_length = 0.5F;

// In texels. Without `stretched_flag` a texel covers 1 / (4 |axis|) level units, with it |axis|.
float along(const std::array<float, 4>& axis, Vec3 from_anchor, bool stretched) {
    const float distance = from_anchor.x * axis[0] + from_anchor.y * axis[1] + from_anchor.z * axis[2];
    const float length = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (!stretched || length == 0.0F) {
        return texels_per_axis_unit * distance + axis[3];
    }
    // The game measures along the axis cut to the usual length and divides by what it cut by.
    const float cut = length / usual_axis_length;
    return (texels_per_axis_unit * distance / cut + axis[3]) / cut;
}

} // namespace

std::array<float, 2> texture_coordinates(const LevelBsp::TextureInfo& info, Vec3 point, std::uint32_t texture_size) {
    const Vec3 from_anchor{point.x - info.anchor.x, point.y - info.anchor.y, point.z - info.anchor.z};
    const bool stretched = (info.texture_flags() & stretched_flag) != 0;
    const auto size = static_cast<float>(texture_size);
    return {along(info.s_axis, from_anchor, stretched) / size, along(info.t_axis, from_anchor, stretched) / size};
}

LevelMesh LevelMesh::build(const LevelBsp& bsp, std::span<const std::uint32_t> texture_sizes) {
    LevelMesh mesh;
    try {
        for (std::uint32_t number = 0; number < bsp.models.size(); ++number) {
            const auto& model = bsp.models[number];
            std::map<std::uint32_t, std::vector<std::size_t>> faces_by_texture;
            for (std::size_t i = 0; i < model.face_count; ++i) {
                const auto face = std::size_t{model.first_face} + i;
                const auto& info = bsp.texture_infos.at(bsp.faces.at(face).texture_info);
                if (!info.has_texture()) {
                    ++mesh.faces_without_texture;
                } else if ((info.texture_flags() & liquid_flags) != 0) {
                    ++mesh.liquid_faces;
                } else if (info.texture_index() >= texture_sizes.size() || texture_sizes[info.texture_index()] == 0) {
                    throw FormatError("level: a face with a texture the level does not have");
                } else {
                    faces_by_texture[static_cast<std::uint32_t>(info.texture_index())].push_back(face);
                }
            }
            for (const auto& [texture, faces] : faces_by_texture) {
                Batch batch{number, texture, static_cast<std::uint32_t>(mesh.indices.size()), 0};
                for (const auto face : faces) {
                    const auto& info = bsp.texture_infos[bsp.faces[face].texture_info];
                    const auto corners = bsp.face_vertices(bsp.faces[face]);
                    const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
                    for (const auto& corner : corners) {
                        mesh.vertices.push_back({corner, texture_coordinates(info, corner, texture_sizes[texture])});
                    }
                    for (std::uint32_t i = 1; i + 1 < corners.size(); ++i) {
                        mesh.indices.insert(mesh.indices.end(), {first, first + i + 1, first + i});
                    }
                    ++mesh.drawn_faces;
                }
                batch.index_count = static_cast<std::uint32_t>(mesh.indices.size()) - batch.first_index;
                if (batch.index_count != 0) {
                    mesh.batches.push_back(batch);
                }
            }
        }
    } catch (const std::out_of_range&) {
        throw FormatError("level: a face, an edge or a corner the level does not have");
    }
    return mesh;
}

std::vector<formats::Picture> pictures(const formats::LevelTextures::Texture& texture) {
    std::vector<formats::Picture> levels;
    std::uint32_t side = texture.size;
    for (const auto& pixels : texture.mips) {
        if (side == 0 || pixels.size() != std::size_t{side} * side) {
            throw FormatError("level: a texture whose pixels do not fit its size");
        }
        formats::Picture picture;
        picture.width = side;
        picture.height = side;
        picture.rgba.reserve(pixels.size() * 4);
        for (const auto pixel : pixels) {
            for (const auto part : formats::rgb565_to_rgb888(pixel)) {
                picture.rgba.push_back(static_cast<std::byte>(part));
            }
            picture.rgba.push_back(std::byte{0xFF});
        }
        levels.push_back(std::move(picture));
        side /= 2;
    }
    return levels;
}

} // namespace odl::level
