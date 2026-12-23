#include "engine/level/level_mesh.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/rgb565.h"

#include <algorithm>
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

constexpr auto sample_step = static_cast<float>(formats::LevelLightmaps::luxel_size);
constexpr std::uint32_t white_patch_side = 2;
constexpr std::array<float, 2> middle_of_white_patch{white_patch_side / 2.0F, white_patch_side / 2.0F};

struct Rectangle {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

// Lays the rectangles in rows, the highest first, in a picture `width` wide. Gives the height
// they take, with their places filled in.
std::uint32_t lay_in_rows(std::vector<Rectangle>& rectangles, std::uint32_t width) {
    std::vector<std::size_t> order(rectangles.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) { return rectangles[a].height > rectangles[b].height; });
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t row_height = 0;
    for (const auto index : order) {
        auto& rectangle = rectangles[index];
        if (x + rectangle.width > width) {
            x = 0;
            y += row_height;
            row_height = 0;
        }
        rectangle.x = x;
        rectangle.y = y;
        x += rectangle.width;
        row_height = std::max(row_height, rectangle.height);
    }
    return y + row_height;
}

// The first rectangle is the white patch; each of the others holds the samples of the face in
// `lit_faces` at the same place less one.
formats::Picture lightmap_picture(std::vector<Rectangle>& rectangles, const std::vector<std::size_t>& lit_faces,
                                  const formats::LevelLightmaps* lightmaps) {
    std::size_t area = 0;
    for (const auto& rectangle : rectangles) {
        area += std::size_t{rectangle.width} * rectangle.height;
    }
    std::uint32_t width = largest_lightmap_side;
    std::uint32_t height = largest_lightmap_side;
    const auto grow = [&] {
        (height < width ? height : width) *= 2;
        if (width > formats::Picture::max_side) {
            throw FormatError("level: more lightmaps than one picture holds");
        }
    };
    while (std::size_t{width} * height < area) {
        grow();
    }
    while (lay_in_rows(rectangles, width) > height) {
        grow();
    }

    formats::Picture picture;
    picture.width = width;
    picture.height = height;
    picture.rgba.assign(std::size_t{width} * height * 4, std::byte{0xFF});
    for (std::size_t i = 0; i < lit_faces.size(); ++i) {
        const auto& rectangle = rectangles[i + 1];
        const auto samples = lightmaps->samples_of(lightmaps->faces[lit_faces[i]]);
        for (std::uint32_t row = 0; row < rectangle.height; ++row) {
            auto* texel = &picture.rgba[(std::size_t{rectangle.y + row} * width + rectangle.x) * 4];
            for (std::uint32_t column = 0; column < rectangle.width; ++column) {
                for (const auto part : formats::rgb565_to_rgb888(brightened(samples[row * rectangle.width + column]))) {
                    *texel++ = static_cast<std::byte>(part);
                }
                ++texel;
            }
        }
    }
    return picture;
}

float component(Vec3 point, int axis) {
    return axis == 0 ? point.x : axis == 1 ? point.y : point.z;
}

} // namespace

std::array<float, 2> texture_coordinates(const LevelBsp::TextureInfo& info, Vec3 point, std::uint32_t texture_size) {
    const Vec3 from_anchor{point.x - info.anchor.x, point.y - info.anchor.y, point.z - info.anchor.z};
    const bool stretched = (info.texture_flags() & stretched_flag) != 0;
    const auto size = static_cast<float>(texture_size);
    return {along(info.s_axis, from_anchor, stretched) / size, along(info.t_axis, from_anchor, stretched) / size};
}

std::uint16_t brightened(std::uint16_t sample) {
    const auto red = std::min((sample >> 11) + 2, 0x1F);
    const auto green = std::min(((sample >> 5) & 0x3F) + 4, 0x3F);
    const auto blue = std::min((sample & 0x1F) + 3, 0x1F);
    return static_cast<std::uint16_t>(red << 11 | green << 5 | blue);
}

LevelMesh LevelMesh::build(const LevelBsp& bsp, std::span<const std::uint32_t> texture_sizes,
                           const formats::LevelLightmaps* lightmaps) {
    if (lightmaps != nullptr && lightmaps->faces.size() != bsp.faces.size()) {
        throw FormatError("level: not a lightmap for each face");
    }
    LevelMesh mesh;
    std::vector<Rectangle> rectangles{{0, 0, white_patch_side, white_patch_side}};
    std::vector<std::size_t> lit_faces;
    // For each vertex its face's rectangle, to place the lightmap coordinates once those are laid.
    std::vector<std::size_t> rectangle_of_vertex;
    // `lit_at` gives the place whose light a corner takes.
    const auto add_fan = [&](std::size_t face, const auto& texture_coordinates_of, const auto& lit_at) {
        const auto corners = bsp.face_vertices(bsp.faces[face]);
        const auto first = static_cast<std::uint32_t>(mesh.vertices.size());

        std::size_t rectangle = 0;
        const auto& plane = bsp.planes.at(bsp.faces[face].plane);
        const auto axes = formats::lightmap_axes(plane);
        const formats::LevelLightmaps::FaceLightmap* samples = nullptr;
        if (lightmaps != nullptr && lightmaps->faces[face].lit()) {
            samples = &lightmaps->faces[face];
            rectangle = rectangles.size();
            rectangles.push_back(
                {0, 0, static_cast<std::uint32_t>(samples->width), static_cast<std::uint32_t>(samples->height)});
            lit_faces.push_back(face);
        }
        for (const auto& corner : corners) {
            const Vec3 lit = lit_at(corner, corners);
            const auto among_samples = [&](int axis, std::int32_t first_sample) {
                return (component(lit, axis) - static_cast<float>(first_sample)) / sample_step;
            };
            const auto on_lightmap = samples == nullptr ? middle_of_white_patch
                                                        : std::array{among_samples(axes.s, samples->s_min),
                                                                     among_samples(axes.t, samples->t_min)};
            mesh.vertices.push_back({corner,
                                     texture_coordinates_of(corner),
                                     on_lightmap,
                                     plane.normal,
                                     {static_cast<std::uint16_t>(axes.s), static_cast<std::uint16_t>(axes.t)}});
            rectangle_of_vertex.push_back(rectangle);
        }
        for (std::uint32_t i = 1; i + 1 < corners.size(); ++i) {
            mesh.indices.insert(mesh.indices.end(), {first, first + i + 1, first + i});
        }
    };
    const auto too_large_a_lightmap = [&](std::size_t face) {
        return lightmaps != nullptr && (lightmaps->faces[face].width > largest_lightmap_side ||
                                        lightmaps->faces[face].height > largest_lightmap_side);
    };
    std::vector<std::size_t> water;
    try {
        for (std::uint32_t number = 0; number < bsp.models.size(); ++number) {
            const auto& model = bsp.models[number];
            std::map<std::uint32_t, std::vector<std::size_t>> faces_by_texture;
            for (std::size_t i = 0; i < model.face_count; ++i) {
                const auto face = std::size_t{model.first_face} + i;
                const auto& info = bsp.texture_infos.at(bsp.faces.at(face).texture_info);
                const bool liquid = info.has_texture() && (info.texture_flags() & liquid_flags) != 0;
                mesh.liquid_faces += liquid ? 1 : 0;
                if (!info.has_texture()) {
                    ++mesh.faces_without_texture;
                } else if (liquid && ((info.texture_flags() & water_flag) == 0 || bsp.faces[face].side != 0)) {
                    continue;
                } else if (!liquid &&
                           (info.texture_index() >= texture_sizes.size() || texture_sizes[info.texture_index()] == 0)) {
                    throw FormatError("level: a face with a texture the level does not have");
                } else if (too_large_a_lightmap(face)) {
                    ++mesh.faces_with_too_large_a_lightmap;
                } else if (liquid) {
                    water.push_back(face);
                } else {
                    faces_by_texture[static_cast<std::uint32_t>(info.texture_index())].push_back(face);
                }
            }
            for (const auto& [texture, faces] : faces_by_texture) {
                Batch batch{number, texture, static_cast<std::uint32_t>(mesh.indices.size()), 0};
                for (const auto face : faces) {
                    const auto& info = bsp.texture_infos[bsp.faces[face].texture_info];
                    add_fan(
                        face,
                        [&](Vec3 corner) { return texture_coordinates(info, corner, texture_sizes[texture]); },
                        [](Vec3 corner, std::span<const Vec3>) { return corner; });
                    ++mesh.drawn_faces;
                }
                batch.index_count = static_cast<std::uint32_t>(mesh.indices.size()) - batch.first_index;
                if (batch.index_count != 0) {
                    mesh.batches.push_back(batch);
                }
            }
        }
        mesh.first_water_index = static_cast<std::uint32_t>(mesh.indices.size());
        for (const auto face : water) {
            add_fan(
                face,
                [](Vec3 corner) { return std::array{corner.x / wave_picture_span, corner.z / wave_picture_span}; },
                [](Vec3 corner, std::span<const Vec3> corners) {
                    const auto highest = std::max_element(corners.begin(), corners.end(),
                                                          [](Vec3 a, Vec3 b) { return a.y < b.y; });
                    return Vec3{corner.x, highest->y, corner.z};
                });
            ++mesh.water_faces;
        }
        mesh.water_index_count = static_cast<std::uint32_t>(mesh.indices.size()) - mesh.first_water_index;
    } catch (const std::out_of_range&) {
        throw FormatError("level: a face, a plane, an edge or a corner the level does not have");
    }

    mesh.lightmap = lightmap_picture(rectangles, lit_faces, lightmaps);
    for (std::size_t i = 0; i < lit_faces.size(); ++i) {
        const auto& rectangle = rectangles[i + 1];
        const auto& samples = lightmaps->faces[lit_faces[i]];
        mesh.patches.push_back({static_cast<std::uint32_t>(lit_faces[i]), rectangle.x, rectangle.y, rectangle.width,
                                rectangle.height, samples.s_min, samples.t_min});
    }
    std::sort(mesh.patches.begin(), mesh.patches.end(),
              [](const LightmapPatch& a, const LightmapPatch& b) { return a.face < b.face; });
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        const auto& rectangle = rectangles[rectangle_of_vertex[i]];
        mesh.vertices[i].lightmap_coordinates[0] += static_cast<float>(rectangle.x);
        mesh.vertices[i].lightmap_coordinates[1] += static_cast<float>(rectangle.y);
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
