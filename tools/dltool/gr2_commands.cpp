#include "gr2_commands.h"

#include "arguments.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/gr2.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/io.h"
#include "engine/formats/text.h"
#include "tga.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

namespace {

using Location = Gr2File::Location;

std::string_view name_of(Gr2File::Compression compression) {
    switch (compression) {
    case Gr2File::Compression::None:
        return "plain";
    case Gr2File::Compression::Oodle0:
        return "Oodle0";
    case Gr2File::Compression::Oodle1:
        return "Oodle1";
    }
    return "?";
}

struct Dump {
    std::size_t depth_limit = 12;
    std::size_t item_limit = 4;
    std::set<Location> shown;

    static std::string indent(std::size_t depth) { return std::string(depth * 2, ' '); }

    void numbers(const Gr2Object& object, const Gr2Member& member) {
        const bool whole = member.kind != Gr2Kind::Real32 && member.kind != Gr2Kind::Real16;
        for (std::uint32_t i = 0; i < member.count; ++i) {
            std::cout << ' ';
            if (whole) {
                std::cout << object.integer(member.name, i);
            } else {
                std::cout << object.real(member.name, i);
            }
        }
    }

    bool all_numbers(const Gr2Type& type) {
        return std::all_of(type.members.begin(), type.members.end(), [](const Gr2Member& m) { return is_number(m.kind); });
    }

    void row(const Gr2Object& object) {
        for (const auto& member : object.type().members) {
            numbers(object, member);
        }
    }

    void array(const Gr2Array& items, std::size_t depth) {
        if (items.empty() || depth > depth_limit) {
            return;
        }
        const std::size_t listed = std::min(items.size(), item_limit);
        for (std::size_t i = 0; i < listed; ++i) {
            const auto item = items[i];
            std::cout << indent(depth) << '[' << i << ']';
            if (all_numbers(items.type())) {
                row(item);
                std::cout << '\n';
            } else {
                std::cout << '\n';
                object(item, depth + 1);
            }
        }
        if (listed < items.size()) {
            std::cout << indent(depth) << "... " << items.size() - listed << " more\n";
        }
    }

    void object(const Gr2Object& object, std::size_t depth) {
        if (depth > depth_limit) {
            return;
        }
        for (const auto& member : object.type().members) {
            std::cout << indent(depth) << member.name;
            switch (member.kind) {
            case Gr2Kind::String:
                std::cout << " = \"" << object.text(member.name) << "\"\n";
                break;
            case Gr2Kind::Transform: {
                const auto t = object.transform(member.name);
                std::cout << " = flags " << t.flags << ", at " << t.position[0] << ' ' << t.position[1] << ' '
                          << t.position[2] << ", orientation " << t.orientation[0] << ' ' << t.orientation[1] << ' '
                          << t.orientation[2] << ' ' << t.orientation[3] << ", scale";
                for (const float value : t.scale_shear) {
                    std::cout << ' ' << value;
                }
                std::cout << '\n';
                break;
            }
            case Gr2Kind::Inline:
                std::cout << ":\n";
                for (std::uint32_t i = 0; i < member.count; ++i) {
                    this->object(object.part(member.name, i), depth + 1);
                }
                break;
            case Gr2Kind::Reference:
            case Gr2Kind::VariantReference: {
                const bool described = member.kind == Gr2Kind::VariantReference || member.type.has_value();
                const auto target = described ? object.target(member.name) : std::nullopt;
                if (!target) {
                    std::cout << " -> nothing\n";
                } else if (!shown.insert(target->location()).second) {
                    std::cout << " -> section " << target->location().section << " at " << target->location().offset
                              << " (shown above)\n";
                } else {
                    std::cout << " -> section " << target->location().section << " at " << target->location().offset
                              << '\n';
                    this->object(*target, depth + 1);
                }
                break;
            }
            case Gr2Kind::EmptyReference:
                std::cout << " -> (no description)\n";
                break;
            case Gr2Kind::ReferenceToArray:
            case Gr2Kind::ArrayOfReferences:
            case Gr2Kind::ReferenceToVariantArray: {
                const auto items = object.array(member.name);
                std::cout << ": " << items.size() << (items.size() == 1 ? " element" : " elements");
                if (member.kind == Gr2Kind::ReferenceToVariantArray && !items.empty()) {
                    std::cout << " of";
                    for (const auto& part : items.type().members) {
                        std::cout << ' ' << part.name << '[' << part.count << "] " << name_of(part.kind) << ',';
                    }
                }
                std::cout << '\n';
                array(items, depth + 1);
                break;
            }
            default:
                std::cout << " =";
                numbers(object, member);
                std::cout << '\n';
                break;
            }
        }
    }
};

// Reads every structure that the file's own structure leads to, each once as each type it is
// referenced as. The waiting list stands in for recursion, which a file could make as deep as it likes.
class Walk {
public:
    explicit Walk(const Gr2File& file) {
        visit(file.root_type, Gr2Object::root(file));
        while (!waiting_.empty()) {
            const auto object = std::move(waiting_.back());
            waiting_.pop_back();
            read(object);
        }
    }

    std::size_t objects() const { return objects_; }

private:
    void visit(std::optional<Location> type, const Gr2Object& object) {
        if (type && seen_.insert({*type, object.location()}).second) {
            waiting_.push_back(object);
        }
    }

    void visit(std::optional<Location> type, const Gr2Array& items) {
        const auto& members = items.type().members;
        const bool plain =
            std::all_of(members.begin(), members.end(), [](const Gr2Member& m) { return is_number(m.kind); });
        if (plain && items.contiguous()) {
            objects_ += items.size();
            return;
        }
        for (std::size_t i = 0; i < items.size(); ++i) {
            visit(type, items[i]);
        }
    }

    void read(const Gr2Object& object) {
        ++objects_;
        for (const auto& member : object.type().members) {
            // A variant member starts with a pointer to the type of what it points to.
            const auto variant_type = [&] { return object.file().pointer(object.location() + member.offset); };
            switch (member.kind) {
            case Gr2Kind::String:
                object.text(member.name);
                break;
            case Gr2Kind::Transform:
                object.transform(member.name);
                break;
            case Gr2Kind::Inline:
                for (std::uint32_t i = 0; i < member.count; ++i) {
                    read(object.part(member.name, i));
                }
                break;
            case Gr2Kind::Reference:
            case Gr2Kind::VariantReference: {
                const auto type = member.kind == Gr2Kind::Reference ? member.type : variant_type();
                if (const auto target = type ? object.target(member.name) : std::nullopt) {
                    visit(type, *target);
                }
                break;
            }
            case Gr2Kind::ReferenceToArray:
            case Gr2Kind::ArrayOfReferences:
                visit(member.type, object.array(member.name));
                break;
            case Gr2Kind::ReferenceToVariantArray:
                visit(variant_type(), object.array(member.name));
                break;
            default:
                break;
            }
        }
    }

    std::set<std::pair<Location, Location>> seen_;
    std::vector<Gr2Object> waiting_;
    std::size_t objects_ = 0;
};

std::vector<fs::path> granny_files(const fs::path& folder) {
    std::vector<fs::path> files;
    for (const auto& entry : fs::recursive_directory_iterator(folder)) {
        if (entry.is_regular_file() && same_ignoring_case(text_of(entry.path().extension()), ".gr2")) {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

void print_sections(const Gr2File& file, std::span<const std::byte> bytes) {
    std::printf("tag %08X, checksum %s\n", file.tag,
                Gr2File::checksum(bytes) == Gr2File::stored_checksum(bytes) ? "holds" : "does not hold");
    for (std::size_t i = 0; i < file.sections.size(); ++i) {
        const auto& section = file.sections[i];
        std::cout << "section " << i << ": " << section.data.size() << " bytes, " << name_of(section.compression)
                  << ", aligned to " << section.alignment << '\n';
    }
}

std::string numbered(std::size_t count, std::string_view one, std::string_view many) {
    return std::to_string(count) + ' ' + std::string(count == 1 ? one : many);
}

std::string curve_summary(const Gr2Scene::Curve& curve) {
    if (curve.knots.empty()) {
        return "none";
    }
    return numbered(curve.knots.size(), "knot", "knots") + " of degree " + std::to_string(curve.degree);
}

} // namespace

int cmd_gr2(std::span<const std::string> args) {
    const auto bytes = read_file(args[0]);
    const auto file = Gr2File::parse(bytes);
    print_sections(file, bytes);
    const auto scene = Gr2Scene::read(file);

    std::cout << "made with " << scene.art_tool.name << ", " << scene.art_tool.units_per_meter
              << " units to the metre, up " << scene.art_tool.up.x << ' ' << scene.art_tool.up.y << ' '
              << scene.art_tool.up.z << '\n';
    for (std::size_t i = 0; i < scene.textures.size(); ++i) {
        const auto& texture = scene.textures[i];
        std::size_t stored = 0;
        for (const auto& level : texture.mip_levels) {
            stored += level.pixels.size();
        }
        std::cout << "texture " << i << ": " << texture.width << " x " << texture.height << ", encoding "
                  << texture.encoding << '/' << texture.sub_format << ", " << texture.bytes_per_pixel
                  << " bytes a pixel, " << (texture.has_alpha() ? "with alpha, " : "") << stored << " bytes in "
                  << numbered(texture.mip_levels.size(), "level", "levels") << ", from " << texture.file << '\n';
    }
    for (std::size_t i = 0; i < scene.materials.size(); ++i) {
        const auto& material = scene.materials[i];
        std::cout << "material " << i << ": " << material.name;
        if (material.texture) {
            std::cout << ", texture " << *material.texture;
        }
        for (const auto& map : material.maps) {
            std::cout << ", " << map.usage << " from material " << (map.material ? std::to_string(*map.material) : "-");
        }
        std::cout << '\n';
    }
    for (std::size_t i = 0; i < scene.skeletons.size(); ++i) {
        const auto& skeleton = scene.skeletons[i];
        std::cout << "skeleton " << i << ": " << skeleton.name << ", " << numbered(skeleton.bones.size(), "bone", "bones")
                  << '\n';
        if (args.size() > 1 && args[1] == "bones") {
            for (std::size_t bone = 0; bone < skeleton.bones.size(); ++bone) {
                const auto& b = skeleton.bones[bone];
                std::cout << "  " << bone << '\t' << (b.parent ? std::to_string(*b.parent) : "-") << '\t' << b.name
                          << "\tat " << b.transform.position[0] << ' ' << b.transform.position[1] << ' '
                          << b.transform.position[2] << '\n';
            }
        }
    }
    for (std::size_t i = 0; i < scene.meshes.size(); ++i) {
        const auto& mesh = scene.meshes[i];
        std::cout << "mesh " << i << ": " << mesh.name << ", " << numbered(mesh.positions.size(), "vertex", "vertices")
                  << ", " << numbered(mesh.indices.size() / 3, "triangle", "triangles") << " in "
                  << numbered(mesh.groups.size(), "group", "groups") << ", "
                  << numbered(mesh.materials.size(), "material", "materials") << ", "
                  << numbered(mesh.bones.size(), "bone", "bones");
        if (mesh.weights_per_vertex != 0) {
            std::cout << ", " << mesh.weights_per_vertex << " weights a vertex";
        }
        std::cout << '\n';
    }
    for (std::size_t i = 0; i < scene.models.size(); ++i) {
        const auto& model = scene.models[i];
        std::cout << "model " << i << ": " << model.name << ", skeleton "
                  << (model.skeleton ? std::to_string(*model.skeleton) : "-") << ", meshes";
        for (const auto mesh : model.meshes) {
            std::cout << ' ' << mesh;
        }
        std::cout << '\n';
    }
    for (std::size_t i = 0; i < scene.track_groups.size(); ++i) {
        const auto& group = scene.track_groups[i];
        std::cout << "track group " << i << ": " << group.name << ", "
                  << numbered(group.transform_tracks.size(), "track", "tracks") << '\n';
        if (args.size() > 1 && args[1] == "tracks") {
            for (const auto& track : group.transform_tracks) {
                std::cout << "  " << track.name << "\tposition " << curve_summary(track.position) << ", orientation "
                          << curve_summary(track.orientation) << ", scale " << curve_summary(track.scale_shear) << '\n';
            }
        }
    }
    for (std::size_t i = 0; i < scene.animations.size(); ++i) {
        const auto& animation = scene.animations[i];
        std::cout << "animation " << i << ": " << animation.duration << " s in steps of " << animation.time_step
                  << " s, track groups";
        for (const auto group : animation.track_groups) {
            std::cout << ' ' << group;
        }
        std::cout << '\n';
    }
    return 0;
}

int cmd_gr2tree(std::span<const std::string> args) {
    const auto bytes = read_file(args[0]);
    const auto file = Gr2File::parse(bytes);
    print_sections(file, bytes);

    Dump dump;
    if (args.size() > 1) {
        dump.depth_limit = number_argument(args[1], "the depth");
    }
    if (args.size() > 2) {
        dump.item_limit = number_argument(args[2], "the number of elements");
    }
    dump.object(Gr2Object::root(file), 0);
    return 0;
}

int cmd_gr2texture(std::span<const std::string> args) {
    if (args.size() != 3) {
        throw std::runtime_error("expected <file.gr2> <texture> <out.tga>");
    }
    const auto bytes = read_file(args[0]);
    const auto scene = Gr2Scene::read(Gr2File::parse(bytes));
    const auto index = number_argument(args[1], "the texture");
    if (index >= scene.textures.size()) {
        std::cerr << "the file has " << numbered(scene.textures.size(), "texture", "textures") << '\n';
        return 1;
    }
    const auto& texture = scene.textures[index];
    auto pixels = texture.rgba();
    for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) {
        std::swap(pixels[i], pixels[i + 2]);
    }
    write_tga(args[2], texture.width, texture.height, pixels);
    std::cout << texture.width << " x " << texture.height << (texture.has_alpha() ? " with alpha" : "") << ", from "
              << texture.file << '\n';
    return 0;
}

int cmd_gr2check(std::span<const std::string> args) {
    const auto files = granny_files(args[0]);
    const auto started = std::chrono::steady_clock::now();
    std::size_t failed = 0;
    std::size_t wrong_checksums = 0;
    std::size_t objects = 0;
    std::size_t decompressed = 0;
    std::size_t meshes = 0;
    std::size_t vertices = 0;
    std::size_t triangles = 0;
    std::size_t bones = 0;
    std::size_t tracks = 0;
    std::size_t textures = 0;
    std::size_t texture_pixels = 0;
    std::map<std::uint32_t, std::size_t> tags;
    for (const auto& path : files) {
        try {
            const auto bytes = read_file(path);
            const auto file = Gr2File::parse(bytes);
            if (Gr2File::checksum(bytes) != Gr2File::stored_checksum(bytes)) {
                ++wrong_checksums;
                std::cout << text_of(path) << ": the checksum does not hold\n";
            }
            objects += Walk(file).objects();
            const auto scene = Gr2Scene::read(file);
            meshes += scene.meshes.size();
            for (const auto& mesh : scene.meshes) {
                vertices += mesh.positions.size();
                triangles += mesh.indices.size() / 3;
            }
            for (const auto& skeleton : scene.skeletons) {
                bones += skeleton.bones.size();
            }
            for (const auto& group : scene.track_groups) {
                tracks += group.transform_tracks.size();
            }
            for (const auto& texture : scene.textures) {
                if (texture.has_pixels()) {
                    ++textures;
                    texture_pixels += texture.rgba().size() / 4;
                }
            }
            for (const auto& section : file.sections) {
                decompressed += section.data.size();
            }
            ++tags[file.tag];
        } catch (const std::exception& error) {
            ++failed;
            std::cout << text_of(path) << ": " << error.what() << '\n';
        }
    }
    const std::chrono::duration<double> taken = std::chrono::steady_clock::now() - started;
    std::cout << files.size() << " files, " << failed << " that cannot be read, " << wrong_checksums
              << " with a wrong checksum\n"
              << objects << " structures in " << decompressed << " bytes of data, read in " << taken.count() << " s\n"
              << meshes << " meshes with " << vertices << " vertices and " << triangles << " triangles, " << bones
              << " bones, " << tracks << " animation tracks\n"
              << textures << " textures decompressed to " << texture_pixels << " pixels\n";
    for (const auto& [tag, count] : tags) {
        std::printf("tag %08X: %zu files\n", tag, count);
    }
    return failed == 0 && wrong_checksums == 0 ? 0 : 1;
}
