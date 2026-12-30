#include "engine/importer/import.h"

#include "engine/data/action_table.h"
#include "engine/data/body_table.h"
#include "engine/data/character_rules.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/segment_table.h"
#include "engine/data/settings.h"
#include "engine/data/effect_table.h"
#include "engine/data/encounter_table.h"
#include "engine/data/font_table.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/spell_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"
#include "engine/formats/text.h"
#include "engine/importer/action_extraction.h"
#include "engine/importer/attachment_extraction.h"
#include "engine/importer/body_extraction.h"
#include "engine/importer/body_texture_extraction.h"
#include "engine/importer/character_rules_extraction.h"
#include "engine/importer/item_decoding.h"
#include "engine/importer/item_extraction.h"
#include "engine/importer/model_extraction.h"
#include "engine/importer/pe_image.h"
#include "engine/importer/prop_light_extraction.h"
#include "engine/importer/scene_rules_extraction.h"
#include "engine/importer/segment_extraction.h"
#include "engine/importer/settings_import.h"
#include "engine/importer/effect_extraction.h"
#include "engine/importer/encounter_extraction.h"
#include "engine/importer/font_extraction.h"
#include "engine/importer/sky_model_extraction.h"
#include "engine/importer/spell_extraction.h"
#include "engine/importer/sprite_extraction.h"
#include "engine/importer/texture_extraction.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace fs = std::filesystem;

namespace odl::importer {

using formats::FormatError;

namespace {

template <typename... Table>
struct Tables {
    static constexpr std::array file_names{Table::file_name...};

    static void write(const fs::path& dir, const data::SourceId& source, Table... table) {
        ((table.source = source), ...);
        const std::array files{table.serialize()...};
        fs::create_directories(dir);
        for (std::size_t i = 0; i < files.size(); ++i) {
            formats::write_file(dir / file_names[i], files[i]);
        }
    }

    static bool all_come_from(const data::SourceId& source, const fs::path& dir) {
        return ((Table::parse(formats::read_file(dir / Table::file_name)).source == source) && ...);
    }
};

using ImportedTables =
    Tables<data::ItemTable, data::SegmentTable, data::SpriteKindTable, data::ModelTable, data::ItemModelTable,
           data::TextureRules, data::BodyTable, data::PropLightTable, data::AttachmentTable, data::BodyTextureTable,
           data::SkyModelTable, data::EffectTable, data::ActionTable, data::EncounterTable, data::SceneRules,
           data::CharacterRules, data::SpellTable, data::FontTable>;

} // namespace

std::span<const std::string_view> imported_files() {
    return ImportedTables::file_names;
}

fs::path find_game_executable(const fs::path& game_dir) {
    for (const auto& entry : fs::directory_iterator(game_dir)) {
        const auto name = formats::lower(formats::text_of(entry.path().filename()));
        if (entry.is_regular_file() && (name == "dlords.exe" || name == "dlsteamedition.exe")) {
            return entry.path();
        }
    }
    throw FormatError("import: no game executable in " + formats::text_of(game_dir));
}

void import_game(const fs::path& game_dir, const fs::path& output_dir) {
    const auto executable_path = find_game_executable(game_dir);
    auto executable = formats::read_file(executable_path);
    const auto source = data::SourceId::of(executable);
    const auto image = PeImage::parse(std::move(executable));
    auto items = decode_item_table(extract_item_table(image));
    auto segments = extract_segment_table(image);
    auto sprites = extract_sprite_kinds(image);
    auto models = extract_models(image);
    auto item_models = extract_item_models(image);
    if (std::any_of(items.items.begin(), items.items.end(), [&](const data::ItemRecord& item) {
            return item.world_model != 0 && item_models.find(item.world_model) == nullptr;
        })) {
        throw FormatError("import: an item is drawn as a model that the game does not have");
    }
    auto textures = extract_texture_rules(image);
    auto bodies = extract_bodies(image);
    auto prop_lights = extract_prop_lights(image);
    auto attachments = extract_attachments(image, bodies.body_types.size());
    const auto is_an_item = [&](std::uint16_t item) { return item <= items.count(); };
    const auto is_known_hair = [&](const data::AttachmentTable::Hair& hair) {
        return std::all_of(hair.begin(), hair.end(), is_an_item);
    };
    const auto has_known_hair = [&](const data::AttachmentTable::BodyTypeRules& rules) {
        return is_known_hair(rules.hair);
    };
    if (!has_known_hair(attachments.other_body_types) ||
        !std::all_of(attachments.body_types.begin(), attachments.body_types.end(), has_known_hair) ||
        !std::all_of(attachments.picked_hair.begin(), attachments.picked_hair.end(),
                     [&](const data::AttachmentTable::PickedHair& picked) {
                         return std::all_of(picked.of_a_look.begin(), picked.of_a_look.end(), is_known_hair);
                     })) {
        throw FormatError("import: a body type has hair that the game does not have");
    }
    auto body_textures = extract_body_textures(image, bodies.body_types.size());
    auto actions = extract_actions(image, bodies.body_types.size());
    auto sky_models = extract_sky_models(image);
    auto effects = extract_effects(image);
    effects.models = extract_effect_models(image);
    auto encounters = extract_encounters(image);
    auto scene_rules = extract_scene_rules(image);
    auto character_rules = extract_character_rules(image);
    const auto is_a_kit = [&](const std::vector<data::KitItem>& kit) {
        return std::all_of(kit.begin(), kit.end(), [&](const data::KitItem& given) { return is_an_item(given.item); });
    };
    if (!is_a_kit(character_rules.kit) ||
        !std::all_of(character_rules.classes.begin(), character_rules.classes.end(),
                     [&](const data::CharacterClass& each) { return is_a_kit(each.kit); })) {
        throw FormatError("import: a new member is given an item that the game does not have");
    }
    auto spells = extract_spells(image);
    auto fonts = extract_fonts(image);
    const auto is_a_kind = [&](std::optional<std::uint16_t> kind) { return !kind || *kind < sprites.kinds.size(); };
    const auto has_known_leaves = [&](const data::Model& model) {
        return is_a_kind(model.leaves) && is_a_kind(model.second_leaves);
    };
    if (!std::all_of(models.models.begin(), models.models.end(), has_known_leaves) ||
        !std::all_of(bodies.body_types.begin(), bodies.body_types.end(),
                     [&](const data::BodyType& body_type) { return has_known_leaves(body_type.model); })) {
        throw FormatError("import: a model has leaves of a sprite kind that the game does not have");
    }

    ImportedTables::write(output_dir, source, std::move(items), std::move(segments), std::move(sprites),
                          std::move(models), std::move(item_models), std::move(textures), std::move(bodies),
                          std::move(prop_lights), std::move(attachments), std::move(body_textures),
                          std::move(sky_models), std::move(effects), std::move(actions), std::move(encounters),
                          std::move(scene_rules), std::move(character_rules), std::move(spells),
                          std::move(fonts));

    // Never overwrite existing settings: they belong to the player.
    if (const auto settings = output_dir / data::Settings::file_name; !fs::exists(settings)) {
        const bool steam = formats::lower(formats::text_of(executable_path.filename())) == "dlsteamedition.exe";
        const auto text = import_settings(game_dir, steam).serialize();
        formats::write_file(settings, std::as_bytes(std::span(text)));
    }
}

bool import_needed(const fs::path& game_dir, const fs::path& output_dir) {
    const auto files = imported_files();
    if (std::any_of(files.begin(), files.end(), [&](auto name) { return !fs::exists(output_dir / name); }) ||
        !fs::exists(output_dir / data::Settings::file_name)) {
        return true;
    }
    const auto source = data::SourceId::of(formats::read_file(find_game_executable(game_dir)));
    try {
        return !ImportedTables::all_come_from(source, output_dir);
    } catch (const FormatError&) {
        return true;
    }
}

} // namespace odl::importer
