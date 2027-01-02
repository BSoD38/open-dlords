#include "engine/assets/tables.h"

#include "engine/formats/io.h"
#include "engine/formats/npc_script.h"
#include "engine/importer/import.h"

#include <concepts>
#include <cstddef>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace odl::assets {

namespace {

template <std::invocable<std::vector<std::byte>> Parse>
auto parse_if_readable(const Install& install, std::string_view name, Parse parse)
    -> std::optional<std::invoke_result_t<Parse, std::vector<std::byte>>> {
    try {
        return parse(install.read(name));
    } catch (const std::exception& error) {
        install.report(std::string(name) + ": " + error.what());
        return std::nullopt;
    }
}

} // namespace

Tables Tables::read(const Install& install, const std::filesystem::path& import_dir) {
    if (importer::import_needed(install.directory(), import_dir)) {
        std::filesystem::create_directories(import_dir);
        importer::import_game(install.directory(), import_dir);
    }
    Tables tables;
    const auto take = [&]<typename Table>(Table& table) {
        table = Table::parse(formats::read_file(import_dir / Table::file_name));
    };
    take(tables.actions);
    take(tables.animation_sounds);
    take(tables.attachments);
    take(tables.bodies);
    take(tables.body_textures);
    take(tables.character_rules);
    take(tables.effects);
    take(tables.encounters);
    take(tables.fonts);
    take(tables.icons);
    take(tables.item_models);
    take(tables.items);
    take(tables.models);
    take(tables.prop_lights);
    take(tables.scene_rules);
    take(tables.segments);
    take(tables.sky_models);
    take(tables.spells);
    take(tables.sprite_kinds);
    take(tables.texture_rules);

    const auto records_of = [](std::size_t size) {
        return [size](const std::vector<std::byte>& file) { return formats::RecordTable::parse(file, size); };
    };
    tables.prop_kinds = parse_if_readable(install, "D6PROP.DAT", records_of(formats::PropRecord::size));
    tables.monsters = parse_if_readable(install, "D6MONS.DAT", records_of(formats::MonsterRecord::size));
    tables.characters = parse_if_readable(install, "D6NPC.DAT", records_of(formats::NpcRecord::size));
    tables.treasures = parse_if_readable(install, "D6TREAS.DAT", records_of(formats::TreasureRecord::size));
    tables.treasure_lists =
        parse_if_readable(install, "D6TRLIST.DAT", records_of(formats::TreasureListRecord::size));
    tables.monster_sounds = parse_if_readable(install, "D6MONSND.DAT", [](const std::vector<std::byte>& file) {
        const auto records = formats::RecordTable::parse(file, formats::MonsterSoundRecord::size);
        std::vector<formats::MonsterSoundRecord> sets;
        for (std::size_t i = 1; i <= records.count(); ++i) {
            sets.push_back(formats::MonsterSoundRecord::parse(records.record(i)));
        }
        return sets;
    });
    tables.scripts = parse_if_readable(install, "NPCDATA.PAK", &formats::NpcPak::parse);
    for (std::size_t number = 1; tables.scripts && number <= tables.scripts->script_capacity(); ++number) {
        try {
            auto items =
                formats::npc_equipped_items(formats::disassemble_npc_script(tables.scripts->bytecode(number)));
            if (!items.empty()) {
                tables.script_items.emplace(static_cast<std::uint16_t>(number), std::move(items));
            }
        } catch (const std::exception&) {
            // A script that cannot be read runs nowhere: `npc_script` reports it.
        }
    }
    return tables;
}

} // namespace odl::assets
