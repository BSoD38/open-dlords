#include "odl/data/item_table.h"
#include "odl/formats/al_texture.h"
#include "odl/formats/code_file.h"
#include "odl/formats/data_tables.h"
#include "odl/formats/io.h"
#include "odl/formats/npc_pak.h"
#include "odl/formats/npc_script.h"
#include "odl/formats/string_table.h"
#include "odl/formats/text_pak.h"
#include "odl/importer/import.h"

#include "temporary_directory.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <regex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

namespace {

std::vector<fs::path> install_dirs() {
    std::vector<fs::path> dirs;
    for (const char* variable : {"DLORDS_COLLECTORS_DIR", "DLORDS_STEAM_DIR"}) {
        if (const char* value = std::getenv(variable); value != nullptr && fs::is_directory(value)) {
            dirs.emplace_back(value);
        }
    }
    return dirs;
}

bool is_steam_edition(const fs::path& install) {
    auto name = odl::importer::find_game_executable(install).filename().string();
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name == "dlsteamedition.exe";
}

std::vector<fs::path> files_matching(const fs::path& root, const std::string& pattern) {
    const std::regex regex(pattern, std::regex::icase);
    std::vector<fs::path> matches;
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        if (entry.is_regular_file() && std::regex_match(entry.path().filename().string(), regex)) {
            matches.push_back(entry.path());
        }
    }
    return matches;
}

template <typename Check>
void for_each_game_file(const std::string& pattern, std::size_t minimum_per_install, Check check) {
    for (const auto& root : install_dirs()) {
        const auto files = files_matching(root, pattern);
        CHECK_MESSAGE(files.size() >= minimum_per_install, root.string() << " has too few files matching " << pattern);
        for (const auto& path : files) {
            CAPTURE(path.string());
            const auto data = read_file(path);
            check(data);
        }
    }
}

fs::path game_file(const fs::path& root, const std::string& pattern) {
    const auto matches = files_matching(root, pattern);
    REQUIRE_MESSAGE(!matches.empty(), root.string() << " has no file matching " << pattern);
    return matches.front();
}

RecordTable load_table(const fs::path& root, const std::string& pattern, std::size_t record_size) {
    return RecordTable::parse(read_file(game_file(root, pattern)), record_size);
}

} // namespace

// These read the user's own installs and do nothing when the variables are unset.
TEST_CASE("game data: string tables parse and have ascending ids") {
    for_each_game_file(R"(([a-z]?d6string|[a-z]?[imp]name)\.dat)", 4, [](const auto& data) {
        const auto table = StringTable::parse(data);
        CHECK(!table.entries.empty());
        CHECK(std::is_sorted(table.entries.begin(), table.entries.end(),
                             [](const auto& a, const auto& b) { return a.id < b.id; }));
    });
}

TEST_CASE("game data: text paks parse") {
    for_each_game_file(R"([a-z]?textpak\.000|[a-z]?questtext\.pak)", 1, [](const auto& data) {
        CHECK(!TextPak::parse(data).entries.empty());
    });
}

TEST_CASE("game data: npc paks parse and their slots cover the file") {
    for_each_game_file(R"(.*npcdata\.pak)", 1, [](const auto& data) {
        const auto pak = NpcPak::parse(data);
        std::size_t total = pak.slots.size() * 8;
        for (const auto& slot : pak.slots) {
            total += slot.size();
        }
        CHECK(total == data.size());
    });
}

TEST_CASE("game data: each code file fits inside the bytecode of the script with its number") {
    for (const auto& root : install_dirs()) {
        if (!fs::exists(root / "NPCDATA.PAK") || !fs::is_directory(root / "npccode")) {
            continue;
        }
        const auto pak_data = read_file(root / "NPCDATA.PAK");
        const auto pak = NpcPak::parse(pak_data);
        for (const auto& path : files_matching(root / "npccode", R"(CODEFILE\.\d+)")) {
            CAPTURE(path.string());
            const auto script = static_cast<std::size_t>(std::stoul(path.extension().string().substr(1)));
            REQUIRE(script <= pak.script_capacity());
            const auto code_data = read_file(path);
            const auto listing = CodeFile::parse(code_data);
            REQUIRE(!listing.lines.empty());
            CHECK(listing.lines.back().bytecode_offset < pak.bytecode(script).size());
            CHECK_NOTHROW(pak.messages(script));
            CHECK_NOTHROW(pak.keywords(script));
        }
    }
}

TEST_CASE("game data: every script disassembles with valid jump targets and string indices") {
    for_each_game_file(R"(.*npcdata\.pak)", 1, [](const auto& data) {
        const auto pak = NpcPak::parse(data);
        for (std::size_t script = 1; script <= pak.script_capacity(); ++script) {
            if (pak.bytecode(script).empty()) {
                continue;
            }
            CAPTURE(script);
            const auto instructions = disassemble_npc_script(pak.bytecode(script));
            REQUIRE(!instructions.empty());
            CHECK(instructions.back().opcode == npc_opcode_end);

            std::set<std::uint32_t> starts;
            for (const auto& instruction : instructions) {
                starts.insert(instruction.offset);
            }
            const auto message_count = pak.messages(script).size();
            const auto keyword_count = pak.keywords(script).size();
            bool operands_valid = true;
            for (const auto& instruction : instructions) {
                for (const auto& operand : instruction.operands) {
                    const auto value = static_cast<std::size_t>(operand.value);
                    operands_valid &= operand.kind != NpcOperand::Kind::Target || starts.contains(operand.value);
                    operands_valid &= operand.kind != NpcOperand::Kind::Message || value < message_count;
                    operands_valid &= operand.kind != NpcOperand::Kind::Keyword || value < keyword_count;
                }
            }
            CHECK(operands_valid);
        }
    });
}

TEST_CASE("game data: every listing line starts on an instruction boundary") {
    for (const auto& root : install_dirs()) {
        for (const auto& [pak_name, listing_dir] : {std::pair{"NPCDATA.PAK", "npccode"},
                                                     std::pair{"DLCEV15_NPCDATA.PAK", "DLCEV15_npccode"}}) {
            if (!fs::exists(root / pak_name) || !fs::is_directory(root / listing_dir)) {
                continue;
            }
            const auto pak_data = read_file(root / pak_name);
            const auto pak = NpcPak::parse(pak_data);
            for (const auto& path : files_matching(root / listing_dir, R"(CODEFILE\.\d+)")) {
                CAPTURE(path.string());
                const auto script = static_cast<std::size_t>(std::stoul(path.extension().string().substr(1)));
                const auto bytecode = pak.bytecode(script);
                std::set<std::uint32_t> starts;
                for (const auto& instruction : disassemble_npc_script(bytecode)) {
                    starts.insert(instruction.offset);
                }
                const auto listing_data = read_file(path);
                bool aligned = true;
                for (const auto& line : CodeFile::parse(listing_data).lines) {
                    aligned &= starts.contains(line.bytecode_offset);
                }
                CHECK(aligned);
            }
        }
    }
}

TEST_CASE("game data: code files parse with ascending bytecode offsets") {
    for_each_game_file(R"(CODEFILE\.\d+)", 100, [](const auto& data) {
        const auto file = CodeFile::parse(data);
        CHECK(std::is_sorted(file.lines.begin(), file.lines.end(),
                             [](const auto& a, const auto& b) { return a.bytecode_offset < b.bytecode_offset; }));
    });
}

TEST_CASE("game data: al textures parse") {
    for_each_game_file(R"(.*\.al[48])", 100, [](const auto& data) {
        const auto texture = AlTexture::parse(data);
        CHECK(!texture.frames.empty());
    });
}

TEST_CASE("game data: data tables parse and their references stay inside the tables they point to") {
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const auto npcs = load_table(root, R"(d6npc\.dat)", NpcRecord::size);
        const auto lists = load_table(root, R"(d6trlist\.dat)", TreasureListRecord::size);
        const auto treasures = load_table(root, R"(d6treas\.dat)", TreasureRecord::size);
        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);
        const auto sounds = load_table(root, R"(d6monsnd\.dat)", MonsterSoundRecord::size);
        CHECK(load_table(root, R"(d6prop\.dat)", 64).count() > 0);

        for (std::size_t i = 1; i <= npcs.count(); ++i) {
            for (const auto treasure : NpcRecord::parse(npcs.record(i)).stock_treasures) {
                CHECK(treasure <= treasures.count());
            }
        }
        for (std::size_t i = 1; i <= lists.count(); ++i) {
            CHECK_NOTHROW(TreasureListRecord::parse(lists.record(i)));
        }
        bool treasure_references_valid = true;
        for (std::size_t i = 1; i <= treasures.count(); ++i) {
            for (const auto& entry : TreasureRecord::parse(treasures.record(i)).entries) {
                treasure_references_valid &= entry.kind <= TreasureRecord::List;
                if (entry.kind == TreasureRecord::List) {
                    for (const auto list : entry.lists) {
                        treasure_references_valid &= list <= lists.count();
                    }
                }
            }
        }
        CHECK(treasure_references_valid);
        bool monster_references_valid = true;
        for (std::size_t i = 1; i <= monsters.count(); ++i) {
            const auto monster = MonsterRecord::parse(monsters.record(i));
            for (const auto treasure : monster.treasures) {
                monster_references_valid &= treasure >= 0 && static_cast<std::size_t>(treasure) <= treasures.count();
            }
            monster_references_valid &= monster.npc <= npcs.count();
            monster_references_valid &= monster.sound_set >= 0 && static_cast<std::size_t>(monster.sound_set) <= sounds.count();
        }
        CHECK(monster_references_valid);
        for (std::size_t i = 1; i <= sounds.count(); ++i) {
            CHECK_NOTHROW(MonsterSoundRecord::parse(sounds.record(i)));
        }
    }
}

TEST_CASE("game data: the imported item table covers every item the data refers to") {
    using odl::data::ItemRecord;
    using odl::data::ItemTable;
    for (const auto& root : install_dirs()) {
        CAPTURE(root.string());
        const TemporaryDirectory imported;
        CHECK(odl::importer::import_needed(root, imported.path));
        odl::importer::import_game(root, imported.path);
        CHECK(!odl::importer::import_needed(root, imported.path));
        const auto items = ItemTable::parse(read_file(imported.path / ItemTable::file_name));

        const auto names = StringTable::parse(read_file(game_file(root, R"(iname\.dat)")));
        REQUIRE(!names.entries.empty());
        CHECK(names.entries.size() == items.count());
        CHECK(names.entries.back().id == items.count());

        const bool steam = is_steam_edition(root);
        std::size_t existing = 0;
        std::size_t bows = 0;
        std::size_t spells_with_mana_cost = 0;
        bool numbers_in_range = true;
        bool bows_fire_ammunition = true;
        bool gold_amounts_ordered = true;
        bool flags_fit_categories = true;
        bool steam_fields_fit_release = true;
        bool ranges_ordered = true;
        for (std::size_t number = 1; number <= items.count(); ++number) {
            const auto& item = items.item(number);
            if (!item.exists()) {
                continue;
            }
            ++existing;
            numbers_in_range &= item.category <= ItemRecord::ClassAbility && item.skill < 64 &&
                                item.charge_type < 13 && item.ammunition_kind < 6 && item.identify_level <= 20 &&
                                item.use_effect <= ItemRecord::RestoreMana && item.accuracy <= 8 &&
                                item.recharge_seconds >= 0 && item.regeneration_seconds >= 0;
            for (const auto& hit : item.hit_effects) {
                numbers_in_range &= hit.effect < 16 && hit.chance <= 100;
            }
            for (const auto resistance : item.resistances) {
                numbers_in_range &= resistance <= 100;
            }
            if (item.category == ItemRecord::Weapon && item.kind == 2) {
                ++bows;
                bows_fire_ammunition &= item.ammunition_kind == 1 && item.projectile_item >= 1 &&
                                        item.projectile_item <= items.count() &&
                                        items.item(item.projectile_item).category == ItemRecord::Ammunition;
            }
            if (item.medium_range != 0) {
                ranges_ordered &= item.category == ItemRecord::Weapon && item.kind == 1 &&
                                  item.reach <= item.medium_range && item.medium_range <= item.range;
            }
            if (item.category == ItemRecord::Gold) {
                gold_amounts_ordered &= item.value >= 1 && item.value <= item.quantity;
            }
            if (item.has(ItemRecord::TwoHanded) || item.has(ItemRecord::MagicWeaponUsableInMelee) ||
                item.has(ItemRecord::OffHand) || item.accuracy != 0) {
                flags_fit_categories &= item.category == ItemRecord::Weapon || item.category == ItemRecord::Ammunition;
            }
            if (item.attack_flags != 0) {
                flags_fit_categories &= item.attack_flags == ItemRecord::Axe && item.category == ItemRecord::Weapon;
            }
            if (item.has(ItemRecord::ReflectsProjectiles)) {
                flags_fit_categories &= item.category == ItemRecord::Shield;
            }
            if (item.has(ItemRecord::FemaleOnly) || item.has(ItemRecord::WornInPlaceOfHair)) {
                flags_fit_categories &= item.category == ItemRecord::Armour;
            }
            if (item.mana_cost != 0) {
                ++spells_with_mana_cost;
            }
            if (steam) {
                steam_fields_fit_release &= item.quality <= ItemRecord::rolled_quality && item.lowest_rolled_quality <= 5;
            } else {
                steam_fields_fit_release &= item.weight == 0 && item.cooldown_ms == 0 && item.quality == 0;
            }
        }
        CHECK(existing > 800);
        CHECK(bows > 10);
        CHECK(numbers_in_range);
        CHECK(bows_fire_ammunition);
        CHECK(gold_amounts_ordered);
        CHECK(flags_fit_categories);
        CHECK(steam_fields_fit_release);
        CHECK(ranges_ordered);
        CHECK((spells_with_mana_cost > 50) == steam);

        bool references_valid = true;
        const auto lists = load_table(root, R"(d6trlist\.dat)", TreasureListRecord::size);
        for (std::size_t i = 1; i <= lists.count(); ++i) {
            for (const auto slot : TreasureListRecord::parse(lists.record(i)).slots) {
                references_valid &= slot <= items.count();
            }
        }
        const auto treasures = load_table(root, R"(d6treas\.dat)", TreasureRecord::size);
        for (std::size_t i = 1; i <= treasures.count(); ++i) {
            for (const auto& entry : TreasureRecord::parse(treasures.record(i)).entries) {
                if (entry.kind == TreasureRecord::Gold || entry.kind == TreasureRecord::Item) {
                    references_valid &= entry.roll.base >= 1 && entry.roll.base <= items.count();
                }
            }
        }
        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);
        for (std::size_t i = 1; i <= monsters.count(); ++i) {
            for (const auto& gear : MonsterRecord::parse(monsters.record(i)).gear) {
                references_valid &= gear.item >= 1 && gear.item <= items.count();
            }
        }
        CHECK(references_valid);
    }
}
