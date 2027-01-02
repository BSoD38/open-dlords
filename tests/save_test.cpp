#include "installs.h"
#include "temporary_directory.h"

#include "engine/data/character_id.h"
#include "engine/data/save.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

using odl::data::Character;
using odl::data::ItemRecord;
using odl::data::Save;
using odl::data::ScriptState;
using odl::data::SegmentState;
using odl::data::SegmentTable;
using odl::formats::FormatError;
using odl::formats::SavedGame;
using odl::formats::Vec3;

namespace {

Save parsed(std::string_view json) { return Save::parse(std::as_bytes(std::span(json))); }

odl::data::StatusEffects some_status_effects() {
    odl::data::StatusEffects status_effects;
    status_effects.statuses = {{odl::data::Status::Flash, 2.5F}};
    status_effects.conditions[4] = 1.5F;
    status_effects.held = 3;
    status_effects.rooted = 2;
    status_effects.hold_action = 143;
    status_effects.poison = 5;
    status_effects.next_poison = 1;
    status_effects.poison_wanes = 100;
    status_effects.diseased = true;
    status_effects.stone = true;
    status_effects.owner = 1;
    status_effects.owned_seconds = 9;
    status_effects.flees = 4;
    status_effects.aura = 30;
    status_effects.burn = {4, 5, 0.5F, 6, 107, {1, 2, 3}, 256, 32};
    status_effects.enchantment = {96, 60};
    status_effects.holds = {2, 10};
    status_effects.frosts = {1, 5};
    return status_effects;
}

Character some_character() {
    Character character;
    character.id = "0b9e6c1a-5f27-4d38-9a64-e1c07d52b8f3";
    character.name = "Ælfwynn";
    character.race = 6;
    character.is_female = true;
    character.look = {2, 6, 3};
    character.is_right_handed = true;
    character.classes = {2, -17, 0, 0, 0};
    character.heraldries = std::uint64_t{1} << 39 | 2;
    character.heraldry_offer = 2;
    character.attributes = {10, 16, 16, 17, 9, -3};
    character.skills = {{5, 2}, {63, 1}};
    character.skill_experience = {{5, 150}};
    character.level = 4;
    character.experience = 4800;
    character.bank = 1900;
    character.points = 1250;
    character.attribute_points = 7;
    character.hit_points = 31;
    character.mana = 55;
    character.gold = 12;
    character.status_effects = some_status_effects();
    character.under_water_for = 13.5F;
    character.carried = {{120, 1, false}, {60, 3, false}, {165, 1, true},
                         {401, 1, true, 17, odl::data::ItemMake{4, 6, {{12, 14}, {2, 12}}}}};
    character.carried[1].cooldown = 7.25F;
    character.carried[1].spent = 2;
    character.carried[1].recharging = 0.5F;
    character.carried[2].learned = true;
    character.carried[2].worn = false;
    character.carried[0].slot = 119;
    character.carried[2].slot = 140;
    character.carried[3].slot = 133;
    character.carried[3].identified = false;
    character.carried[0].duplicate = true;
    character.quick_slots[0] = 120;
    character.quick_slots[23] = 237;
    character.identify_fatigue = {4, 12.5F};
    character.repair_fatigue = {30, 1.25F};
    character.mana_clock = 0.25F;
    character.ranged_in_hand = true;
    character.ready_spell = 237;
    character.spell_is_ready = true;
    character.quests[82] = 2;
    character.quests[255] = -1;
    character.dialogue_states[37] = {0x80000002, {{"Letter", true}, {"Fargrove", false}}};
    character.dialogue_states[88] = {30, {}};
    return character;
}

// Every value differs from a fresh segment, except in the second creature.
SegmentState some_segment() {
    SegmentState segment;
    segment.number = 7;
    segment.triggers = {{3, true, -2, {}}, {4, false, 0, {200007, 0, 0, 0, 0, 0, 0, 1}}};
    segment.areas = {{12, true, true}};
    segment.switches = {{1, true, false}, {2, false, true, true}};
    segment.specials = {5};
    segment.traps = {0, 8};
    segment.rolled_traps = {{3, 5, false, 2}, {4, 0, true, 0}};
    segment.props = {{{331}, std::nullopt, {0, 2048, 0}, {0, 4096, 0}, 1024}, {{200020}, false, {}, {}, 0},
                     {{200021}, {}, {}, {}, 0, {200022}, SegmentState::Circle{{1, 2, 3}, 4, 5, -6, 7}, false, true,
                      SegmentState::AddedLight{160, {255, 180, 80}}}};
    segment.beams = {{1, 4, {200020}, 20, {200021}, 7, 256}};
    segment.waiting = {{2, 1, SegmentState::Occupant{{1, 2, 3}, odl::formats::SceneObjectId{200007}}, 0.5F, {}, {}},
                       {3, 0, {}, 0, odl::formats::SceneObjectId{200004}, 9}};
    segment.woken = {{100003}};
    segment.vulnerabilities = {{{100004}, false}, {{100004}, true}};
    segment.attached = {{{100006}, 293, true}, {{100007}, 0, false}};
    segment.encounters_on = false;
    segment.stops_healing = true;
    segment.placed_items = {{2, 323, {345}, {0, 1280, 0}, 128, false}};
    segment.chessmen[2] = {-1, 3};
    segment.encounter_tables = {{std::nullopt, 13}, {2, 7}};
    auto& spawner = segment.spawners.emplace_back();
    spawner.next = {659, 1, {10, 20, 30}, 512, 300, 0x90, false, 60};
    spawner.area = 4;
    spawner.effect = 40;
    spawner.effect_sound = 54;
    spawner.prop = {200009};
    spawner.effect_height = 128;
    spawner.delay = 0.5F;
    spawner.pause = 3;
    spawner.flag = 77;
    spawner.limit = 6;
    spawner.counts = true;
    spawner.seconds_left = 1.25F;
    spawner.effect_shown = true;
    spawner.spawned = 2;
    spawner.left_in_group = 3;
    spawner.living = {0x10002};
    segment.spawners.emplace_back();
    auto& level = segment.levels.emplace_back();
    level.number = 2;
    level.doors = {{4, 160.5F, 32.0F}, {5, 320, {}}};
    level.waypoints = {{17, true}};
    level.broken = {21, 30};
    level.taken = {40};
    level.spawned = {{3, 0x10, 0x10002, {}, 2}, {4, 0x10, 0x10003, {}, 0, {{0, 12.5F, 3.0F}}}};
    level.dropped = {{81, {1, 2, 3}, {0, 128, 0}, 59.5F, false},
                     {546, {-4, 5, 6}, {}, {}, true, odl::data::ItemMake{2, 1, {{7, 3}}}},
                     {293, {7, 8, 9}, {-31.5F, 700, 12}, {}, false, {}, 9},
                     {60, {7, 8, 9}, {}, 60.0F, false, {}, 0,
                      Character::Carried{.item = 60, .amount = 5, .spent = 1, .identified = false}}};
    auto& creature = level.creatures.emplace_back();
    creature.object = 9;
    creature.position = {100, 0, -200};
    creature.heading = 256;
    creature.hit_points = 12;
    creature.action = 3;
    creature.corpse_seconds = 4.5F;
    creature.holds = {12, 81};
    creature.shield_condition = 0;
    creature.weapon_condition = 7;
    creature.second_weapon_condition = 0;
    creature.status_effects = some_status_effects();
    creature.hides = true;
    creature.cannot_be_hurt = true;
    creature.behaviour = {12, true, true, true, true, 31, true, 8};
    auto& script = creature.script.emplace();
    script.waits.assign(1, {7, 1.5F, true});
    script.handlers[16] = 40;
    script.greeting_range = 1000;
    script.linked = true;
    script.flags[31] = -1;
    script.player_flags[7] = 3;
    script.bits = 0x80000001;
    script.timers[2] = 2.5F;
    script.orders.destination = {{-1, 33, {4, 5, 6}}};
    script.orders.facing = 512.0F;
    script.orders.runs = true;
    script.orders.equipped = {77, 12};
    script.orders.collides = false;
    script.offered = {"Letter"};
    script.withheld = {"Letter"};
    script.awaits = 12;
    script.asked = "Fargrove";
    script.replies = {"YES", "NO"};
    script.answered = 1;
    script.reply = 2;
    script.gold = 450;
    script.lines = {{"Halt!", true}, {.kind = ScriptState::Line::Kind::GoldGiven, .number = 20}};
    script.shown_quest = 82;
    level.creatures.emplace_back().object = 10;
    return segment;
}

Save some_save() {
    Save save;
    save.steam_version = true;
    save.name = "By the \"gate\"";
    save.saved_at = std::chrono::sys_seconds(std::chrono::seconds(1'767'225'600));
    save.segment = 7;
    save.level = 2;
    save.day = 3;
    save.hour = 21.25F;
    save.players = {{{1.5F, -200.125F, 3000}, 700.5F, some_character()}, {{4, 5, 6}, 0, Character()}};
    save.flags = {{0, 3, 1}, {63, 255, -2}};
    save.segments = {some_segment(), {}};
    return save;
}

int count_of(std::string_view text, std::string_view part) {
    int count = 0;
    for (auto at = text.find(part); at != std::string_view::npos; at = text.find(part, at + 1)) {
        ++count;
    }
    return count;
}

SegmentTable two_levels() {
    SegmentTable table;
    table.segments.resize(SegmentTable::segment_count);
    auto& levels = table.segments[7].levels;
    levels.resize(3);
    levels[0] = {"first", "first", 10, 20, 0, 0, 4, 4, {}};
    levels[1] = {"second", "second", 14, 20, -1, 0, 5, 4, {}};
    levels[2] = {"over it", "over it", 14, 20, -1, 0, 5, 4, {}};
    return table;
}

SavedGame original(std::int32_t segment, Vec3 position) {
    SavedGame game;
    game.segment = segment;
    game.played = 6;
    game.clock = 3 * 86400 + 21 * 3600 + 900;
    game.flags.resize(SavedGame::segments * SavedGame::flags_per_segment);
    game.flags[7 * SavedGame::flags_per_segment + 12] = std::byte{0xFF};
    game.members.resize(2);
    game.members[1].slot = 6;
    game.members[1].position = position;
    game.members[1].heading = 1024 + 256;
    game.members[1].name = "Gr\xFCn";
    game.members[1].gender = 1;
    game.members[1].race = 1;
    game.members[1].hand = 1;
    game.members[1].skin = 1;
    game.members[1].hair_style = 2;
    game.members[1].hair_colour = 3;
    game.members[1].classes = {3, -9, 0, 0, 0};
    game.members[1].attributes = {{{14, 12}, {17, 17}, {15, 15}, {15, 15}, {9, 9}, {10, 10}}};
    game.members[1].hit_points = 30;
    game.members[1].mana = 44;
    game.members[1].gold = 250;
    game.members[1].experience = 2600;
    game.members[1].banked_experience = 700;
    game.members[1].skills[5] = {2, 40};
    game.members[1].skills[9] = {0, 15};
    game.members[1].skill_points = 4;
    game.members[1].attribute_points = 3;
    game.members[1].level = 3;
    game.members[1].items = {{.place = 0, .number = 120, .flags = 0, .count = 0},
                             {.place = 9, .number = 165, .flags = SavedGame::Item::worn | 4, .count = 1},
                             {.place = 30, .number = 60, .flags = 0, .count = 3}};
    return game;
}

} // namespace

TEST_CASE("a saved game of this engine comes back from its JSON as it was") {
    const auto save = some_save();
    auto json = save.serialize();
    CHECK(parsed(json) == save);
    CHECK(Save::read(std::as_bytes(std::span(json)), {}, {}) == save);
    CHECK(parsed(Save().serialize()) == Save());

    // Default values are not written, so saved games from before these fields existed still load.
    CHECK(count_of(json, "\"condition\"") == 1);
    CHECK(count_of(json, "\"make\"") == 2);
    CHECK(count_of(json, "\"shield_condition\"") == 1);
    CHECK(count_of(json, "\"weapon_condition\"") == 1);

    // A saved game with an extra field, as a later program of the same version might write.
    json.insert(json.find('{') + 1, R"("fog": [1, 2], )");
    CHECK(parsed(json) == save);
}

TEST_CASE("a saved game keeps what the scripts of NPCs remember for the world, and takes it from one of the original") {
    Save save;
    save.script_state.npc_bits[159] = 0x80000008;
    save.script_state.global_flags[255] = -7;
    save.script_state.timers[31] = 12.5F;
    const auto json = save.serialize();
    CHECK(parsed(json) == save);
    // A world without any is written as a saved game from before they were kept.
    for (const auto* key : {"npc_bits", "global_flags", "world_timers"}) {
        CHECK(Save().serialize().find(key) == std::string::npos);
    }
    const auto changed = [&](std::string_view old, std::string_view fresh) {
        auto other = json;
        const auto at = other.find(old);
        REQUIRE(at != std::string::npos);
        return other.replace(at, old.size(), fresh);
    };
    CHECK_THROWS_AS(parsed(changed(R"("script": 159)", R"("script": 160)")), FormatError);
    CHECK_THROWS_AS(parsed(changed(R"("number": 255)", R"("number": 256)")), FormatError);
    CHECK_THROWS_AS(parsed(changed(R"("number": 31)", R"("number": 32)")), FormatError);
    CHECK(parsed(changed(R"("seconds": 12.5)", R"("seconds": 1e39)")).script_state.timers[31] == 1e6F);
    CHECK(parsed(changed(R"("seconds": 12.5)", R"("seconds": -1)")).script_state.timers[31] == 0.0F);

    auto game = original(0, {500000, 0, 600000});
    game.character_bits[26] = 8;
    game.global_flags[1] = 1;
    game.timers_ms[0] = 12500;
    game.timers_ms[1] = -4;
    odl::data::SharedScriptState kept;
    kept.npc_bits[26] = 8;
    kept.global_flags[1] = 1;
    kept.timers[0] = 12.5F;
    CHECK(Save::from_original(game, two_levels(), {}).script_state == kept);
}

TEST_CASE("a saved game keeps how many relic awards a character has had, and takes it from one of the original") {
    auto save = some_save();
    CHECK(count_of(save.serialize(), "\"relic_awards\"") == 0);
    save.players.front().character->relic_awards = 3;
    CHECK(parsed(save.serialize()) == save);

    auto game = original(0, {500000, 0, 600000});
    game.members[1].relic_awards = 2;
    CHECK(Save::from_original(game, two_levels(), {}).players[0].character->relic_awards == 2);
}

TEST_CASE("a saved game from before there were characters has players without one") {
    const auto save = parsed(R"({"version": 1, "release": "collectors", "segment": 0, "level": 0, "hour": 9.5,
        "players": [{"position": {"x": 1.0, "y": 2.0, "z": 3.0}, "heading": 512.0}], "flags": []})");
    CHECK(save.name.empty());
    CHECK(save.saved_at == std::chrono::sys_seconds());
    CHECK(save.day == 1);
    CHECK(save.hour == 9.5F);
    CHECK(save.players == std::vector<Save::Player>{{{1, 2, 3}, 512, std::nullopt}});
}

TEST_CASE("a player of a saved game from before its breath was kept has all of it, and none has more") {
    auto save = some_save();
    const auto json = save.serialize();
    const auto with = [&](std::string_view fresh) {
        constexpr std::string_view kept = R"("under_water_for": 13.5)";
        auto changed = json;
        const auto at = changed.find(kept);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, kept.size(), fresh);
    };
    save.players.front().character->under_water_for = 0.0F;
    CHECK(parsed(with(R"("other": 1)")) == save);
    CHECK(parsed(with(R"("under_water_for": -100.0)")) == save);
}

TEST_CASE("a player of a saved game from before items were identified knows all that it carries, and is not tired") {
    Save save;
    auto& character = save.players.emplace_back().character.emplace();
    character.carried = {{120, 1, false}};
    save.segments.emplace_back().levels.emplace_back().dropped = {{81, {1, 2, 3}, {}, 59.5F, false}};
    const auto json = save.serialize();
    for (const std::string_view key : {"identified", "duplicate", "fatigue", "\"carried\": {"}) {
        CAPTURE(key);
        CHECK(json.find(key) == std::string::npos);
    }
    CHECK(parsed(json) == save);
}

TEST_CASE("a player of a saved game from before it could swap weapons has its melee weapon in hand") {
    auto save = some_save();
    auto json = save.serialize();
    constexpr std::string_view kept = R"("ranged_in_hand": true)";
    const auto at = json.find(kept);
    REQUIRE(at != std::string::npos);
    save.players.front().character->ranged_in_hand = false;
    CHECK(parsed(json.replace(at, kept.size(), R"("other": 1)")) == save);
}

TEST_CASE("a player of a saved game from before there were looks has the first of each, and is left-handed") {
    auto save = some_save();
    auto json = save.serialize();
    for (const std::string_view key : {R"("look")", R"("is_right_handed")"}) {
        const auto at = json.find(key);
        REQUIRE(at != std::string::npos);
        json.replace(at, key.size(), R"("other")");
    }
    save.players.front().character->look = {};
    save.players.front().character->is_right_handed = false;
    CHECK(parsed(json) == save);
}

TEST_CASE("a player of a saved game from before there were quick slots has nothing on them") {
    auto save = some_save();
    auto json = save.serialize();
    CHECK(count_of(json, "\"quick_slots\"") == 1);
    save.players.front().character->quick_slots = {};
    CHECK(parsed(json.replace(json.find("\"quick_slots\""), 13, "\"other\"")) == save);
}

TEST_CASE("a saved game from before lines said whose they are has those of the NPC, and holds back no topic") {
    auto save = some_save();
    auto json = save.serialize();
    const auto lines = json.find("\"lines\"");
    REQUIRE(lines != std::string::npos);
    for (const std::string_view key : {"\"kind\"", "\"number\""}) {
        for (int line = 0; line < 2; ++line) {
            json.replace(json.find(key, lines), key.size(), "\"other\"");
        }
    }
    const std::string_view withheld = "\"withheld\"";
    REQUIRE(json.find(withheld) != std::string::npos);
    json.replace(json.find(withheld), withheld.size(), "\"other\"");
    auto& script = *save.segments[0].levels[0].creatures[0].script;
    script.lines = {{"Halt!", true}, {}};
    script.withheld.clear();
    CHECK(parsed(json) == save);
}

TEST_CASE("a saved game from before some keys were renamed is read by their old names") {
    auto save = some_save();
    save.segments.at(0).levels.at(0).creatures.at(0).script.value().goodbye_range = 700;
    auto json = save.serialize();
    for (const auto& [key, old_key] : std::initializer_list<std::pair<std::string, std::string>>{
             {R"("dialogue_states":)", R"("acquaintances":)"},
             {R"("status_effects":)", R"("afflictions":)"},
             {R"("spawned":)", R"("made":)"},
             {R"("player_flags":)", R"("member_flags":)"},
             {R"("players":)", R"("members":)"},
             {R"("skill_experience":)", R"("practice":)"},
             {R"("total_seconds":)", R"("whole":)"},
             {R"("is_female":)", R"("woman":)"},
             {R"("forget_seconds":)", R"("forgotten_in":)"},
             {R"("greeting_range":)", R"("greets_within":)"},
             {R"("goodbye_range":)", R"("lets_go_beyond":)"},
             {R"("corpse_seconds":)", R"("lies_for":)"},
             {R"("loyal_seconds":)", R"("loyal_for":)"},
             {R"("snaps_to_ground":)", R"("onto_the_ground":)"},
             {R"("launch_order":)", R"("others_before":)"},
             {R"("owned_seconds":)", R"("owned_for":)"},
             {R"("is_stationary":)", R"("stays_awake_in_place":)"},
             {R"("target_offset":)", R"("walks_to":)"},
             {R"("awaited_flag":)", R"("while_set":)"},
         }) {
        CAPTURE(key);
        auto at = json.find(key);
        CHECK(at != std::string::npos);
        for (; at != std::string::npos; at = json.find(key, at)) {
            json.replace(at, key.size(), old_key);
        }
    }
    CHECK(parsed(json) == save);
}

TEST_CASE("a saved game leaves out of its segments what is as in a fresh one") {
    Save save;
    save.segments = {some_segment()};
    const auto json = save.serialize();
    CHECK(json.find("greeting_range") != std::string::npos);
    CHECK(json.find("goodbye_range") == std::string::npos);
    // An older saved game without what an encounter added to the strength of its creature.
    auto before = json;
    const auto stronger = before.find("\"stronger\"");
    REQUIRE(stronger != std::string::npos);
    before.replace(stronger, 10, "\"strongly\"");
    CHECK(parsed(before).segments[0].levels[0].spawned[0].stronger == 0);
    // An older saved game without whom its creature stays with, and without the gold of its character.
    auto older_creature = json;
    older_creature.replace(older_creature.find("\"follows\""), 9, "\"fellows\"");
    older_creature.replace(older_creature.find("\"gold\""), 6, "\"cold\"");
    older_creature.replace(older_creature.find("\"equipped\""), 10, "\"equipment\"");
    older_creature.replace(older_creature.find("\"collides\""), 10, "\"collided\"");
    const auto loaded = parsed(older_creature);
    CHECK(loaded.segments[0].levels[0].creatures[0].script->orders.equipped.empty());
    CHECK(!loaded.segments[0].levels[0].creatures[0].script->orders.collides);
    CHECK(loaded.segments[0].levels[0].creatures[0].script->orders.runs);
    CHECK(!loaded.segments[0].levels[0].creatures[0].behaviour.follows);
    CHECK(loaded.segments[0].levels[0].creatures[0].behaviour.target == 31);
    CHECK(loaded.segments[0].levels[0].creatures[0].script->gold == 0);
    save.segments = {{}};
    CHECK(save.serialize().find("creatures") == std::string::npos);
    CHECK(parsed(save.serialize()) == save);

    // An older saved game without a `segments` field.
    auto older = Save().serialize();
    const auto at = older.find("\"segments\"");
    REQUIRE(at != std::string::npos);
    older.replace(at, 10, "\"others\"");
    CHECK(parsed(older) == Save());
}

TEST_CASE("a saved game with numbers beyond what play gives is brought back to what the rules can reckon with") {
    auto save = some_save();
    auto json = save.serialize();
    auto& character = *save.players.front().character;
    const auto change = [&](std::string_view old, std::string_view fresh) {
        const auto at = json.find(old);
        REQUIRE(at != std::string::npos);
        json.replace(at, old.size(), fresh);
    };
    change(R"("day": 3)", R"("day": -3)");
    save.day = 1;
    change(R"("saved_at": 1767225600)", R"("saved_at": 9223372036854775807)");
    save.saved_at = std::chrono::sys_seconds(std::chrono::seconds(9'000'000'000));
    change(R"("poison": 5)", R"("poison": 2147483647)");
    character.status_effects.poison = 16;
    change(R"("count": 2)", R"("count": -1)");
    character.status_effects.holds.count = 0;
    change(R"("count": 1)", R"("count": 40)");
    character.status_effects.frosts.count = 3;
    change(R"("held": 3.0)", R"("held": 1e39)");
    character.status_effects.held = 1e6F;
    change(R"("mana_clock": 0.25)", R"("mana_clock": 1e30)");
    character.mana_clock = 1e6F;
    change(R"("amount": 3)", R"("amount": 2147483647)");
    character.carried[1].amount = 1'000'000;
    change(R"("item": 237)", R"("item": -237)");
    character.quick_slots[23] = 0;
    CHECK(parsed(json) == save);
    CHECK(parsed(save.serialize()) == save);
}

TEST_CASE("a saved game that counts the charges of its crystals has as many crystals as they fill") {
    odl::data::ItemTable items;
    items.items.resize(3);
    items.items[0].category = ItemRecord::Crystal;
    items.items[1].category = ItemRecord::Rune;
    items.items[2].category = ItemRecord::Potion;
    items.items[0].quantity = items.items[1].quantity = items.items[2].quantity = 100;
    Save save;
    auto& carried = save.players.front().character.emplace().carried;
    carried = {{1, 200, false}, {2, 30, false}, {3, 200, false}};
    auto json = save.serialize();
    const auto read = [&] { return Save::read(std::as_bytes(std::span(json)), {}, items); };
    CHECK(read() == save);
    json.replace(json.find(R"("version": 3)"), 12, R"("version": 2)");
    carried[0].amount = 2;
    carried[1].amount = 1;
    CHECK(read() == save);
}

TEST_CASE("an item of a saved game loses a slot that it cannot have, and keeps none in the Collector's Edition") {
    auto save = some_save();
    auto& carried = save.players.front().character->carried;
    carried = {{.item = 1, .slot = 5}, {.item = 2, .slot = 5},   {.item = 3, .slot = 405},
               {.item = 4, .slot = 120}, {.item = 5, .worn = true, .slot = 5}, {.item = 6, .slot = 140},
               {.item = 7, .slot = 389}};
    auto read = parsed(save.serialize());
    for (std::size_t i = 1; i < 6; ++i) {
        carried[i].slot.reset();
    }
    CHECK(read == save);
    save.steam_version = false;
    read = parsed(save.serialize());
    carried.front().slot.reset();
    carried.back().slot.reset();
    CHECK(read == save);
}

TEST_CASE("the segments of a saved game have to be ones that the game could have") {
    const auto json = some_save().serialize();
    const auto with = [&](std::string_view old, std::string_view fresh) {
        auto changed = json;
        const auto at = changed.find(old);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, old.size(), fresh);
    };
    for (const auto& wrong :
         {with(R"("last_seen")", R"("seen")"), with(R"("hit_points": 12)", R"("hit_points": "all")"),
          with(R"("z": -200.0)", R"("z": 1e30)"), with(R"("Fargrove")", "7"),
          with(R"("corpse_seconds": 4.5)", R"("corpse_seconds": [])"),
          with(R"("segments": [)", R"("segments": [3, )")}) {
        CHECK_THROWS_AS(parsed(wrong), FormatError);
    }
}

TEST_CASE("a character of a saved game has to be one that the game could have") {
    const auto json = some_save().serialize();
    const auto with = [&](std::string_view old, std::string_view fresh) {
        auto changed = json;
        const auto at = changed.find(old);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, old.size(), fresh);
    };
    for (const auto& wrong :
         {with(R"("race": 6)", R"("race": 8)"), with(R"("race": 6)", R"("race": -1)"), with("39", "40"),
          with(R"("skill": 63)", R"("skill": 64)"), with(R"("quest": 255)", R"("quest": 256)"),
          with(R"("name": "Æ)", R"("title": "Æ)"), with(R"("status": 31)", R"("status": 32)"), with("-17,", ""),
          with(R"("flags": 30)", R"("flags": "all")"), with(R"("is_female": true)", R"("is_female": 1)"),
          with("0b9e6c1a", "../../.."), with(R"("slot": 23)", R"("slot": 24)"), with(R"("slot": 23)", R"("slot": -1)"),
          with(R"("item": 237)", R"("item": "all")"), with(R"("skin": 2)", R"("skin": 3)"),
          with(R"("hair_style": 6)", R"("hair_style": 7)"), with(R"("hair_colour": 3)", R"("hair_colour": -1)"),
          with(R"("look")", R"("look": 1, "other")"), with(R"("is_right_handed": true)", R"("is_right_handed": 1)")}) {
        CAPTURE(wrong);
        CHECK_THROWS_AS(parsed(wrong), FormatError);
    }
}

TEST_CASE("a saved game that this engine did not make, or of another version, is refused") {
    const auto json = some_save().serialize();
    const auto with = [&](std::string_view old, std::string_view fresh) {
        auto changed = json;
        const auto at = changed.find(old);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, old.size(), fresh);
    };
    CHECK_THROWS_WITH_AS(parsed(with(R"("version": 3)", R"("version": 4)")),
                         "saved game: version 4, and this program reads version 3", odl::data::SaveVersionError);
    CHECK_THROWS_AS(parsed(with(R"("version": 3)", R"("version": 0)")), odl::data::SaveVersionError);
    for (const auto& wrong :
         {std::string(), std::string("{"), std::string("[]"), std::string("{}"), json.substr(0, json.size() / 2),
          with(R"("steam")", R"("other")"), with("21.25", "24.5"), with("21.25", "-1"), with("21.25", R"("late")"),
          with(R"("players")", R"("people")"), with("3000", "1e30"), with("3000", "null"),
          with(R"("segment": 7)", R"("segment": "7")"), with(R"("day": 3)", R"("day": "late")"),
          with("1767225600", "null")}) {
        CAPTURE(wrong);
        CHECK_THROWS_AS(parsed(wrong), FormatError);
    }
    auto nobody = some_save();
    nobody.players.clear();
    CHECK_THROWS_AS(parsed(nobody.serialize()), FormatError);
}

TEST_CASE("a saved game of the original says which items are identified, and how tired the player is") {
    odl::data::ItemTable items;
    items.items.resize(3);
    items.items[0].identify_level = 4;
    items.items[1].quality = ItemRecord::rolled_quality;
    auto game = original(0, {500000, 0, 600000});
    game.members[1].repair_fatigue = {12, 2500};
    game.members[1].identify_fatigue = {-1, -1};
    game.members[1].items.clear();
    for (std::int16_t number = 1; number <= 3; ++number) {
        for (const std::uint16_t flags : {std::uint16_t{0}, SavedGame::Item::identified}) {
            game.members[1].items.push_back({.number = number, .flags = flags});
        }
    }
    const auto character = *Save::from_original(game, two_levels(), items).players[0].character;
    CHECK(character.repair_fatigue == Character::Fatigue{12, 2.5F});
    CHECK(character.identify_fatigue == Character::Fatigue{});
    std::vector<bool> identified;
    for (const auto& carried : character.carried) {
        identified.push_back(carried.identified);
    }
    CHECK(identified == std::vector{false, true, false, true, true, true});
}

TEST_CASE("a saved game of the Collector's Edition says what the player set aside as junk") {
    odl::data::ItemTable items;
    items.items.resize(1);
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        auto game = original(0, {500000, 0, 600000});
        game.release = steam ? SavedGame::Release::Steam : SavedGame::Release::Collectors;
        game.members[1].items = {{.number = 1}, {.number = 1, .flags = SavedGame::Item::duplicate}};
        const auto character = *Save::from_original(game, two_levels(), items).players[0].character;
        REQUIRE(character.carried.size() == 2);
        CHECK(!character.carried[0].duplicate);
        CHECK(character.carried[1].duplicate == !steam);
    }
}

TEST_CASE("a saved game of the original says what is on the quick slots of the player") {
    odl::data::ItemTable items;
    items.items.resize(5);
    std::array<std::int32_t, Character::quick_slot_count> expected{};
    const auto slots_of = [&](const SavedGame& game) {
        return Save::from_original(game, two_levels(), items).players[0].character->quick_slots;
    };
    auto game = original(0, {500000, 0, 600000});
    game.members[1].items = {{.place = 3, .number = 1}, {.place = 4, .number = 2}, {.place = 5, .number = 6},
                             {.place = 9, .number = 5}};
    // The second key has an item that is not at its place any more, and the third one that the game does not have.
    game.quick_keys = {{{3, 1}, {4, 3}, {5, 6}, {-1, 1}, {}, {}, {}, {9, 5}}};
    expected[0] = 1;
    expected[7] = 5;
    CHECK(slots_of(game) == expected);

    // A slot of the Steam release waits for an item that the player has no more.
    game = original(0, {500000, 0, 600000});
    game.release = SavedGame::Release::Steam;
    game.members[1].quick_slots = {1, 0, 6, -1, 5};
    game.members[1].quick_slots[23] = 4;
    expected = {1, 0, 0, 0, 5};
    expected[23] = 4;
    CHECK(slots_of(game) == expected);
}

TEST_CASE("a saved game of the original becomes one of this engine") {
    const auto table = two_levels();
    auto save = Save::from_original(original(0, {500000, 0, 600000}), table, {});
    CHECK(!save.steam_version);
    CHECK(save.segment == 0);
    CHECK(save.level == 0);
    CHECK(save.day == 4);
    CHECK(save.hour == 21.25F);
    REQUIRE(save.players.size() == 1);
    CHECK(save.players[0].position == Vec3{500000, 0, 600000});
    CHECK(save.players[0].heading == 256.0F);
    CHECK(save.flags == std::vector<Save::Flag>{{7, 12, -1}});

    // The player has its sheet values without the gear bonuses, and its texts are UTF-8.
    Character character;
    character.name = "Gr\xC3\xBCn";
    character.race = 1;
    character.is_female = true;
    character.look = {1, 2, 3};
    character.is_right_handed = true;
    character.classes = {3, -9, 0, 0, 0};
    character.attributes = {12, 17, 15, 15, 9, 10};
    character.level = 3;
    character.experience = 2600;
    character.bank = 700;
    character.skills = {{5, 2}};
    character.skill_experience = {{5, 40}};
    character.points = 4;
    character.attribute_points = 3;
    character.hit_points = 30;
    character.mana = 44;
    character.gold = 250;
    character.carried = {{120, 1, false, 0}, {165, 1, true}, {60, 3, false}};
    CHECK(save.players[0].character == character);

    auto unknown_look = original(0, {500000, 0, 600000});
    unknown_look.members[1].hair_style = 7;
    CHECK(Save::from_original(unknown_look, table, {}).players[0].character->look == odl::data::Look{});

    // The Steam release also stores how an item is made, unless that has not been rolled yet (quality 6).
    auto steams = original(0, {500000, 0, 600000});
    steams.release = SavedGame::Release::Steam;
    steams.members[1].items = {{.place = 2, .number = 191, .condition = 125, .quality = 3, .grade = 5,
                                .bonuses = {{{7, 25}, {3, 5}}}},
                               {.place = 123, .number = 401, .flags = SavedGame::Item::worn, .condition = 200,
                                .quality = 6, .grade = 3},
                               {.place = 390, .number = 60, .count = 3}};
    CHECK(Save::from_original(steams, table, {}).players[0].character->carried ==
          std::vector<Character::Carried>{
              {.item = 191, .condition = 125, .make = odl::data::ItemMake{3, 5, {{7, 25}, {3, 5}}}, .slot = 2},
              {.item = 401, .worn = true, .condition = 200, .slot = 123},
              {.item = 60, .amount = 3, .slot = 390}});

    // With the item table: 1 is a crystal that holds 100 charges, 2 a ring with 3, 3 a mixture, 4 a weapon to throw and
    // 5 a potion.
    odl::data::ItemTable items;
    items.items.resize(5);
    items.items[0].category = ItemRecord::Crystal;
    items.items[1].category = ItemRecord::Jewellery;
    items.items[2].category = ItemRecord::NetherSpell;
    items.items[3].category = ItemRecord::Weapon;
    items.items[4].category = ItemRecord::Potion;
    items.items[0].flags = items.items[2].flags = items.items[4].flags = ItemRecord::Stackable;
    items.items[0].quantity = 100;
    items.items[1].quantity = 3;
    items.items[1].invoke = 2;
    items.items[0].recharge_seconds = items.items[1].recharge_seconds = 2;
    auto with_charges = original(0, {500000, 0, 600000});
    with_charges.members[1].items = {{.number = 1, .condition = 200, .count = 130, .clock = 1.5F},
                                     {.number = 2, .condition = 0, .count = 1, .clock = 9},
                                     {.number = 3, .count = 0},
                                     {.number = 4, .condition = 60, .count = 50},
                                     {.number = 5, .count = 4}};
    using Carried = Character::Carried;
    CHECK(Save::from_original(with_charges, table, items).players[0].character->carried ==
          std::vector<Carried>{{.item = 1, .amount = 2, .spent = 70, .recharging = 1.5F},
                               {.item = 2, .condition = 0, .spent = 2},
                               {.item = 3, .amount = 0},
                               {.item = 4, .condition = 60},
                               {.item = 5, .amount = 4}});
    // The Steam release keeps the charges of such a ring alone, and its book in the places from 140 to 339.
    with_charges.release = SavedGame::Release::Steam;
    with_charges.members[1].items = {{.place = 140, .number = 1, .condition = 100, .count = 1, .cooldown_ms = 2500},
                                     {.place = 119, .number = 3, .count = 1},
                                     {.place = 340, .number = 5, .count = 4}};
    CHECK(Save::from_original(with_charges, table, items).players[0].character->carried ==
          std::vector<Carried>{{.item = 1, .cooldown = 2.5F, .learned = true, .slot = 140},
                               {.item = 3, .slot = 119},
                               {.item = 5, .amount = 4, .slot = 340}});

    // Levels 1 and 2 have their origin where the footprint of level 0 ends, and their footprints begin one cell
    // before it.
    save = Save::from_original(original(7, {13.5F * 1024, -300, 21 * 1024}), table, {});
    CHECK(save.level == 1);
    CHECK(save.players[0].position == Vec3{3.5F * 1024, -300, 1024});
    save = Save::from_original(original(7, {14 * 1024, -300, 21 * 1024}), table, {});
    CHECK(save.level == 2);
    CHECK(save.players[0].position == Vec3{0, -300, 1024});

    CHECK_THROWS_AS(Save::from_original(original(7, {18 * 1024, 0, 21 * 1024}), table, {}), FormatError);
    CHECK_THROWS_AS(Save::from_original(original(8, {}), table, {}), FormatError);
    CHECK_THROWS_AS(Save::from_original(original(-1, {}), table, {}), FormatError);
    CHECK_THROWS_AS(Save::from_original(original(0, {1e30F, 0, 0}), table, {}), FormatError);
    auto without_player = original(0, {});
    without_player.played = 5;
    CHECK_THROWS_AS(Save::from_original(without_player, table, {}), FormatError);
}

TEST_CASE("every character gets an id of its own, which is a UUID") {
    const auto id = odl::data::new_character_id();
    CHECK(odl::data::is_character_id(id));
    CHECK(id[14] == '4');
    CHECK(id != odl::data::new_character_id());
    CHECK_FALSE(odl::data::is_character_id(""));
    CHECK_FALSE(odl::data::is_character_id(id + "0"));
    CHECK_FALSE(odl::data::is_character_id("0B9E6C1A-5f27-4d38-9a64-e1c07d52b8f3"));
    CHECK_FALSE(odl::data::is_character_id("0b9e6c1a/5f27/4d38/9a64/e1c07d52b8f3"));
}

TEST_CASE("a file is replaced as a whole") {
    const TemporaryDirectory folder;
    const auto file = folder.path / "quick.json";
    const std::vector<std::byte> before(3, std::byte{1});
    const std::vector<std::byte> after(2, std::byte{2});
    odl::formats::replace_file(file, before);
    odl::formats::replace_file(file, after);
    CHECK(odl::formats::read_file(file) == after);
    CHECK(std::distance(std::filesystem::directory_iterator(folder.path), {}) == 1);

    // The new file cannot be written, so the old file stays.
    std::filesystem::create_directory(folder.path / "quick.json.new");
    CHECK_THROWS(odl::formats::replace_file(file, before));
    CHECK(odl::formats::read_file(file) == after);
}

RELEASE_TEST_CASE("game data: the saved games of the original become ones of this engine") {
    for (const auto& root : install_dirs<Release>()) {
        const auto table = SegmentTable::parse(
            odl::formats::read_file(imported_from(root) / SegmentTable::file_name));
        const auto items = odl::data::ItemTable::parse(
            odl::formats::read_file(imported_from(root) / odl::data::ItemTable::file_name));
        const auto folder = odl::formats::find_file_ignoring_case(root, "save");
        if (!folder) {
            continue;
        }
        constexpr bool is_steam = std::is_same_v<Release, SteamEdition>;
        for (const auto& entry : std::filesystem::directory_iterator(*folder)) {
            if (entry.path().extension() != (is_steam ? ".svg" : ".sav")) {
                continue;
            }
            const auto file = odl::formats::read_file(entry.path());
            const auto save = Save::read(file, table, items);
            CHECK(save.steam_version == is_steam);
            CHECK((save.level == 0) == (save.segment == 0));
            const auto game = SavedGame::parse(file);
            const auto& quick_slots = save.players[0].character->quick_slots;
            CHECK((!is_steam || quick_slots == std::ranges::find(game.members, game.played,
                                                                 &SavedGame::Member::slot)->quick_slots));
            const auto& flags = game.flags;
            CHECK(save.flags.size() == flags.size() - static_cast<std::size_t>(std::ranges::count(flags, std::byte{0})));
            const auto json = save.serialize();
            CHECK(Save::read(std::as_bytes(std::span(json)), table, {}) == save);
            for (const auto& carried : save.players[0].character->carried) {
                CAPTURE(carried.item);
                const auto& item = items.item(static_cast<std::size_t>(carried.item));
                CHECK(carried.spent <= carried.amount * static_cast<int>(item.quantity));
                const bool is_spell =
                    item.category == ItemRecord::ArcaneSpell || item.category == ItemRecord::Crystal ||
                    item.category == ItemRecord::NetherSpell || item.category == ItemRecord::RuneSpell;
                CHECK((!carried.learned || is_spell || item.category == ItemRecord::ClassAbility));
                CHECK(carried.slot.has_value() == is_steam);
            }
        }
    }
}
