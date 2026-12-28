#include "engine/assets/model_library.h"

#include "engine/formats/al_texture.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/io.h"

#include <concepts>
#include <exception>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace fs = std::filesystem;

namespace odl::assets {

namespace {

const std::string model_folder = "grn_model";
const std::string texture_cache = "CacheTex/";
const std::string sprite_folder = "sprites/";

// Nothing for a file that the game lacks or that is no such image.
template <std::invocable<std::vector<std::byte>> Read>
std::optional<formats::Image> image_in(const Install& install, const std::string& path, Read read) {
    const auto file = install.find(path);
    if (!file) {
        return std::nullopt;
    }
    try {
        return read(formats::read_file(*file));
    } catch (const formats::FormatError&) {
        return std::nullopt;
    }
}

} // namespace

ModelLibrary::ModelLibrary(const Install& install, const Tables& tables) : install_(&install), tables_(&tables) {
    if (!install.find(model_folder)) {
        throw std::runtime_error("no " + model_folder + " folder in " + formats::text_of(install.directory()));
    }
}

std::optional<fs::path> ModelLibrary::file_of(std::string_view name) const {
    return install_->find(model_folder + "/" + data::ModelTable::opened_file(name));
}

model::Drawable ModelLibrary::load(const fs::path& file) const {
    const auto scene = formats::Gr2Scene::parse(formats::read_file(file));
    return model::Drawable::build(scene, tables_->texture_rules, [this](std::string_view name) {
        return image_in(*install_, texture_cache + std::string(name), formats::read_image);
    });
}

std::optional<model::Animation> ModelLibrary::animation(const fs::path& file, const model::Model& model) const {
    return model::Animation::bind(formats::Gr2Scene::parse(formats::read_file(file)), 0, model);
}

std::optional<model::Drawable> ModelLibrary::load_model(std::size_t number) const {
    return number < tables_->models.models.size() ? load_model(tables_->models.models[number]) : std::nullopt;
}

std::optional<model::Drawable> ModelLibrary::load_model(const data::Model& entry) const {
    const auto file = file_of(entry.file);
    if (!file) {
        return std::nullopt;
    }
    auto drawable = load(*file);
    add_leaves(drawable, entry);
    model::bind_starting_animation(drawable, entry, scenes());
    return drawable;
}

std::optional<model::Drawable> ModelLibrary::load_item_model(std::size_t number) const {
    const auto* entry = tables_->item_models.find(number);
    const auto file = entry != nullptr ? file_of(entry->file) : std::nullopt;
    return file ? std::optional(load(*file)) : std::nullopt;
}

std::optional<model::Drawable> ModelLibrary::load_body(std::size_t body) const {
    const auto& entry = tables_->bodies.body(body);
    const auto file = file_of(entry.model.file);
    if (!file) {
        return std::nullopt;
    }
    auto drawable = load(*file);
    add_leaves(drawable, entry.model);
    bind_standing_animation(drawable, entry);
    return drawable;
}

std::optional<model::Drawable> ModelLibrary::load_dressed_body(std::size_t body,
                                                               std::span<const data::TextureSwap> swaps) const {
    auto drawable = load_body(body);
    if (drawable && !swaps.empty()) {
        drawable->swap_textures(swaps, substitutes());
    }
    return drawable;
}

std::size_t ModelLibrary::dress_member(model::Drawable& body, std::span<const data::TextureSwap> swaps) const {
    return body.swap_textures(swaps, substitutes(), model::Drawable::SubstituteGives::Colours);
}

model::Drawable::SwapSource ModelLibrary::substitutes() const {
    // The table's folders end in a slash.
    return [this](const data::TextureSwap& swap) {
        return image_in(*install_, swap.folder + swap.substitute + ".bmp", formats::read_bmp);
    };
}

std::optional<model::Drawable> ModelLibrary::load_worn(std::size_t item_model, std::size_t body) const {
    auto drawable = load_item_model(item_model);
    if (drawable) {
        bind_standing_animation(*drawable, tables_->bodies.body(body));
    }
    return drawable;
}

ModelLibrary::SkyModels ModelLibrary::load_sky_models() const {
    SkyModels sky;
    std::map<std::string, std::optional<std::size_t>> read;
    for (const auto& name : tables_->sky_models.files) {
        const auto [place, is_new] = read.try_emplace(name);
        if (is_new) {
            try {
                const auto file = file_of(name);
                if (!file) {
                    throw std::runtime_error("the install has none");
                }
                sky.models.push_back(load(*file));
                place->second = sky.models.size() - 1;
            } catch (const std::exception& error) {
                install_->report("no " + name + " in the sky, " + error.what());
            }
        }
        sky.of_file.push_back(place->second);
    }
    return sky;
}

void ModelLibrary::bind_standing_animation(model::Drawable& drawable, const data::Body& body) const {
    if (drawable.models.empty()) {
        return;
    }
    for (const auto& listed : tables_->bodies.animations(body, body.style)) {
        const auto standing = listed.number == 0 ? file_of(listed.file) : std::nullopt;
        if (!standing) {
            continue;
        }
        if (auto played = animation(*standing, drawable.models.front())) {
            drawable.animation = std::move(played);
        }
        break;
    }
}

model::AnimationSet::SceneSource ModelLibrary::scenes() const {
    return [this](std::string_view name) -> std::optional<formats::Gr2Scene> {
        const auto file = file_of(name);
        return file ? std::optional(formats::Gr2Scene::parse(formats::read_file(*file))) : std::nullopt;
    };
}

model::AnimationSet ModelLibrary::prop_animations(std::size_t number, const model::Model& model) const {
    return animations(tables_->models.model(number), model);
}

model::AnimationSet ModelLibrary::animations(const data::Model& entry, const model::Model& model) const {
    return model::AnimationSet::of(entry, model, scenes());
}

model::AnimationSet ModelLibrary::body_animations(std::size_t body, std::optional<std::uint8_t> style,
                                                  const model::Model& model,
                                                  const std::set<std::uint8_t>& numbers) const {
    data::Model entry;
    entry.animations = tables_->bodies.animations(tables_->bodies.body(body), style);
    if (!numbers.empty()) {
        std::erase_if(entry.animations,
                      [&](const data::Model::Animation& listed) { return !numbers.contains(listed.number); });
    }
    return model::AnimationSet::of(entry, model, scenes());
}

formats::Image ModelLibrary::sprite(std::string_view name) const {
    return formats::AlTexture::parse(install_->read(sprite_folder + std::string(name))).frame_as_image(0);
}

void ModelLibrary::add_leaves(model::Drawable& drawable, const data::Model& entry) const {
    const auto image = [this](std::string_view name) -> std::optional<formats::Image> {
        try {
            return sprite(name);
        } catch (const std::exception& error) {
            install_->report("the sprite " + std::string(name) + " of a model's leaves: " + error.what());
            return std::nullopt;
        }
    };
    drawable.add_leaves_of(entry, tables_->sprite_kinds, image);
}

} // namespace odl::assets
