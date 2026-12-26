#include "engine/importer/import.h"

#include "engine/data/body_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/segment_table.h"
#include "engine/data/effect_table.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"
#include "engine/importer/attachment_extraction.h"
#include "engine/importer/body_extraction.h"
#include "engine/importer/body_texture_extraction.h"
#include "engine/importer/item_decoding.h"
#include "engine/importer/item_extraction.h"
#include "engine/importer/model_extraction.h"
#include "engine/importer/pe_image.h"
#include "engine/importer/prop_light_extraction.h"
#include "engine/importer/segment_extraction.h"
#include "engine/importer/effect_extraction.h"
#include "engine/importer/sky_model_extraction.h"
#include "engine/importer/sprite_extraction.h"
#include "engine/importer/texture_extraction.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <utility>

namespace fs = std::filesystem;

namespace odl::importer {

using formats::FormatError;

fs::path find_game_executable(const fs::path& game_dir) {
    for (const auto& entry : fs::directory_iterator(game_dir)) {
        auto name = entry.path().filename().string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (entry.is_regular_file() && (name == "dlords.exe" || name == "dlsteamedition.exe")) {
            return entry.path();
        }
    }
    throw FormatError("import: no game executable in " + game_dir.string());
}

void import_game(const fs::path& game_dir, const fs::path& output_dir) {
    auto executable = formats::read_file(find_game_executable(game_dir));
    const auto source = data::SourceId::of(executable);
    const auto image = PeImage::parse(std::move(executable));
    auto items = decode_item_table(extract_item_table(image));
    items.source = source;
    auto segments = extract_segment_table(image);
    segments.source = source;
    auto sprites = extract_sprite_kinds(image);
    sprites.source = source;
    auto models = extract_models(image);
    models.source = source;
    auto item_models = extract_item_models(image);
    item_models.source = source;
    if (std::any_of(items.items.begin(), items.items.end(), [&](const data::ItemRecord& item) {
            return item.world_model != 0 && item_models.find(item.world_model) == nullptr;
        })) {
        throw FormatError("import: an item is drawn as a model that the game does not have");
    }
    auto textures = extract_texture_rules(image);
    textures.source = source;
    auto bodies = extract_bodies(image);
    bodies.source = source;
    auto prop_lights = extract_prop_lights(image);
    prop_lights.source = source;
    auto attachments = extract_attachments(image, bodies.bodies.size());
    attachments.source = source;
    const auto is_an_item = [&](std::uint16_t item) { return item <= items.count(); };
    const auto has_known_hair = [&](const data::AttachmentTable::BodyRules& rules) {
        return std::all_of(rules.hair.begin(), rules.hair.end(), is_an_item);
    };
    if (!has_known_hair(attachments.other_bodies) ||
        !std::all_of(attachments.bodies.begin(), attachments.bodies.end(), has_known_hair)) {
        throw FormatError("import: a body has hair that the game does not have");
    }
    auto body_textures = extract_body_textures(image, bodies.bodies.size());
    body_textures.source = source;
    auto sky_models = extract_sky_models(image);
    sky_models.source = source;
    auto effects = extract_effects(image);
    effects.source = source;
    const auto is_a_kind = [&](std::optional<std::uint16_t> kind) { return !kind || *kind < sprites.kinds.size(); };
    const auto has_known_leaves = [&](const data::Model& model) {
        return is_a_kind(model.leaves) && is_a_kind(model.second_leaves);
    };
    if (!std::all_of(models.models.begin(), models.models.end(), has_known_leaves) ||
        !std::all_of(bodies.bodies.begin(), bodies.bodies.end(),
                     [&](const data::Body& body) { return has_known_leaves(body.model); })) {
        throw FormatError("import: a model has leaves of a sprite kind that the game does not have");
    }

    fs::create_directories(output_dir);
    formats::write_file(output_dir / data::ItemTable::file_name, items.serialize());
    formats::write_file(output_dir / data::SegmentTable::file_name, segments.serialize());
    formats::write_file(output_dir / data::SpriteKindTable::file_name, sprites.serialize());
    formats::write_file(output_dir / data::ModelTable::file_name, models.serialize());
    formats::write_file(output_dir / data::ItemModelTable::file_name, item_models.serialize());
    formats::write_file(output_dir / data::TextureRules::file_name, textures.serialize());
    formats::write_file(output_dir / data::BodyTable::file_name, bodies.serialize());
    formats::write_file(output_dir / data::PropLightTable::file_name, prop_lights.serialize());
    formats::write_file(output_dir / data::AttachmentTable::file_name, attachments.serialize());
    formats::write_file(output_dir / data::BodyTextureTable::file_name, body_textures.serialize());
    formats::write_file(output_dir / data::SkyModelTable::file_name, sky_models.serialize());
    formats::write_file(output_dir / data::EffectTable::file_name, effects.serialize());
}

bool import_needed(const fs::path& game_dir, const fs::path& output_dir) {
    const auto items_path = output_dir / data::ItemTable::file_name;
    const auto segments_path = output_dir / data::SegmentTable::file_name;
    const auto sprites_path = output_dir / data::SpriteKindTable::file_name;
    const auto models_path = output_dir / data::ModelTable::file_name;
    const auto item_models_path = output_dir / data::ItemModelTable::file_name;
    const auto textures_path = output_dir / data::TextureRules::file_name;
    const auto bodies_path = output_dir / data::BodyTable::file_name;
    const auto prop_lights_path = output_dir / data::PropLightTable::file_name;
    const auto attachments_path = output_dir / data::AttachmentTable::file_name;
    const auto body_textures_path = output_dir / data::BodyTextureTable::file_name;
    const auto sky_models_path = output_dir / data::SkyModelTable::file_name;
    const auto effects_path = output_dir / data::EffectTable::file_name;
    if (!fs::exists(items_path) || !fs::exists(segments_path) || !fs::exists(sprites_path) ||
        !fs::exists(models_path) || !fs::exists(item_models_path) || !fs::exists(textures_path) ||
        !fs::exists(bodies_path) || !fs::exists(prop_lights_path) || !fs::exists(attachments_path) ||
        !fs::exists(body_textures_path) || !fs::exists(sky_models_path) || !fs::exists(effects_path)) {
        return true;
    }
    const auto source = data::SourceId::of(formats::read_file(find_game_executable(game_dir)));
    try {
        return data::ItemTable::parse(formats::read_file(items_path)).source != source ||
               data::SegmentTable::parse(formats::read_file(segments_path)).source != source ||
               data::SpriteKindTable::parse(formats::read_file(sprites_path)).source != source ||
               data::ModelTable::parse(formats::read_file(models_path)).source != source ||
               data::ItemModelTable::parse(formats::read_file(item_models_path)).source != source ||
               data::TextureRules::parse(formats::read_file(textures_path)).source != source ||
               data::BodyTable::parse(formats::read_file(bodies_path)).source != source ||
               data::PropLightTable::parse(formats::read_file(prop_lights_path)).source != source ||
               data::AttachmentTable::parse(formats::read_file(attachments_path)).source != source ||
               data::BodyTextureTable::parse(formats::read_file(body_textures_path)).source != source ||
               data::SkyModelTable::parse(formats::read_file(sky_models_path)).source != source ||
               data::EffectTable::parse(formats::read_file(effects_path)).source != source;
    } catch (const FormatError&) {
        return true;
    }
}

} // namespace odl::importer
