#include "model_library.h"

#include "engine/formats/al_texture.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/io.h"
#include "engine/formats/image.h"
#include "engine/importer/import.h"

#include <algorithm>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace odl;

namespace {

constexpr std::string_view model_dir = "grn_model";
constexpr std::string_view cache_dir = "CacheTex";
constexpr std::string_view sprite_dir = "sprites";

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
    add(TextureTraits::AlphaTested, "masked");
    add(TextureTraits::AlphaBlended, "blended");
    add(TextureTraits::DoubleSided, "two-sided");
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
    table_ = data::ModelTable::parse(formats::read_file(import_dir / data::ModelTable::file_name));
    bodies_ = data::BodyTable::parse(formats::read_file(import_dir / data::BodyTable::file_name));
    items_ = data::ItemTable::parse(formats::read_file(import_dir / data::ItemTable::file_name));
    item_models_ = data::ItemModelTable::parse(formats::read_file(import_dir / data::ItemModelTable::file_name));
    attachments_ = data::AttachmentTable::parse(formats::read_file(import_dir / data::AttachmentTable::file_name));
    body_textures_ = data::BodyTextureTable::parse(formats::read_file(import_dir / data::BodyTextureTable::file_name));
    game_dir_ = game_dir;
    prop_lights_ = data::PropLightTable::parse(formats::read_file(import_dir / data::PropLightTable::file_name));
    sprites_ = data::SpriteKindTable::parse(formats::read_file(import_dir / data::SpriteKindTable::file_name));
    sky_models_ = data::SkyModelTable::parse(formats::read_file(import_dir / data::SkyModelTable::file_name));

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
    for (std::size_t index = 0; index < files_.size(); ++index) {
        places_.emplace(lower(files_[index].filename().string()), index);
    }
    cache_dir_ = formats::find_file_ignoring_case(game_dir, cache_dir).value_or(game_dir / cache_dir);
    sprite_dir_ = formats::find_file_ignoring_case(game_dir, sprite_dir).value_or(game_dir / sprite_dir);
}

std::size_t ModelLibrary::find(std::string_view name) const {
    const auto wanted = lower(std::string(name));
    const auto found = std::find_if(files_.begin(), files_.end(), [&](const fs::path& file) {
        return lower(file.filename().string()) == wanted || lower(file.stem().string()) == wanted;
    });
    if (found == files_.end()) {
        throw std::runtime_error("grn_model has no file named " + std::string(name));
    }
    return static_cast<std::size_t>(found - files_.begin());
}

model::Drawable ModelLibrary::load(const fs::path& file) const {
    const auto scene = formats::Gr2Scene::parse(formats::read_file(file));
    return model::Drawable::build(scene, rules_, [this](std::string_view name) -> std::optional<formats::Image> {
        const auto image = fs::is_directory(cache_dir_) ? formats::find_file_ignoring_case(cache_dir_, name)
                                                        : std::nullopt;
        if (!image) {
            return std::nullopt;
        }
        try {
            return formats::read_image(formats::read_file(*image));
        } catch (const formats::FormatError&) {
            return std::nullopt;
        }
    });
}

std::optional<model::Drawable> ModelLibrary::load_model(std::size_t number) const {
    const auto file = file_of_model(number);
    if (!file) {
        return std::nullopt;
    }
    auto drawable = load(files_[*file]);
    const auto& entry = table_.models[number];
    add_leaves(drawable, entry);
    model::bind_starting_animation(drawable, entry, scenes());
    return drawable;
}

model::AnimationSet::SceneSource ModelLibrary::scenes() const {
    return [this](std::string_view name) -> std::optional<formats::Gr2Scene> {
        const auto file = opened(name);
        return file ? std::optional(formats::Gr2Scene::parse(formats::read_file(files_[*file]))) : std::nullopt;
    };
}

model::AnimationSet ModelLibrary::prop_animations(std::size_t number, const model::Model& model) const {
    return model::AnimationSet::of(table_.model(number), model, scenes());
}

std::optional<model::Drawable> ModelLibrary::load_item_model(std::size_t number) const {
    const auto* entry = item_models_.find(number);
    const auto file = entry != nullptr ? opened(entry->file) : std::nullopt;
    return file ? std::optional(load(files_[*file])) : std::nullopt;
}

std::optional<model::Drawable> ModelLibrary::load_body(std::size_t body) const {
    const auto& entry = bodies_.body(body);
    const auto file = entry.model.file.empty() ? std::nullopt : opened(entry.model.file);
    if (!file) {
        return std::nullopt;
    }
    auto drawable = load(files_[*file]);
    add_leaves(drawable, entry.model);
    bind_standing_animation(drawable, entry);
    return drawable;
}

std::optional<model::Drawable> ModelLibrary::load_dressed_body(std::size_t body,
                                                               std::span<const data::TextureSwap> swaps) const {
    auto drawable = load_body(body);
    if (!drawable || swaps.empty()) {
        return drawable;
    }
    drawable->swap_textures(swaps, [this](const data::TextureSwap& swap) -> std::optional<formats::Image> {
        // The table's folders end in a slash, and the game's files are found whatever their case.
        auto folder = std::optional(game_dir_);
        for (std::size_t start = 0; folder && start < swap.folder.size();) {
            const auto end = std::min(swap.folder.find('/', start), swap.folder.size());
            folder = formats::find_file_ignoring_case(*folder, swap.folder.substr(start, end - start));
            start = end + 1;
        }
        const auto file = folder && fs::is_directory(*folder)
                              ? formats::find_file_ignoring_case(*folder, swap.substitute + ".bmp")
                              : std::nullopt;
        if (!file) {
            return std::nullopt;
        }
        try {
            return formats::read_bmp(formats::read_file(*file));
        } catch (const formats::FormatError&) {
            return std::nullopt;
        }
    });
    return drawable;
}

void ModelLibrary::bind_standing_animation(model::Drawable& drawable, const data::Body& body) const {
    if (drawable.models.empty()) {
        return;
    }
    for (const auto& animation : bodies_.animations(body, body.style)) {
        const auto standing = animation.number == 0 ? opened(animation.file) : std::nullopt;
        if (!standing) {
            continue;
        }
        if (auto played = this->animation(files_[*standing], drawable.models.front())) {
            drawable.animation = std::move(played);
        }
        break;
    }
}

std::optional<model::Drawable> ModelLibrary::load_worn(std::size_t item_model, std::size_t body) const {
    auto drawable = load_item_model(item_model);
    if (drawable) {
        bind_standing_animation(*drawable, bodies_.body(body));
    }
    return drawable;
}

formats::Image ModelLibrary::sprite(std::string_view name) const {
    const auto file =
        fs::is_directory(sprite_dir_) ? formats::find_file_ignoring_case(sprite_dir_, name) : std::nullopt;
    if (!file) {
        throw std::runtime_error("the game has no such file");
    }
    return formats::AlTexture::parse(formats::read_file(*file)).frame_as_image(0);
}

void ModelLibrary::add_leaves(model::Drawable& drawable, const data::Model& entry) const {
    drawable.add_leaves_of(entry, sprites_, [this](std::string_view name) -> std::optional<formats::Image> {
        try {
            return sprite(name);
        } catch (const std::exception& error) {
            std::cerr << "dlview: the sprite " << name << " of a model's leaves: " << error.what() << '\n';
            return std::nullopt;
        }
    });
}

const data::Model* ModelLibrary::leafy_model_of(std::size_t index) const {
    const auto leafy = [&](const data::Model& entry) {
        return entry.leaves && !entry.file.empty() && opened(entry.file) == index;
    };
    const auto found = std::find_if(table_.models.begin(), table_.models.end(), leafy);
    if (found != table_.models.end()) {
        return &*found;
    }
    for (const auto& body : bodies_.bodies) {
        if (leafy(body.model)) {
            return &body.model;
        }
    }
    return nullptr;
}

std::optional<std::size_t> ModelLibrary::opened(std::string_view name) const {
    const auto found = places_.find(lower(data::ModelTable::opened_file(name)));
    return found == places_.end() ? std::nullopt : std::optional(found->second);
}

std::optional<model::Drawable> ModelLibrary::load_sky_model(std::string_view file) const {
    const auto index = opened(file);
    return index ? std::optional(load(files_[*index])) : std::nullopt;
}

std::optional<std::size_t> ModelLibrary::file_of_model(std::size_t number) const {
    if (number >= table_.models.size() || table_.models[number].file.empty()) {
        return std::nullopt;
    }
    return opened(table_.models[number].file);
}

std::vector<std::size_t> ModelLibrary::bodies_of(std::size_t index) const {
    std::vector<std::size_t> bodies;
    for (std::size_t body = 0; body < bodies_.bodies.size(); ++body) {
        const auto& file = bodies_.bodies[body].model.file;
        if (!file.empty() && opened(file) == index) {
            bodies.push_back(body);
        }
    }
    return bodies;
}

std::size_t ModelLibrary::file_of_body(std::size_t body) const {
    const auto& file = body < bodies_.bodies.size() ? bodies_.bodies[body].model.file : std::string();
    const auto index = file.empty() ? std::nullopt : opened(file);
    if (!index) {
        throw std::runtime_error("the game has no model for body " + std::to_string(body));
    }
    return *index;
}

ModelLibrary::Animations ModelLibrary::animations_of_body(std::size_t body, std::optional<std::uint8_t> style) const {
    Animations animations;
    animations.listed = true;
    for (const auto& animation : bodies_.animations(bodies_.body(body), style)) {
        if (const auto index = opened(animation.file)) {
            animations.entries.push_back({files_[*index], animation.number});
        }
    }
    return animations;
}

ModelLibrary::Animations ModelLibrary::animations_of(std::size_t index) const {
    constexpr std::string_view base = "_basemodel";
    Animations animations;
    const auto name = lower(files_.at(index).filename().string());
    for (const auto& model : table_.models) {
        if (model.animations.empty() || lower(data::ModelTable::opened_file(model.file)) != name) {
            continue;
        }
        animations.listed = true;
        for (const auto& animation : model.animations) {
            if (const auto file = opened(animation.file)) {
                animations.entries.push_back({files_[*file], std::nullopt});
            }
        }
        return animations;
    }
    const auto stem = lower(files_[index].stem().string());
    if (const auto end = stem.find(base); end != std::string::npos) {
        const auto start = stem.substr(0, end) + "_";
        for (const auto& file : files_) {
            const auto other = lower(file.stem().string());
            if (other.starts_with(start) && other.find(base) == std::string::npos) {
                animations.entries.push_back({file, std::nullopt});
            }
        }
    }
    return animations;
}

std::optional<model::Animation> ModelLibrary::animation(const fs::path& file, const model::Model& model) const {
    return model::Animation::bind(formats::Gr2Scene::parse(formats::read_file(file)), 0, model);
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
            << traits_text(texture.traits);
        if (texture.alpha_is_undefined()) {
            out << " (no alpha in the image: what the game shows is not defined)";
        }
        out << '\n';
    }
    return out.str();
}
