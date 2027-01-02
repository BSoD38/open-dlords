#include "engine/assets/scene_logic.h"

#include "engine/formats/npc_script.h"
#include "engine/formats/text.h"
#include "engine/rules/growth.h"
#include "engine/simulation/actor.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <string>
#include <vector>

namespace odl::assets {

std::optional<SceneLogic> scene_logic(const Install& install, std::size_t segment) {
    const auto number = std::to_string(segment);
    // The Steam release keeps them in a folder of their own.
    const auto read = [&](const std::string& name) {
        const auto folder_path = "SceneData/" + name;
        return install.read(install.find(folder_path) ? folder_path : name);
    };
    const auto table = [&](const std::string& kind) {
        return read("D6" + kind + (segment < 10 ? "0" : "") + number + ".DAT");
    };
    try {
        return SceneLogic{{formats::SceneBounds::parse(table("BOUN")), formats::SceneSpecials::parse(table("SPEC")),
                           formats::SceneSwitches::parse(table("SWIT")), formats::SceneTraps::parse(table("TRAP")),
                           formats::SceneTriggers::parse(table("TRIG"))},
                          formats::EventScripts::parse(read("EVENTS.DCL"), read("EVENTS.COD"))};
    } catch (const std::exception& error) {
        install.report("nothing happens in segment " + number + ", " + error.what());
        return std::nullopt;
    }
}

std::optional<simulation::NpcScript> npc_script(const Install& install, const Tables& tables,
                                                const level::Creature& creature, const formats::MonsterRecord& kind) {
    if (!simulation::acts(creature) || kind.npc == 0 || !tables.scripts) {
        return std::nullopt;
    }
    try {
        const auto in_utf8 = [](std::vector<std::string> texts) {
            for (auto& text : texts) {
                text = formats::utf8_of(text);
            }
            return texts;
        };
        const bool has_record = tables.characters && kind.npc < tables.characters->count();
        const auto gold = has_record ? formats::NpcRecord::parse(tables.characters->record(kind.npc)).gold : 0U;
        simulation::NpcScript script(
            formats::disassemble_npc_script(tables.scripts->bytecode(kind.npc)),
            static_cast<std::int32_t>(creature.instance), kind.npc,
            {in_utf8(tables.scripts->messages(kind.npc)), in_utf8(tables.scripts->keywords(kind.npc))},
            static_cast<std::int32_t>(std::min(gold, 0x7FFFFFFFU)));
        script.set_growth_rules(rules::Growth(install.is_steam_version(), tables.character_rules));
        return script;
    } catch (const std::exception& error) {
        install.report("the script of monster " + std::to_string(creature.kind) + ": " + error.what());
        return std::nullopt;
    }
}

} // namespace odl::assets
