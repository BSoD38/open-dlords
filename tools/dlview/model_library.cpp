#include "model_library.h"

#include "odl/formats/byte_reader.h"
#include "odl/formats/gr2_scene.h"
#include "odl/formats/io.h"
#include "odl/formats/picture.h"
#include "odl/importer/import.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace odl;

namespace {

constexpr std::string_view model_dir = "grn_model";
constexpr std::string_view cache_dir = "CacheTex";

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return text;
}

std::string traits_text(const data::TextureTraits& traits) {
    using data::TextureTraits;
    std::string text;
    const auto add = [&](TextureTraits::Flag flag, const char* word) {
        if (traits.has(flag)) {
            text += text.empty() ? "" : " ";
            text += word;
        }
    };
    add(TextureTraits::Masked, "masked");
    add(TextureTraits::Blended, "blended");
    add(TextureTraits::TwoSided, "two-sided");
    add(TextureTraits::Unlit, "unlit");
    add(TextureTraits::Sorted, "sorted");
    add(TextureTraits::Foliage, "foliage");
    if (traits.scroll_u != 0 || traits.scroll_v != 0) {
        text += (text.empty() ? "" : " ") + std::string("scroll ") + std::to_string(traits.scroll_u) + " " +
                std::to_string(traits.scroll_v);
    }
    return text.empty() ? "plain" : text;
}

} // namespace

ModelLibrary::ModelLibrary(const fs::path& game_dir, const fs::path& import_dir) {
    if (!fs::is_directory(game_dir)) {
        throw std::runtime_error("no folder of a game at " + game_dir.string());
    }
    if (importer::import_needed(game_dir, import_dir)) {
        fs::create_directories(import_dir);
        importer::import_game(game_dir, import_dir);
    }
    rules_ = data::TextureRules::parse(formats::read_file(import_dir / data::TextureRules::file_name));

    const auto models = formats::find_file_ignoring_case(game_dir, model_dir);
    if (!models) {
        throw std::runtime_error("no " + std::string(model_dir) + " folder in " + game_dir.string());
    }
    for (const auto& entry : fs::directory_iterator(*models)) {
        if (entry.is_regular_file() && lower(entry.path().extension().string()) == ".gr2") {
            files_.push_back(entry.path());
        }
    }
    std::sort(files_.begin(), files_.end(), [](const fs::path& a, const fs::path& b) {
        return lower(a.filename().string()) < lower(b.filename().string());
    });
    cache_dir_ = formats::find_file_ignoring_case(game_dir, cache_dir).value_or(game_dir / cache_dir);
}

std::size_t ModelLibrary::find(std::string_view name) const {
    const auto wanted = lower(std::string(name));
    const auto found = std::find_if(files_.begin(), files_.end(), [&](const fs::path& file) {
        return lower(file.filename().string()) == wanted || lower(file.stem().string()) == wanted;
    });
    if (found == files_.end()) {
        throw std::runtime_error("no model named " + std::string(name));
    }
    return static_cast<std::size_t>(found - files_.begin());
}

model::Drawable ModelLibrary::load(const fs::path& file) const {
    const auto scene = formats::Gr2Scene::parse(formats::read_file(file));
    return model::Drawable::build(scene, rules_, [this](std::string_view name) -> std::optional<formats::Picture> {
        const auto picture = fs::is_directory(cache_dir_) ? formats::find_file_ignoring_case(cache_dir_, name) : std::nullopt;
        if (!picture) {
            return std::nullopt;
        }
        try {
            return formats::read_picture(formats::read_file(*picture));
        } catch (const formats::FormatError&) {
            return std::nullopt;
        }
    });
}

std::string describe(const model::Drawable& drawable) {
    std::size_t triangles = 0;
    std::size_t vertices = 0;
    for (const auto& mesh : drawable.meshes) {
        triangles += mesh.indices.size() / 3;
        vertices += mesh.vertices.size();
    }
    std::ostringstream out;
    out << drawable.meshes.size() << " meshes, " << vertices << " vertices, " << triangles << " triangles, "
        << drawable.textures.size() << " textures\n";
    for (const auto& texture : drawable.textures) {
        using Source = model::Texture::Source;
        out << "  " << texture.name << ": ";
        if (texture.source == Source::Missing) {
            out << "no picture, drawn without a texture\n";
            continue;
        }
        out << texture.picture.width << " x " << texture.picture.height
            << (texture.source == Source::File ? ", from the model's file, " : ", from the texture cache, ")
            << traits_text(texture.traits);
        if (texture.alpha_is_undefined()) {
            out << " (no alpha in the picture: what the game shows is not defined)";
        }
        out << '\n';
    }
    return out.str();
}
