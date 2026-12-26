#include "level_commands.h"

#include "tga.h"

#include "engine/formats/io.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/level_navigation.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/level_textures.h"
#include "engine/formats/rgb565.h"
#include "engine/level/doors.h"
#include "engine/level/level_mesh.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

namespace {

std::vector<std::byte> read_companion(const fs::path& bsp, const std::string& extension) {
    const auto name = text_of(bsp.stem()) + "." + extension;
    const auto path = find_file_ignoring_case(bsp.parent_path().empty() ? fs::path(".") : bsp.parent_path(), name);
    if (!path) {
        throw std::runtime_error("no " + name + " beside " + text_of(bsp));
    }
    return read_file(*path);
}

struct Level {
    LevelBsp bsp;
    LevelTextures textures;
    LevelLightmaps lightmaps;
    LevelLights lights;
    LevelNavigation navigation;
    LevelObjects objects;

    explicit Level(const fs::path& bsp_path)
        : bsp(LevelBsp::parse(read_file(bsp_path))),
          textures(LevelTextures::parse(read_companion(bsp_path, "twd"))),
          lightmaps(LevelLightmaps::parse(read_companion(bsp_path, "lf"), read_companion(bsp_path, "ls"))),
          lights(LevelLights::parse(read_companion(bsp_path, "lgt"), read_companion(bsp_path, "rgb"), read_companion(bsp_path, "int"))),
          navigation(LevelNavigation::parse(read_companion(bsp_path, "nvs"), read_companion(bsp_path, "l2n"))),
          objects(LevelObjects::parse(read_companion(bsp_path, "bol"))) {}
};

std::string file_name_for(std::size_t index, const LevelTextures::Texture& texture) {
    auto number = std::to_string(index);
    number.insert(0, 3 - std::min<std::size_t>(3, number.size()), '0');
    std::string name = number + "_" + texture.name;
    std::replace_if(name.begin(), name.end(), [](char c) { return c == '\\' || c == '/' || c == ' '; }, '_');
    return name + ".tga";
}

std::vector<std::byte> as_bgra8888(std::span<const std::uint16_t> pixels) {
    std::vector<std::byte> bgra;
    bgra.reserve(pixels.size() * 4);
    for (const auto pixel : pixels) {
        const auto rgb = rgb565_to_rgb888(pixel);
        bgra.insert(bgra.end(), {std::byte{rgb[2]}, std::byte{rgb[1]}, std::byte{rgb[0]}, std::byte{255}});
    }
    return bgra;
}

} // namespace

int cmd_level(std::span<const std::string> args) {
    const Level level(args[0]);
    const auto& bsp = level.bsp;
    std::cout << "geometry: " << bsp.models.size() << " models, " << bsp.faces.size() << " faces, " << bsp.vertices.size()
              << " vertices, " << bsp.planes.size() << " planes, " << bsp.nodes.size() << " nodes, " << bsp.leaves.size()
              << " leaves, " << bsp.clip_nodes.size() << " clip nodes\n";

    std::map<std::string, std::size_t> classes;
    for (const auto& entity : bsp.entities) {
        ++classes[std::string(entity.find("classname").value_or("(none)"))];
    }
    std::cout << "entities:";
    for (const auto& [name, count] : classes) {
        std::cout << ' ' << count << ' ' << name;
    }
    std::cout << '\n';

    std::cout << "textures: " << level.textures.textures.size() << '\n';
    const auto lit = std::count_if(level.lightmaps.faces.begin(), level.lightmaps.faces.end(), [](const auto& face) { return face.lit(); });
    std::cout << "lightmaps: " << lit << " lit faces, " << level.lightmaps.samples.size() << " samples\n";
    std::cout << "lights: " << level.lights.lights.size() << '\n';
    std::cout << "waypoints: " << level.navigation.nodes.size() << '\n';

    std::map<char, std::size_t> kinds;
    for (const auto& object : level.objects.objects) {
        ++kinds[static_cast<char>(object.kind)];
    }
    std::cout << "objects:";
    for (const auto& [kind, count] : kinds) {
        std::cout << ' ' << count << ' ' << kind;
    }
    std::cout << '\n';
    return 0;
}

int cmd_levelents(std::span<const std::string> args) {
    const Level level(args[0]);
    for (std::size_t i = 0; i < level.bsp.entities.size(); ++i) {
        std::cout << "entity " << i << ':';
        for (const auto& [key, value] : level.bsp.entities[i].properties) {
            std::cout << ' ' << key << '=' << value;
        }
        std::cout << '\n';
    }
    for (std::size_t i = 0; i < level.bsp.models.size(); ++i) {
        const auto& model = level.bsp.models[i];
        std::printf("model %zu: kind %u, %u faces, box %g %g %g to %g %g %g\n", i, model.kind, model.face_count,
                    static_cast<double>(model.mins.x), static_cast<double>(model.mins.y), static_cast<double>(model.mins.z),
                    static_cast<double>(model.maxs.x), static_cast<double>(model.maxs.y), static_cast<double>(model.maxs.z));
    }
    const auto doors = odl::level::doors_of(level.bsp);
    for (std::size_t i = 0; i < doors.size(); ++i) {
        const auto& door = doors[i];
        const bool turns = door.kind == odl::level::Door::Kind::Rotating;
        std::printf("door %zu: id %u, model %u, %s %c to %g", i, door.id, door.model,
                    turns ? "turns about" : "slides along", "xyz"[door.axis], static_cast<double>(door.open_at));
        if (turns) {
            std::printf(", hinge at %g %g %g", static_cast<double>(door.hinge.x), static_cast<double>(door.hinge.y),
                        static_cast<double>(door.hinge.z));
        }
        std::printf("\n");
    }
    for (std::size_t i = 0; i < level.textures.textures.size(); ++i) {
        const auto& texture = level.textures.textures[i];
        std::printf("texture %zu: %s.%s %u\n", i, texture.name.c_str(), texture.extension.c_str(), texture.size);
    }
    for (std::size_t i = 0; i < level.lights.lights.size(); ++i) {
        const auto& light = level.lights.lights[i];
        std::printf("light %zu: at %g %g %g, radius %g, colour %u %u %u, intensity %u, entity %u, link %u\n", i,
                    static_cast<double>(light.position.x), static_cast<double>(light.position.y), static_cast<double>(light.position.z),
                    static_cast<double>(light.radius), light.colour[0], light.colour[1], light.colour[2], light.intensity,
                    light.entity_id, light.link);
    }
    for (std::size_t i = 0; i < level.navigation.nodes.size(); ++i) {
        const auto& node = level.navigation.nodes[i];
        std::printf("waypoint %zu: id %u at %g %g %g, flags %x, links", i, node.id, static_cast<double>(node.position.x),
                    static_cast<double>(node.position.y), static_cast<double>(node.position.z), node.flags);
        for (const auto link : node.links) {
            if (link != LevelNavigation::none) {
                std::printf(" %d", link);
            }
        }
        std::printf("\n");
    }
    for (std::size_t i = 0; i < level.objects.objects.size(); ++i) {
        const auto& object = level.objects.objects[i];
        std::printf("object %zu: %c%03u at %g %g %g, angles %g %g %g, options %u %u %u %u\n", i + 1, static_cast<char>(object.kind),
                    object.number, static_cast<double>(object.position.x), static_cast<double>(object.position.y),
                    static_cast<double>(object.position.z), static_cast<double>(object.angles.x), static_cast<double>(object.angles.y),
                    static_cast<double>(object.angles.z), object.options[0], object.options[1], object.options[2], object.options[3]);
    }
    return 0;
}

int cmd_levelobj(std::span<const std::string> args) {
    if (args.size() != 2) {
        throw std::runtime_error("expected <file.bsp> <out-dir>");
    }
    const fs::path bsp_path(args[0]);
    const fs::path out_dir(args[1]);
    const auto bsp = LevelBsp::parse(read_file(bsp_path));
    const auto textures = LevelTextures::parse(read_companion(bsp_path, "twd")).textures;
    const auto stem = text_of(bsp_path.stem());
    fs::create_directories(out_dir / "textures");

    std::ofstream materials(out_dir / (stem + ".mtl"));
    materials << "newmtl untextured\nKd 0.5 0.5 0.5\n";
    for (std::size_t i = 0; i < textures.size(); ++i) {
        const auto file_name = file_name_for(i, textures[i]);
        write_tga(out_dir / "textures" / file_name, textures[i].size, textures[i].size, as_bgra8888(textures[i].mips.front()));
        materials << "newmtl texture_" << i << "\nKd 1 1 1\nmap_Kd textures/" << file_name << '\n';
    }

    std::ofstream obj(out_dir / (stem + ".obj"));
    obj << "mtllib " << stem << ".mtl\n";
    for (const auto& vertex : bsp.vertices) {
        obj << "v " << vertex.x << ' ' << vertex.y << ' ' << vertex.z << '\n';
    }
    std::size_t next_coordinate = 1;
    for (std::size_t model_index = 0; model_index < bsp.models.size(); ++model_index) {
        const auto& model = bsp.models[model_index];
        obj << "o model_" << model_index << '\n';
        for (std::size_t i = 0; i < model.face_count; ++i) {
            const auto& face = bsp.faces[model.first_face + i];
            const auto& info = bsp.texture_infos[face.texture_info];
            const bool textured = info.has_texture() && info.texture_index() < textures.size();
            const std::uint32_t size = textured ? textures[info.texture_index()].size : 256;
            if (textured) {
                obj << "usemtl texture_" << info.texture_index() << '\n';
            } else {
                obj << "usemtl untextured\n";
            }
            for (const auto& corner : bsp.face_vertices(face)) {
                // The first row of a texture is its top; OBJ's v counts from the bottom.
                const auto at = odl::level::texture_coordinates(info, corner, size);
                obj << "vt " << at[0] << ' ' << -at[1] << '\n';
            }
            obj << 'f';
            for (std::size_t corner = 0; corner < face.edge_count; ++corner) {
                const auto edge = bsp.surface_edges[face.first_edge + corner];
                const auto vertex = edge >= 0 ? bsp.edges[static_cast<std::size_t>(edge)].vertices[0]
                                              : bsp.edges[static_cast<std::size_t>(-std::int64_t{edge})].vertices[1];
                obj << ' ' << vertex + 1 << '/' << next_coordinate++;
            }
            obj << '\n';
        }
    }
    obj.close();
    materials.close();
    if (!obj || !materials) {
        throw std::runtime_error("cannot write to " + text_of(out_dir));
    }
    std::cout << bsp.faces.size() << " faces, " << textures.size() << " textures\n";
    return 0;
}
