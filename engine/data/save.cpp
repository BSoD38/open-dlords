#include "engine/data/save.h"

#include "engine/data/character_id.h"
#include "engine/data/item_table.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/io.h"
#include "engine/formats/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <optional>
#include <ranges>
#include <system_error>
#include <utility>

template <typename T>
struct nlohmann::adl_serializer<std::optional<T>> {
    template <typename Json>
    static void to_json(Json& json, const std::optional<T>& value) {
        json = value ? Json(*value) : Json(nullptr);
    }
    template <typename Json>
    static void from_json(const Json& json, std::optional<T>& value) {
        value = json.is_null() ? std::nullopt : std::optional(json.template get<T>());
    }
};

namespace odl::formats {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Vec3, x, y, z)

template <typename Json>
void to_json(Json& json, const SceneObjectId& id) {
    json = id.value;
}
template <typename Json>
void from_json(const Json& json, SceneObjectId& id) {
    json.get_to(id.value);
}

} // namespace odl::formats

namespace odl::data {

namespace {

using Json = nlohmann::ordered_json;

constexpr std::int32_t seconds_per_hour = 3600;
constexpr std::int32_t hours_per_day = 24;
// Larger than any coordinate in the game world, and small enough that every sum made with it stays in range.
constexpr float farthest_place = 16'777'216.0F;
constexpr std::int32_t version_without_characters = 1;

const char* release_name(bool steam) { return steam ? "steam" : "collectors"; }

bool is_a_place(const formats::Vec3& position, float heading) {
    const auto near_enough = [](float value) { return std::abs(value) <= farthest_place; };
    return near_enough(position.x) && near_enough(position.y) && near_enough(position.z) && near_enough(heading);
}

bool is_somewhere(const Save::Member& member) { return is_a_place(member.position, member.heading); }

bool are_somewhere(const SegmentState& segment) {
    return std::ranges::all_of(segment.levels, [](const LevelState& level) {
        return std::ranges::all_of(level.creatures, [](const CreatureState& creature) {
            return is_a_place(creature.position, creature.heading);
        }) && std::ranges::all_of(level.made, [](const LevelState::Made& made) {
            return is_a_place(made.state.position, made.state.heading);
        }) && std::ranges::all_of(level.dropped, [](const LevelState::Dropped& item) {
            return is_a_place(item.position, item.heading);
        });
    });
}

// Reads an index into a list of `count` elements.
std::size_t one_of(const Json& number, std::size_t count, const char* what) {
    const auto value = number.get<std::size_t>();
    if (value >= count) {
        throw formats::FormatError(std::string("saved game: no ") + what + " has the number " + std::to_string(value));
    }
    return value;
}

} // namespace

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Save::Flag, segment, number, value)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ItemMake::Bonus, kind, amount)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ItemMake, quality, grade, bonuses)

namespace {

template <typename Value>
void write_if_any(Json& json, const char* key, const std::optional<Value>& value) {
    if (value) {
        json[key] = *value;
    }
}

template <typename Value>
void read_if_any(const Json& json, const char* key, std::optional<Value>& value) {
    const auto found = json.find(key);
    value = found != json.end() ? std::optional(found->get<Value>()) : std::nullopt;
}

} // namespace

void to_json(Json& json, const Character::Carried& carried) {
    json["item"] = carried.item;
    json["amount"] = carried.amount;
    json["worn"] = carried.worn;
    write_if_any(json, "condition", carried.condition);
    write_if_any(json, "make", carried.make);
    if (carried.cooldown > 0.0F) {
        json["cooldown"] = carried.cooldown;
    }
}

void from_json(const Json& json, Character::Carried& carried) {
    json.at("item").get_to(carried.item);
    json.at("amount").get_to(carried.amount);
    json.at("worn").get_to(carried.worn);
    read_if_any(json, "condition", carried.condition);
    read_if_any(json, "make", carried.make);
    carried.cooldown = json.value("cooldown", 0.0F);
}

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Character::Topic, word, asked)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Behaviour, mode, stays_awake_in_place, has_target, provoked, ignores,
                                                target, ally, follows)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ScriptState::Wait, next, seconds, greets)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ScriptState::Destination, level, waypoint, position)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ScriptState::Orders, destination, facing, runs, flees, gone, cannot_be_hurt, unseen)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ScriptState::Line, text, overhead)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ScriptState, waits, handlers, greets_within, lets_go_beyond, linked,
                                                left, goes, alone, spoken_to, attacked, said_goodbye, flags,
                                                member_flags, bits, timers, orders, action, talks, holds_topics,
                                                offered, awaits, read, done, asked, keyword, in_parts, replies,
                                                answered, reply, gold, lines, shown_quest)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(CreatureState, object, position, heading, hit_points, action, lies_for,
                                                holds, shield_condition, hides, behaviour, script)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(LevelState::Door, door, position, left)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(LevelState::Waypoint, id, shut)

void to_json(Json& json, const LevelState::Dropped& dropped) {
    json["item"] = dropped.item;
    json["position"] = dropped.position;
    json["heading"] = dropped.heading;
    json["seconds_left"] = dropped.seconds_left;
    json["stars"] = dropped.stars;
    write_if_any(json, "make", dropped.make);
}

void from_json(const Json& json, LevelState::Dropped& dropped) {
    json.at("item").get_to(dropped.item);
    json.at("position").get_to(dropped.position);
    json.at("heading").get_to(dropped.heading);
    json.at("seconds_left").get_to(dropped.seconds_left);
    json.at("stars").get_to(dropped.stars);
    read_if_any(json, "make", dropped.make);
}

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LevelState::Made, monster, flags, number, state, stronger)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LevelState, number, doors, waypoints, creatures, made, broken, taken,
                                                dropped)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Trigger, number, active, last_seen, arguments)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Area, number, active, inside)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Switch, number, on, enabled)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Prop, prop, shown, offset, walks_to, speed)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Occupant, position, creature)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Waiting, trigger, at, actor, seconds_left, door, while_set)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(GivenEncounterTable, level, table)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SegmentState, number, triggers, areas, switches, specials, traps, props,
                                                waiting, woken, encounters_on, encounter_tables, levels)

void to_json(Json& json, const Character& character) {
    if (!character.id.empty()) {
        json["id"] = character.id;
    }
    json["name"] = character.name;
    json["race"] = character.race;
    json["woman"] = character.woman;
    json["classes"] = character.classes;
    auto& heraldries = json["heraldries"] = Json::array();
    for (std::size_t number = 0; number < Character::heraldry_count; ++number) {
        if ((character.heraldries >> number & 1U) != 0) {
            heraldries.push_back(number);
        }
    }
    json["attributes"] = character.attributes;
    auto& skills = json["skills"] = Json::array();
    for (const auto& [skill, level] : character.skills) {
        skills.push_back({{"skill", skill}, {"level", level}});
    }
    auto& practice = json["practice"] = Json::array();
    for (const auto& [skill, points] : character.practice) {
        practice.push_back({{"skill", skill}, {"points", points}});
    }
    json["level"] = character.level;
    json["experience"] = character.experience;
    json["bank"] = character.bank;
    json["points"] = character.points;
    json["attribute_points"] = character.attribute_points;
    json["hit_points"] = character.hit_points;
    json["mana"] = character.mana;
    json["gold"] = character.gold;
    json["under_water_for"] = character.under_water_for;
    json["carried"] = character.carried;
    json["ranged_in_hand"] = character.ranged_in_hand;
    auto& quests = json["quests"] = Json::array();
    for (std::size_t quest = 0; quest < character.quests.size(); ++quest) {
        if (character.quests[quest] != 0) {
            quests.push_back({{"quest", quest}, {"value", character.quests[quest]}});
        }
    }
    auto& acquaintances = json["acquaintances"] = Json::array();
    for (const auto& [script, known] : character.acquaintances) {
        acquaintances.push_back({{"script", script}, {"flags", known.flags}, {"topics", known.topics}});
    }
}

void from_json(const Json& json, Character& character) {
    character = {};
    character.id = json.value("id", "");
    if (!character.id.empty() && !is_character_id(character.id)) {
        throw formats::FormatError("saved game: the id of a character is no UUID");
    }
    json.at("name").get_to(character.name);
    character.race = static_cast<std::uint8_t>(one_of(json.at("race"), CharacterRules::race_count, "race"));
    json.at("woman").get_to(character.woman);
    json.at("classes").get_to(character.classes);
    for (const auto& heraldry : json.at("heraldries")) {
        character.heraldries |= std::uint64_t{1} << one_of(heraldry, Character::heraldry_count, "heraldry");
    }
    json.at("attributes").get_to(character.attributes);
    for (const auto& skill : json.at("skills")) {
        const auto number = one_of(skill.at("skill"), CharacterRules::max_skills, "skill");
        skill.at("level").get_to(character.skills[static_cast<std::uint8_t>(number)]);
    }
    for (const auto& skill : json.value("practice", Json::array())) {
        const auto number = one_of(skill.at("skill"), CharacterRules::max_skills, "skill");
        skill.at("points").get_to(character.practice[static_cast<std::uint8_t>(number)]);
    }
    json.at("level").get_to(character.level);
    json.at("experience").get_to(character.experience);
    character.bank = json.value("bank", 0);
    json.at("points").get_to(character.points);
    json.at("attribute_points").get_to(character.attribute_points);
    json.at("hit_points").get_to(character.hit_points);
    json.at("mana").get_to(character.mana);
    json.at("gold").get_to(character.gold);
    character.under_water_for = std::max(json.value("under_water_for", 0.0F), 0.0F);
    json.at("carried").get_to(character.carried);
    character.ranged_in_hand = json.value("ranged_in_hand", false);
    for (const auto& quest : json.at("quests")) {
        quest.at("value").get_to(character.quests[one_of(quest.at("quest"), Character::quest_count, "quest")]);
    }
    for (const auto& known : json.at("acquaintances")) {
        auto& acquaintance = character.acquaintances[known.at("script").get<std::int32_t>()];
        known.at("flags").get_to(acquaintance.flags);
        known.at("topics").get_to(acquaintance.topics);
    }
}

void to_json(Json& json, const Save::Member& member) {
    json["position"] = member.position;
    json["heading"] = member.heading;
    if (member.character) {
        json["character"] = *member.character;
    }
}

void from_json(const Json& json, Save::Member& member) {
    json.at("position").get_to(member.position);
    json.at("heading").get_to(member.heading);
    member.character.reset();
    if (const auto character = json.find("character"); character != json.end()) {
        member.character = character->get<Character>();
    }
}

namespace {

// Removes the values that equal those of a default-constructed State, which the reader fills in by default.
template <typename State>
void leave_out_the_usual(Json& json, const char* always) {
    auto usual = Json(State());
    usual.erase(always);
    for (const auto& [key, value] : usual.items()) {
        if (json.at(key) == value) {
            json.erase(key);
        }
    }
}

Json json_of(const std::vector<SegmentState>& segments) {
    Json json = segments;
    const auto trim = [](Json& creature, const char* always) {
        if (auto& script = creature.at("script"); !script.is_null()) {
            leave_out_the_usual<ScriptState>(script, "waits");
        }
        leave_out_the_usual<CreatureState>(creature, always);
    };
    for (auto& segment : json) {
        for (auto& level : segment.at("levels")) {
            for (auto& creature : level.at("creatures")) {
                trim(creature, "object");
            }
            for (auto& made : level.at("made")) {
                trim(made.at("state"), "position");
            }
            leave_out_the_usual<LevelState>(level, "number");
        }
        leave_out_the_usual<SegmentState>(segment, "number");
    }
    return json;
}

ItemMake make_of(const formats::SavedGame::Item& item) {
    ItemMake make{item.quality, item.grade, {}};
    for (const auto& [kind, amount] : item.bonuses) {
        if (kind != 0) {
            make.bonuses.push_back({kind, amount});
        }
    }
    return make;
}

// shortcut: heraldries, quests and what characters know of the member are left out, because the reader of the
// original's saved games skips them; read them there once a loaded original game must continue where it was.
Character character_of(const formats::SavedGame::Member& member, bool steam_version) {
    Character character;
    character.name = formats::utf8_of(member.name);
    character.race = static_cast<std::uint8_t>(
        std::clamp<std::int32_t>(member.race, 0, std::int32_t{CharacterRules::race_count} - 1));
    character.woman = member.gender != 0;
    character.classes = member.classes;
    std::ranges::transform(member.attributes, character.attributes.begin(),
                           &formats::SavedGame::Attribute::without_gear);
    character.level = member.level;
    character.experience = member.experience;
    character.bank = member.banked_experience;
    for (std::size_t number = 0; number < member.skills.size(); ++number) {
        const auto& [level, practice] = member.skills[number];
        if (level > 0) {
            character.skills[static_cast<std::uint8_t>(number)] = level;
        }
        if (level > 0 && practice > 0) {
            character.practice[static_cast<std::uint8_t>(number)] = practice;
        }
    }
    character.points = member.skill_points;
    character.attribute_points = member.attribute_points;
    character.hit_points = member.hit_points;
    character.mana = member.mana;
    character.gold = member.gold;
    for (const auto& item : member.items) {
        auto& carried = character.carried.emplace_back();
        carried.item = item.number;
        carried.amount = std::max(item.count, 1);
        carried.worn = (item.flags & formats::SavedGame::Item::worn) != 0;
        // Stackable items have a count. They never wear, and are made as their record says.
        // shortcut: an item that is not stackable and has a count, as a weapon to throw has, is taken for a stack of
        // that many, where the game counts it as one; ask the item table once a loaded game of the original is played
        // on.
        if (item.count > 0) {
            continue;
        }
        carried.condition = item.condition;
        if (steam_version && item.quality != ItemRecord::rolled_quality) {
            carried.make = make_of(item);
        }
    }
    return character;
}

} // namespace

Save Save::parse(std::span<const std::byte> json) {
    try {
        const auto file = Json::parse(std::string_view(reinterpret_cast<const char*>(json.data()), json.size()));
        if (const auto of_the_file = file.at("version").get<std::int32_t>();
            of_the_file != version && of_the_file != version_without_characters) {
            throw formats::FormatError("saved game: version " + std::to_string(of_the_file) +
                                       ", and this program reads version " + std::to_string(version));
        }
        Save save;
        const auto release = file.at("release").get<std::string>();
        save.steam_version = release == release_name(true);
        if (release != release_name(save.steam_version)) {
            throw formats::FormatError("saved game: no release is called " + release);
        }
        save.segment = file.at("segment").get<std::size_t>();
        save.level = file.at("level").get<std::size_t>();
        save.hour = file.at("hour").get<float>();
        save.members = file.at("members").get<std::vector<Member>>();
        save.flags = file.at("flags").get<std::vector<Flag>>();
        save.segments = file.value("segments", std::vector<SegmentState>());
        if (save.members.empty() || !std::ranges::all_of(save.members, is_somewhere)) {
            throw formats::FormatError("saved game: its members are nowhere");
        }
        if (!std::ranges::all_of(save.segments, are_somewhere)) {
            throw formats::FormatError("saved game: a creature or an item is nowhere");
        }
        if (!(save.hour >= 0.0F && save.hour <= static_cast<float>(hours_per_day))) {
            throw formats::FormatError("saved game: an hour that no day has");
        }
        return save;
    } catch (const Json::exception& error) {
        throw formats::FormatError(std::string("saved game: ") + error.what());
    }
}

Save Save::from_original(const formats::SavedGame& game, const SegmentTable& segments) {
    const auto member = std::ranges::find(game.members, game.played, &formats::SavedGame::Member::slot);
    if (member == game.members.end()) {
        throw formats::FormatError("saved game: the member that is played is not in it");
    }
    Save save;
    save.steam_version = game.release == formats::SavedGame::Release::Steam;
    save.segment = static_cast<std::size_t>(game.segment);
    auto position = member->position;
    if (save.segment != 0) {
        const auto& levels = segments.segment(save.segment).levels;
        const auto on = std::ranges::find_if(levels, [&](const SegmentLevel& level) {
            const auto holds = [](float at, std::int32_t origin, std::int32_t low, std::int32_t size) {
                const float cell = at / SegmentLevel::cell_size - static_cast<float>(origin + low);
                return cell >= 0.0F && cell < static_cast<float>(size);
            };
            return holds(position.x, level.x, level.min_x, level.width) &&
                   holds(position.z, level.z, level.min_z, level.depth);
        });
        if (on == levels.end()) {
            throw formats::FormatError("saved game: no level of segment " + std::to_string(game.segment) +
                                       " is where the party is");
        }
        save.level = static_cast<std::size_t>(on - levels.begin()) + 1;
        position.x -= static_cast<float>(on->x) * SegmentLevel::cell_size;
        position.z -= static_cast<float>(on->z) * SegmentLevel::cell_size;
    }
    save.members = {{position, std::fmod(member->heading, float{SegmentArrival::heading_units_per_turn}),
                     character_of(*member, save.steam_version)}};
    if (!is_somewhere(save.members.front())) {
        throw formats::FormatError("saved game: its members are nowhere");
    }
    constexpr auto day = seconds_per_hour * hours_per_day;
    save.hour = static_cast<float>((game.clock % day + day) % day) / static_cast<float>(seconds_per_hour);
    for (std::size_t i = 0; i < game.flags.size(); ++i) {
        if (const auto value = static_cast<std::int8_t>(game.flags[i]); value != 0) {
            save.flags.push_back({static_cast<std::int32_t>(i / formats::SavedGame::flags_per_segment),
                                  static_cast<std::int32_t>(i % formats::SavedGame::flags_per_segment), value});
        }
    }
    return save;
}

Save Save::read(std::span<const std::byte> file, const SegmentTable& segments) {
    return !file.empty() && file.front() == std::byte{'{'} ? parse(file)
                                                           : from_original(formats::SavedGame::parse(file), segments);
}

std::string Save::serialize() const {
    Json file;
    file["version"] = version;
    file["release"] = release_name(steam_version);
    file["segment"] = segment;
    file["level"] = level;
    file["hour"] = hour;
    file["members"] = members;
    file["flags"] = flags;
    file["segments"] = json_of(segments);
    return file.dump(2) + '\n';
}

std::filesystem::path quick_save_of(const std::filesystem::path& folder, std::string_view character_id) {
    return folder / character_id / "quick.json";
}

std::vector<std::filesystem::path> quick_saves_in(const std::filesystem::path& folder) {
    std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> found;
    std::error_code none;
    for (const auto& character : std::filesystem::directory_iterator(folder, none)) {
        const auto id = formats::text_of(character.path().filename());
        const auto file = quick_save_of(folder, id);
        std::error_code error;
        const auto written = std::filesystem::last_write_time(file, error);
        if (is_character_id(id) && !error) {
            found.emplace_back(written, file);
        }
    }
    std::ranges::sort(found, std::greater());
    std::vector<std::filesystem::path> files;
    std::ranges::move(found | std::views::values, std::back_inserter(files));
    return files;
}

} // namespace odl::data
