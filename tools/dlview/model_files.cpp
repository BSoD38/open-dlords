#include "model_files.h"

#include "engine/formats/io.h"
#include "engine/formats/text.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace odl;

namespace {

std::string lower_stem(const fs::path& file) { return formats::lower(formats::text_of(file.stem())); }

} // namespace

ModelFiles::ModelFiles(const assets::Install& install, const assets::Tables& tables,
                       const assets::ModelLibrary& library)
    : tables_(&tables), library_(&library), files_(install.files_in("grn_model", ".gr2")) {}

std::size_t ModelFiles::find(std::string_view name) const {
    const auto found = std::ranges::find_if(files_, [&](const fs::path& file) {
        return formats::same_ignoring_case(formats::text_of(file.filename()), name) ||
               formats::same_ignoring_case(formats::text_of(file.stem()), name);
    });
    if (found == files_.end()) {
        throw std::runtime_error("grn_model has no file named " + std::string(name));
    }
    return static_cast<std::size_t>(found - files_.begin());
}

bool ModelFiles::is_made_of(const data::Model& entry, std::size_t index) const {
    return library_->file_of(entry.file) == files_[index];
}

model::Drawable ModelFiles::load(std::size_t index) const {
    auto drawable = library_->load(files_[index]);
    const auto leafy = [&](const data::Model& entry) { return entry.leaves && is_made_of(entry, index); };
    const auto& models = tables_->models.models;
    const auto& body_types = tables_->bodies.body_types;
    if (const auto model = std::ranges::find_if(models, leafy); model != models.end()) {
        library_->add_leaves(drawable, *model);
    } else if (const auto body_type = std::ranges::find_if(body_types, leafy, &data::BodyType::model);
               body_type != body_types.end()) {
        library_->add_leaves(drawable, body_type->model);
    }
    return drawable;
}

std::vector<std::size_t> ModelFiles::body_types_of(std::size_t index) const {
    std::vector<std::size_t> made;
    const auto& body_types = tables_->bodies.body_types;
    for (std::size_t body_type = 0; body_type < body_types.size(); ++body_type) {
        if (is_made_of(body_types[body_type].model, index)) {
            made.push_back(body_type);
        }
    }
    return made;
}

std::size_t ModelFiles::file_of_body(std::size_t body_type) const {
    const auto& body_types = tables_->bodies.body_types;
    const auto file =
        body_type < body_types.size() ? library_->file_of(body_types[body_type].model.file) : std::nullopt;
    const auto found = file ? std::ranges::find(files_, *file) : files_.end();
    if (found == files_.end()) {
        throw std::runtime_error("the game has no model for body type " + std::to_string(body_type));
    }
    return static_cast<std::size_t>(found - files_.begin());
}

ModelFiles::Animations ModelFiles::animations_of_body(std::size_t body_type, std::optional<std::uint8_t> style) const {
    Animations animations;
    animations.listed = true;
    for (const auto& animation : tables_->bodies.animations(tables_->bodies.body_type(body_type), style)) {
        if (const auto file = library_->file_of(animation.file)) {
            animations.entries.push_back({*file, animation.number});
        }
    }
    return animations;
}

ModelFiles::Animations ModelFiles::animations_of(std::size_t index) const {
    constexpr std::string_view base = "_basemodel";
    Animations animations;
    for (const auto& model : tables_->models.models) {
        if (model.animations.empty() || !is_made_of(model, index)) {
            continue;
        }
        animations.listed = true;
        for (const auto& animation : model.animations) {
            if (const auto file = library_->file_of(animation.file)) {
                animations.entries.push_back({*file, std::nullopt});
            }
        }
        return animations;
    }
    const auto stem = lower_stem(files_[index]);
    if (const auto end = stem.find(base); end != std::string::npos) {
        const auto start = stem.substr(0, end) + "_";
        for (const auto& file : files_) {
            const auto other = lower_stem(file);
            if (other.starts_with(start) && other.find(base) == std::string::npos) {
                animations.entries.push_back({file, std::nullopt});
            }
        }
    }
    return animations;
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
    if (!drawable.leaves.empty()) {
        out << "  " << drawable.leaves.size() << " leaves, each a camera-facing billboard\n";
    }
    if (drawable.meshes.empty()) {
        out << "  nothing to draw: a file of this kind holds an animation for another file's model\n";
    } else if (drawable.animation) {
        out << "  its own animation lasts " << drawable.animation->duration << " s\n";
    } else {
        out << "  no animation of its own that the game can play on its first model\n";
    }
    for (const auto& texture : drawable.textures) {
        using Source = model::Texture::Source;
        out << "  " << texture.name << ": ";
        if (texture.source == Source::Missing) {
            out << "no image, drawn without a texture\n";
            continue;
        }
        out << texture.image.width << " x " << texture.image.height
            << (texture.source == Source::File     ? ", from the model's file, "
                : texture.source == Source::Sprite ? ", from the sprites, "
                                                   : ", from the texture cache, ")
            << data::description_of(texture.traits);
        if (texture.alpha_is_undefined()) {
            out << " (no alpha in the image: what the game shows is not defined)";
        }
        out << '\n';
    }
    return out.str();
}
