#pragma once

#include "engine/assets/install.h"
#include "engine/data/action_table.h"
#include "engine/data/animation_sound_table.h"
#include "engine/data/attachment_table.h"
#include "engine/data/body_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/character_rules.h"
#include "engine/data/effect_table.h"
#include "engine/data/encounter_table.h"
#include "engine/data/font_table.h"
#include "engine/data/icon_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/data/scene_rules.h"
#include "engine/data/segment_table.h"
#include "engine/data/sky_model_table.h"
#include "engine/data/spell_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/npc_pak.h"
#include "engine/level/gear.h"

#include <filesystem>
#include <optional>

namespace odl::assets {

struct Tables {
    // The tables that the importer extracts from the executable.
    data::ActionTable actions;
    data::AnimationSoundTable animation_sounds;
    data::AttachmentTable attachments;
    data::BodyTable bodies;
    data::BodyTextureTable body_textures;
    data::CharacterRules character_rules;
    data::EffectTable effects;
    data::EncounterTable encounters;
    data::FontTable fonts;
    data::IconTable icons;
    data::ItemModelTable item_models;
    data::ItemTable items;
    data::ModelTable models;
    data::PropLightTable prop_lights;
    data::SceneRules scene_rules;
    data::SegmentTable segments;
    data::SkyModelTable sky_models;
    data::SpellTable spells;
    data::SpriteKindTable sprite_kinds;
    data::TextureRules texture_rules;

    // The tables in the game's own files. Empty for a file that is missing or cannot be read.
    std::optional<formats::RecordTable> prop_kinds;
    std::optional<formats::RecordTable> monsters;
    std::optional<formats::RecordTable> characters;
    std::optional<formats::RecordTable> treasures;
    std::optional<formats::RecordTable> treasure_lists;
    // Of D6MONSND.DAT, from record 1 on.
    std::optional<std::vector<formats::MonsterSoundRecord>> monster_sounds;
    std::optional<formats::NpcPak> scripts;
    // From `scripts`.
    level::ScriptItems script_items;

    // Fills `import_dir` when it does not hold an import of this game. Throws when the game cannot
    // be imported.
    static Tables read(const Install& install, const std::filesystem::path& import_dir);

    level::GearTables gear() const { return {items, item_models, attachments, body_textures, &script_items}; }
};

} // namespace odl::assets
