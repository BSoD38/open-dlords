#include "engine/assets/overworld.h"

#include "engine/formats/io.h"

#include <cstddef>
#include <exception>
#include <stdexcept>
#include <string>
#include <vector>

namespace odl::assets {

formats::TerrainFiles overworld_files(const Install& install) {
    const auto folder = formats::TerrainFiles::find(install.directory());
    if (!folder) {
        throw std::runtime_error("no overworld in " + formats::text_of(install.directory()));
    }
    return formats::TerrainFiles(*folder);
}

std::optional<terrain::ScenerySource> scenery_source(const Install& install, const Tables& tables,
                                                     const ModelLibrary& models, const terrain::Rules& rules) {
    if (!tables.prop_kinds) {
        return std::nullopt;
    }
    using Read = std::optional<model::Drawable>;
    const auto reported = [&install](const std::string& what, const auto& read) -> Read {
        try {
            if (auto drawable = read()) {
                return drawable;
            }
            install.report(what + ": the game has no file for it");
        } catch (const std::exception& error) {
            install.report(what + ": " + error.what());
        }
        return std::nullopt;
    };

    terrain::ScenerySource source{*tables.prop_kinds, tables.models,
                                  [reported, &models](std::size_t number) {
                                      return reported("model " + std::to_string(number),
                                                      [&] { return models.load_model(number); });
                                  },
                                  tables.sprite_kinds.kinds,
                                  [&install, &tables, &models](std::size_t kind) -> std::optional<formats::Image> {
                                      const auto& file = tables.sprite_kinds.kind(kind).file;
                                      try {
                                          return models.sprite(file);
                                      } catch (const std::exception& error) {
                                          install.report("the sprite " + file + " of the ground cover: " +
                                                         error.what());
                                          return std::nullopt;
                                      }
                                  },
                                  rules, tables.prop_lights};
    source.animations = [&install, &models](std::size_t number, const model::Model& model) {
        try {
            return models.prop_animations(number, model);
        } catch (const std::exception& error) {
            install.report("the animations of model " + std::to_string(number) + ": " + error.what());
            return model::AnimationSet{};
        }
    };
    if (tables.monsters) {
        source.inhabitants = terrain::ScenerySource::Inhabitants{
            *tables.monsters,
            tables.bodies,
            tables.items,
            tables.item_models,
            [reported, &models](std::size_t body_type) {
                return reported("body type " + std::to_string(body_type), [&] { return models.load_body(body_type); });
            },
            [reported, &models](std::size_t number) {
                return reported("item model " + std::to_string(number),
                                [&] { return models.load_item_model(number); });
            },
            tables.attachments,
            [reported, &models](std::size_t number, std::size_t body_type) {
                return reported("item model " + std::to_string(number) + " on body type " + std::to_string(body_type),
                                [&] { return models.load_worn(number, body_type); });
            },
            tables.body_textures,
            [reported, &models](std::size_t body_type, const std::vector<data::TextureSwap>& swaps) {
                return reported("body type " + std::to_string(body_type) + " as a monster is dressed",
                                [&] { return models.load_dressed_body(body_type, swaps); });
            }};
        source.inhabitants->script_items = tables.script_items;
    }
    return source;
}

} // namespace odl::assets
