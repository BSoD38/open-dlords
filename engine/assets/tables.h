#pragma once

#include "engine/assets/install.h"
#include "engine/data/action_table.h"
#include "engine/data/attachment_table.h"
#include "engine/data/body_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/character_rules.h"
#include "engine/data/effect_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/segment_table.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/npc_pak.h"
#include "engine/level/gear.h"

#include <filesystem>
#include <optional>

namespace odl::assets {

// The tables that a game is made by.
struct Tables {
    // What the importer takes out of its executable.
    data::ActionTable actions;
    data::AttachmentTable attachments;
    data::BodyTable bodies;
    data::BodyTextureTable body_textures;
    data::CharacterRules character_rules;
    data::EffectTable effects;
    data::ItemModelTable item_models;
    data::ItemTable items;
    data::ModelTable models;
    data::PropLightTable prop_lights;
    data::SegmentTable segments;
    data::SkyModelTable sky_models;
    data::SpriteKindTable sprite_kinds;
    data::TextureRules texture_rules;

    // What its own files have; nothing for a file that it lacks or that cannot be read.
    std::optional<formats::RecordTable> prop_kinds;
    std::optional<formats::RecordTable> monsters;
    std::optional<formats::RecordTable> treasures;
    std::optional<formats::RecordTable> treasure_lists;
    std::optional<formats::NpcPak> scripts;

    // `import_dir` is filled when it does not hold an import of this game. Throws when the game
    // cannot be imported.
    static Tables read(const Install& install, const std::filesystem::path& import_dir);

    level::GearTables gear() const { return {items, item_models, attachments, body_textures}; }
};

} // namespace odl::assets
