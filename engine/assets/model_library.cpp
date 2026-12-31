#include "engine/assets/model_library.h"

#include "engine/assets/frequent_models.h"
#include "engine/formats/al_texture.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"

#include <algorithm>
#include <atomic>
#include <concepts>
#include <exception>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace fs = std::filesystem;

namespace odl::assets {

namespace {

const std::string model_folder = "grn_model";
const std::string texture_cache = "CacheTex/";
const std::string sprite_folder = "sprites/";
// A model in this many levels or blocks of the overworld stays in memory.
constexpr std::size_t frequent = 5;

// Empty when the game lacks the file or it is not a valid image.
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

// Reads each of `files` on all cores. A file that cannot be read is left out.
template <typename Contents, std::invocable<const fs::path&> Read>
std::map<fs::path, Contents> read_all(const std::set<fs::path>& files, Read read) {
    std::vector<std::pair<const fs::path*, std::optional<Contents>>> contents;
    for (const auto& file : files) {
        contents.emplace_back(&file, std::nullopt);
    }
    std::atomic<std::size_t> next = 0;
    {
        std::vector<std::jthread> workers(std::max(std::thread::hardware_concurrency(), 1U));
        for (auto& worker : workers) {
            worker = std::jthread([&] {
                for (auto i = next++; i < contents.size(); i = next++) {
                    try {
                        contents[i].second = read(*contents[i].first);
                    } catch (const std::exception&) {
                        // Reported when something asks for the file.
                    }
                }
            });
        }
    }
    std::map<fs::path, Contents> all;
    for (auto& [file, read_contents] : contents) {
        if (read_contents) {
            all.emplace(*file, std::move(*read_contents));
        }
    }
    return all;
}

// Returns the contents of `file` in `kept`, and reads them into it the first time.
template <typename Contents, std::invocable Read>
Contents kept_or_read(std::map<fs::path, Contents>& kept, std::mutex& mutex, const fs::path& file, Read read) {
    {
        const std::scoped_lock lock(mutex);
        if (const auto found = kept.find(file); found != kept.end()) {
            return found->second;
        }
    }
    auto contents = read();
    const std::scoped_lock lock(mutex);
    return kept.emplace(file, std::move(contents)).first->second;
}

} // namespace

ModelLibrary::ModelLibrary(const Install& install, const Tables& tables)
    : install_(&install), tables_(&tables), effect_textures_(install, tables.effects) {
    if (!install.find(model_folder)) {
        throw std::runtime_error("no " + model_folder + " folder in " + formats::text_of(install.directory()));
    }
}

std::optional<fs::path> ModelLibrary::file_of(std::string_view name) const {
    return install_->find(model_folder + "/" + data::ModelTable::opened_file(name));
}

void ModelLibrary::load_resident() {
    std::set<fs::path> models;
    std::set<fs::path> animations;
    const auto add = [&](std::set<fs::path>& files, std::string_view name) {
        if (auto file = file_of(name)) {
            files.insert(std::move(*file));
        }
    };
    const auto add_all = [&](std::span<const data::Model::Animation> listed) {
        for (const auto& animation : listed) {
            add(animations, animation.file);
        }
    };
    const auto add_model = [&](const data::Model& entry) {
        add(models, entry.file);
        add_all(entry.animations);
    };
    for (const auto& player_body : tables_->body_textures.player_bodies) {
        const auto& body_type = tables_->bodies.body_type(static_cast<std::size_t>(player_body.body_type));
        add(models, body_type.model.file);
        for (std::uint8_t style = 0; style < data::BodyTable::style_count; ++style) {
            add_all(tables_->bodies.animations(body_type, style));
        }
    }
    const auto [props, body_types] = frequent_models(*install_, *tables_, frequent);
    for (const auto prop : props) {
        add_model(tables_->models.model(prop));
    }
    for (const auto number : body_types) {
        const auto& body_type = tables_->bodies.body_type(number);
        add(models, body_type.model.file);
        add_all(tables_->bodies.animations(body_type, body_type.style));
    }
    std::ranges::for_each(tables_->effects.models, add_model);
    resident_models_ = read_all<model::Drawable>(models, [this](const fs::path& file) { return read(file); });
    resident_animations_ =
        read_all<formats::Gr2Scene>(animations, [this](const fs::path& file) { return scene(file); });
    effect_textures_.load_resident();
}

void ModelLibrary::keep_all_files() {
    kept_ = std::make_unique<Kept>();
}

bool ModelLibrary::is_resident(const fs::path& file) const {
    return resident_models_.contains(file) || resident_animations_.contains(file);
}

formats::Gr2Scene ModelLibrary::scene(const fs::path& file) const {
    if (const auto resident = resident_animations_.find(file); resident != resident_animations_.end()) {
        return resident->second;
    }
    const auto parse = [&] { return formats::Gr2Scene::parse(formats::read_file(file)); };
    return kept_ ? kept_or_read(kept_->scenes, kept_->mutex, file, parse) : parse();
}

model::Drawable ModelLibrary::read(const fs::path& file) const {
    return model::Drawable::build(scene(file), tables_->texture_rules, [this](std::string_view name) {
        return image_in(*install_, texture_cache + std::string(name), formats::read_image);
    });
}

model::Drawable ModelLibrary::load(const fs::path& file) const {
    if (const auto resident = resident_models_.find(file); resident != resident_models_.end()) {
        return resident->second;
    }
    return kept_ ? kept_or_read(kept_->models, kept_->mutex, file, [&] { return read(file); }) : read(file);
}

std::optional<model::Animation> ModelLibrary::animation(const fs::path& file, const model::Model& model) const {
    return model::Animation::bind(scene(file), 0, model);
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

std::optional<model::Drawable> ModelLibrary::load_body(std::size_t body_type) const {
    const auto& entry = tables_->bodies.body_type(body_type);
    const auto file = file_of(entry.model.file);
    if (!file) {
        return std::nullopt;
    }
    auto drawable = load(*file);
    add_leaves(drawable, entry.model);
    bind_standing_animation(drawable, entry);
    return drawable;
}

std::optional<model::Drawable> ModelLibrary::load_dressed_body(std::size_t body_type,
                                                               std::span<const data::TextureSwap> swaps) const {
    auto drawable = load_body(body_type);
    if (drawable && !swaps.empty()) {
        drawable->swap_textures(swaps, substitutes());
    }
    return drawable;
}

std::size_t ModelLibrary::dress_player(model::Drawable& body, std::span<const data::TextureSwap> swaps) const {
    return body.swap_textures(swaps, substitutes(), model::Drawable::SubstituteGives::Colours);
}

model::Drawable::SwapSource ModelLibrary::substitutes() const {
    // The table's folders end in a slash.
    return [this](const data::TextureSwap& swap) {
        return image_in(*install_, swap.folder + swap.substitute + ".bmp", formats::read_bmp);
    };
}

std::optional<model::Drawable> ModelLibrary::load_worn(std::size_t item_model, std::size_t body_type) const {
    auto drawable = load_item_model(item_model);
    if (drawable) {
        bind_standing_animation(*drawable, tables_->bodies.body_type(body_type));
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

void ModelLibrary::bind_standing_animation(model::Drawable& drawable, const data::BodyType& body_type) const {
    if (drawable.models.empty()) {
        return;
    }
    for (const auto& listed : tables_->bodies.animations(body_type, body_type.style)) {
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
        return file ? std::optional(scene(*file)) : std::nullopt;
    };
}

model::AnimationSet ModelLibrary::prop_animations(std::size_t number, const model::Model& model) const {
    return animations(tables_->models.model(number), model);
}

model::AnimationSet ModelLibrary::animations(const data::Model& entry, const model::Model& model) const {
    return model::AnimationSet::of(entry, model, scenes());
}

model::AnimationSet ModelLibrary::body_animations(std::size_t body_type, std::optional<std::uint8_t> style,
                                                  const model::Model& model,
                                                  const std::set<std::uint8_t>& numbers) const {
    data::Model entry;
    entry.animations = tables_->bodies.animations(tables_->bodies.body_type(body_type), style);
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
