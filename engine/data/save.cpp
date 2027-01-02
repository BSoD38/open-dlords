#include "engine/data/save.h"

#include "engine/data/character_id.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <optional>
#include <set>
#include <string_view>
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
constexpr float max_coordinate = 16'777'216.0F;
constexpr std::int32_t version_without_characters = 1;
// Before it, `amount` of a crystal and of a rune stone was the number of charges.
constexpr std::int32_t version_with_counted_crystals = 3;
// More than play gives anything, and small enough that the rules can reckon with it.
constexpr double max_time = 1e6;
constexpr std::int32_t max_number = 1'000'000;
// In seconds since 1970. Its nanoseconds still fit in 64 bits.
constexpr std::int64_t max_saved_at = 9'000'000'000;

const char* release_name(bool steam) { return steam ? "steam" : "collectors"; }

bool is_valid_position(const formats::Vec3& position, float heading) {
    const auto near_enough = [](float value) { return std::abs(value) <= max_coordinate; };
    return near_enough(position.x) && near_enough(position.y) && near_enough(position.z) && near_enough(heading);
}

bool is_somewhere(const Save::Player& player) { return is_valid_position(player.position, player.heading); }

bool are_somewhere(const SegmentState& segment) {
    return std::ranges::all_of(segment.spawners, [](const SegmentState::Spawner& spawner) {
        return is_valid_position(spawner.next.position, spawner.next.heading);
    }) && std::ranges::all_of(segment.levels, [](const LevelState& level) {
        return std::ranges::all_of(level.creatures, [](const CreatureState& creature) {
            return is_valid_position(creature.position, creature.heading);
        }) && std::ranges::all_of(level.spawned, [](const LevelState::Spawned& creature) {
            return is_valid_position(creature.state.position, creature.state.heading);
        }) && std::ranges::all_of(level.dropped, [](const LevelState::Dropped& item) {
            return is_valid_position(item.position, item.angles.y) && std::isfinite(item.angles.x) &&
                   std::isfinite(item.angles.z);
        }) && std::ranges::all_of(level.spinners, [](const LevelState::Spinner& spinner) {
            return std::isfinite(spinner.heading) && std::isfinite(spinner.speed) &&
                   std::isfinite(spinner.seconds_left);
        }) && std::isfinite(level.pull_seconds);
    });
}

// Reads an index into a list of `count` elements.
std::size_t checked_index(const Json& number, std::size_t count, const char* what) {
    const auto value = number.get<std::size_t>();
    if (value >= count) {
        throw formats::FormatError(std::string("saved game: no ") + what + " has the number " + std::to_string(value));
    }
    return value;
}

float read_time(const Json& json, const char* key) {
    return static_cast<float>(std::clamp(json.value(key, 0.0), 0.0, max_time));
}

std::int32_t read_number(const Json& json, const char* key, std::int32_t max_value = max_number) {
    return static_cast<std::int32_t>(std::clamp<std::int64_t>(json.value(key, std::int64_t{0}), 0, max_value));
}

// Writes the values that are not 0, each with its index under `index_key`. No key when all are 0.
template <typename Value, std::size_t Count>
void write_sparse(Json& file, const char* key, const char* index_key, const char* value_key,
                  const std::array<Value, Count>& values) {
    for (std::size_t i = 0; i < Count; ++i) {
        if (values[i] != Value{}) {
            file[key].push_back({{index_key, i}, {value_key, values[i]}});
        }
    }
}

template <typename Value, std::size_t Count>
void read_sparse(const Json& file, const char* key, const char* index_key, const char* value_key,
                 std::array<Value, Count>& values) {
    for (const auto& entry : file.value(key, Json::array())) {
        values[checked_index(entry.at(index_key), Count, key)] = entry.at(value_key).template get<Value>();
    }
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
    if (carried.spent > 0) {
        json["spent"] = carried.spent;
    }
    if (carried.recharging > 0.0F) {
        json["recharging"] = carried.recharging;
    }
    if (carried.learned) {
        json["learned"] = true;
    }
    write_if_any(json, "slot", carried.slot);
    if (!carried.identified) {
        json["identified"] = false;
    }
    if (carried.duplicate) {
        json["duplicate"] = true;
    }
}

void from_json(const Json& json, Character::Carried& carried) {
    json.at("item").get_to(carried.item);
    carried.amount = std::clamp(json.at("amount").get<std::int32_t>(), 0, max_number);
    json.at("worn").get_to(carried.worn);
    read_if_any(json, "condition", carried.condition);
    read_if_any(json, "make", carried.make);
    carried.cooldown = read_time(json, "cooldown");
    carried.spent = read_number(json, "spent", std::numeric_limits<std::int32_t>::max());
    carried.recharging = read_time(json, "recharging");
    carried.learned = json.value("learned", false);
    read_if_any(json, "slot", carried.slot);
    carried.identified = json.value("identified", true);
    carried.duplicate = json.value("duplicate", false);
}

void to_json(Json& json, const Character::Fatigue& fatigue) {
    json["points"] = fatigue.points;
    json["clock"] = fatigue.clock;
}

void from_json(const Json& json, Character::Fatigue& fatigue) {
    fatigue = {read_number(json, "points"), read_time(json, "clock")};
}

void to_json(Json& json, const StatusEffects::Given& given) {
    json["status"] = given.status;
    json["left"] = given.left;
}

void from_json(const Json& json, StatusEffects::Given& given) {
    given.status = static_cast<Status>(checked_index(json.at("status"), status_count, "status"));
    given.left = read_time(json, "left");
}

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_ONLY_SERIALIZE(StatusEffects::Burn, left, total_seconds, next, strength, sprite,
                                                  place, size, growth)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_ONLY_SERIALIZE(StatusEffects::Enchantment, spell, left)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_ONLY_SERIALIZE(StatusEffects::Repeated, count, forget_seconds)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_ONLY_SERIALIZE(StatusEffects, statuses, conditions, held, rooted, hold_action,
                                                  poison, next_poison, poison_wanes, diseased, stone, owner,
                                                  owned_seconds, flees, aura, burn, enchantment, holds, frosts)

void from_json(const Json& json, StatusEffects::Burn& burn) {
    burn = {.left = read_time(json, "left"),
            .total_seconds = read_time(json, "total_seconds"),
            .next = read_time(json, "next"),
            .strength = read_number(json, "strength"),
            .sprite = json.at("sprite").get<std::uint8_t>(),
            .place = json.at("place").get<formats::Vec3>(),
            .size = json.at("size").get<float>(),
            .growth = json.at("growth").get<float>()};
    if (!is_valid_position(burn.place, burn.size) || !is_valid_position({}, burn.growth)) {
        throw formats::FormatError("saved game: a fire that is nowhere");
    }
}

void from_json(const Json& json, StatusEffects::Enchantment& enchantment) {
    enchantment = {.spell = json.at("spell").get<std::uint8_t>(), .left = read_time(json, "left")};
}

void from_json(const Json& json, StatusEffects::Repeated& repeated) {
    constexpr std::int32_t max_times = 3;
    repeated = {.count = read_number(json, "count", max_times), .forget_seconds = read_time(json, "forget_seconds")};
}

void from_json(const Json& json, StatusEffects& on) {
    constexpr std::int32_t max_poison = 16;
    on = {};
    on.statuses = json.value("statuses", on.statuses);
    const auto conditions = json.value("conditions", std::array<double, condition_count>{});
    std::ranges::transform(conditions, on.conditions.begin(),
                           [](double left) { return static_cast<float>(std::clamp(left, 0.0, max_time)); });
    on.held = read_time(json, "held");
    on.rooted = read_time(json, "rooted");
    on.hold_action = json.value("hold_action", on.hold_action);
    on.poison = read_number(json, "poison", max_poison);
    on.next_poison = read_time(json, "next_poison");
    on.poison_wanes = read_time(json, "poison_wanes");
    on.diseased = json.value("diseased", false);
    on.stone = json.value("stone", false);
    on.owner = json.value("owner", on.owner);
    on.owned_seconds = read_time(json, "owned_seconds");
    on.flees = read_time(json, "flees");
    on.aura = read_number(json, "aura");
    on.burn = json.value("burn", on.burn);
    on.enchantment = json.value("enchantment", on.enchantment);
    on.holds = json.value("holds", on.holds);
    on.frosts = json.value("frosts", on.frosts);
}

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Character::Topic, word, asked)

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Behaviour, mode, is_stationary, has_target, provoked, ignores,
                                                target, ally, follows)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ScriptState::Wait, next, seconds, greets)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(ScriptState::Destination, level, waypoint, position)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ScriptState::Orders, destination, facing, runs, flees, gone,
                                                cannot_be_hurt, unseen, equipped, collides)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ScriptState::Line, text, overhead, message, kind, number, value)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ScriptState, waits, handlers, greeting_range, goodbye_range, linked,
                                                left, goes, alone, spoken_to, attacked, said_goodbye, flags,
                                                player_flags, bits, timers, orders, action, talks, holds_topics,
                                                offered, withheld, awaits, read, overhead, done, asked, keyword,
                                                in_parts, replies, answered, reply, gold, lines, shown_quest)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(CreatureState, object, position, heading, hit_points, action,
                                                corpse_seconds, holds, shield_condition, weapon_condition,
                                                second_weapon_condition, hides, cannot_be_hurt, flies, behaviour,
                                                script, status_effects)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(LevelState::Door, door, position, left)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(LevelState::Waypoint, id, shut)

void to_json(Json& json, const LevelState::Dropped& dropped) {
    json["item"] = dropped.item;
    json["position"] = dropped.position;
    json["angles"] = dropped.angles;
    json["seconds_left"] = dropped.seconds_left;
    json["stars"] = dropped.stars;
    write_if_any(json, "make", dropped.make);
    if (dropped.held_by != 0) {
        json["held_by"] = dropped.held_by;
    }
    write_if_any(json, "carried", dropped.carried);
}

void from_json(const Json& json, LevelState::Dropped& dropped) {
    json.at("item").get_to(dropped.item);
    json.at("position").get_to(dropped.position);
    // Saved games from before items were attached to props have the heading alone.
    dropped.angles = json.contains("angles") ? json.at("angles").get<formats::Vec3>()
                                             : formats::Vec3{0.0F, json.at("heading").get<float>(), 0.0F};
    json.at("seconds_left").get_to(dropped.seconds_left);
    json.at("stars").get_to(dropped.stars);
    read_if_any(json, "make", dropped.make);
    dropped.held_by = json.value("held_by", 0U);
    read_if_any(json, "carried", dropped.carried);
}

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_ONLY_SERIALIZE(LevelState::Summoned, owner, seconds_left, loyal_seconds)

void from_json(const Json& json, LevelState::Summoned& summoned) {
    summoned.owner = json.value("owner", std::optional<std::uint32_t>());
    summoned.seconds_left = read_time(json, "seconds_left");
    const bool can_break_free = !json.value("loyal_seconds", Json()).is_null();
    summoned.loyal_seconds = can_break_free ? std::optional(read_time(json, "loyal_seconds")) : std::nullopt;
}

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LevelState::Spawned, monster, flags, number, state, stronger, summoned)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LevelState::Spinner, prop, heading, speed, seconds_left, is_open,
                                                is_stopping)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LevelState, number, doors, waypoints, creatures, spawned, broken, taken,
                                                dropped, spinners, thrown_by, pull_seconds)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Trigger, number, active, last_seen, arguments)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Area, number, active, inside)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SegmentState::Switch, number, on, enabled, unlocked)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::RolledTrap, trap, effect, jammed, times_sprung)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Circle, centre, radius, angle, speed, launch_order)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::AddedLight, radius, colour)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SegmentState::Prop, prop, shown, offset, target_offset, speed,
                                                in_place_of, circle, usable, on, light, is_passable, transparency,
                                                fade_target)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Beam, kind, number, from, from_socket, to, to_socket, raised_by)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Occupant, position, creature)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Vulnerability, creature, can_be_hurt)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::AttachedItem, prop, item, held)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::PlacedItem, slot, item, prop, offset, heading, usable)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Chessman, direction, square)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegmentState::Waiting, trigger, at, actor, seconds_left, door, awaited_flag)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(GivenEncounterTable, level, table)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SegmentState::NewCreature, monster, level, position, heading, radius,
                                                spawn_flags, snaps_to_ground, sound)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SegmentState::Spawner, next, area, effect, effect_sound, prop,
                                                effect_height, delay, pause, flag, limit, counts, seconds_left,
                                                effect_shown, spawned, left_in_group, living)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SegmentState, number, triggers, areas, switches, specials, traps,
                                                rolled_traps, props, beams, waiting, woken, vulnerabilities,
                                                attached, encounters_on, encounter_tables, spawners, stops_healing,
                                                placed_items, chessmen, levels)

void to_json(Json& json, const Character& character) {
    if (!character.id.empty()) {
        json["id"] = character.id;
    }
    json["name"] = character.name;
    json["race"] = character.race;
    json["is_female"] = character.is_female;
    const auto& look = character.look;
    json["look"] = {{"skin", look.skin}, {"hair_style", look.hair_style}, {"hair_colour", look.hair_colour}};
    json["is_right_handed"] = character.is_right_handed;
    json["classes"] = character.classes;
    auto& heraldries = json["heraldries"] = Json::array();
    for (std::size_t number = 0; number < Character::heraldry_count; ++number) {
        if ((character.heraldries >> number & 1U) != 0) {
            heraldries.push_back(number);
        }
    }
    if (character.heraldry_offer != 0) {
        json["heraldry_offer"] = character.heraldry_offer;
    }
    json["attributes"] = character.attributes;
    auto& skills = json["skills"] = Json::array();
    for (const auto& [skill, level] : character.skills) {
        skills.push_back({{"skill", skill}, {"level", level}});
    }
    auto& skill_experience = json["skill_experience"] = Json::array();
    for (const auto& [skill, points] : character.skill_experience) {
        skill_experience.push_back({{"skill", skill}, {"points", points}});
    }
    json["level"] = character.level;
    json["experience"] = character.experience;
    json["bank"] = character.bank;
    json["points"] = character.points;
    if (character.relic_awards != 0) {
        json["relic_awards"] = character.relic_awards;
    }
    json["attribute_points"] = character.attribute_points;
    json["hit_points"] = character.hit_points;
    json["mana"] = character.mana;
    if (character.mana_clock > 0.0F) {
        json["mana_clock"] = character.mana_clock;
    }
    json["gold"] = character.gold;
    if (character.status_effects != StatusEffects{}) {
        json["status_effects"] = character.status_effects;
    }
    json["under_water_for"] = character.under_water_for;
    if (character.identify_fatigue.points > 0) {
        json["identify_fatigue"] = character.identify_fatigue;
    }
    if (character.repair_fatigue.points > 0) {
        json["repair_fatigue"] = character.repair_fatigue;
    }
    json["carried"] = character.carried;
    for (std::size_t slot = 0; slot < character.quick_slots.size(); ++slot) {
        if (const auto item = character.quick_slots[slot]; item != 0) {
            json["quick_slots"].push_back({{"slot", slot}, {"item", item}});
        }
    }
    json["ranged_in_hand"] = character.ranged_in_hand;
    if (character.ready_spell != 0) {
        json["ready_spell"] = character.ready_spell;
        json["spell_is_ready"] = character.spell_is_ready;
    }
    auto& quests = json["quests"] = Json::array();
    for (std::size_t quest = 0; quest < character.quests.size(); ++quest) {
        if (character.quests[quest] != 0) {
            quests.push_back({{"quest", quest}, {"value", character.quests[quest]}});
        }
    }
    auto& dialogue_states = json["dialogue_states"] = Json::array();
    for (const auto& [script, known] : character.dialogue_states) {
        dialogue_states.push_back({{"script", script}, {"flags", known.flags}, {"topics", known.topics}});
    }
}

void from_json(const Json& json, Character& character) {
    character = {};
    character.id = json.value("id", "");
    if (!character.id.empty() && !is_character_id(character.id)) {
        throw formats::FormatError("saved game: the id of a character is no UUID");
    }
    json.at("name").get_to(character.name);
    character.race = static_cast<std::uint8_t>(checked_index(json.at("race"), CharacterRules::race_count, "race"));
    json.at("is_female").get_to(character.is_female);
    if (const auto look = json.find("look"); look != json.end()) {
        character.look = {static_cast<std::uint8_t>(checked_index(look->at("skin"), Look::skins, "skin")),
                          static_cast<std::uint8_t>(
                              checked_index(look->at("hair_style"), Look::hair_styles, "hair style")),
                          static_cast<std::uint8_t>(
                              checked_index(look->at("hair_colour"), Look::hair_colours, "hair colour"))};
    }
    character.is_right_handed = json.value("is_right_handed", false);
    json.at("classes").get_to(character.classes);
    for (const auto& heraldry : json.at("heraldries")) {
        character.add_heraldry(checked_index(heraldry, Character::heraldry_count, "heraldry"));
    }
    character.heraldry_offer = read_number(json, "heraldry_offer");
    json.at("attributes").get_to(character.attributes);
    for (const auto& skill : json.at("skills")) {
        const auto number = checked_index(skill.at("skill"), CharacterRules::max_skills, "skill");
        skill.at("level").get_to(character.skills[static_cast<std::uint8_t>(number)]);
    }
    for (const auto& skill : json.value("skill_experience", Json::array())) {
        const auto number = checked_index(skill.at("skill"), CharacterRules::max_skills, "skill");
        skill.at("points").get_to(character.skill_experience[static_cast<std::uint8_t>(number)]);
    }
    json.at("level").get_to(character.level);
    json.at("experience").get_to(character.experience);
    character.bank = json.value("bank", 0);
    json.at("points").get_to(character.points);
    character.relic_awards = read_number(json, "relic_awards");
    json.at("attribute_points").get_to(character.attribute_points);
    json.at("hit_points").get_to(character.hit_points);
    json.at("mana").get_to(character.mana);
    character.mana_clock = read_time(json, "mana_clock");
    json.at("gold").get_to(character.gold);
    character.under_water_for = read_time(json, "under_water_for");
    character.status_effects = json.value("status_effects", StatusEffects{});
    character.identify_fatigue = json.value("identify_fatigue", Character::Fatigue{});
    character.repair_fatigue = json.value("repair_fatigue", Character::Fatigue{});
    json.at("carried").get_to(character.carried);
    for (const auto& slot : json.value("quick_slots", Json::array())) {
        character.quick_slots[checked_index(slot.at("slot"), Character::quick_slot_count, "quick slot")] =
            read_number(slot, "item");
    }
    character.ranged_in_hand = json.value("ranged_in_hand", false);
    character.ready_spell = read_number(json, "ready_spell");
    character.spell_is_ready = json.value("spell_is_ready", false);
    for (const auto& quest : json.at("quests")) {
        quest.at("value").get_to(character.quests[checked_index(quest.at("quest"), Character::quest_count, "quest")]);
    }
    for (const auto& known : json.at("dialogue_states")) {
        auto& dialogue = character.dialogue_states[known.at("script").get<std::int32_t>()];
        known.at("flags").get_to(dialogue.flags);
        known.at("topics").get_to(dialogue.topics);
    }
}

void to_json(Json& json, const Save::Player& player) {
    json["position"] = player.position;
    json["heading"] = player.heading;
    if (player.character) {
        json["character"] = *player.character;
    }
}

void from_json(const Json& json, Save::Player& player) {
    json.at("position").get_to(player.position);
    json.at("heading").get_to(player.heading);
    player.character.reset();
    if (const auto character = json.find("character"); character != json.end()) {
        player.character = character->get<Character>();
    }
}

namespace {

// Removes the values that equal those of a default-constructed State, which the reader fills in by default.
template <typename State>
void omit_defaults(Json& json, const char* always) {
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
            omit_defaults<ScriptState>(script, "waits");
        }
        omit_defaults<CreatureState>(creature, always);
    };
    for (auto& segment : json) {
        for (auto& level : segment.at("levels")) {
            for (auto& creature : level.at("creatures")) {
                trim(creature, "object");
            }
            for (auto& creature : level.at("spawned")) {
                trim(creature.at("state"), "position");
            }
            omit_defaults<LevelState>(level, "number");
        }
        omit_defaults<SegmentState>(segment, "number");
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

// The original counts the charges that are left, where `Carried` counts those that are used.
void set_charges(Character::Carried& carried, const formats::SavedGame::Item& item, const ItemRecord& record,
                 bool steam_version) {
    constexpr std::uint16_t takes_charges = 4;
    const bool fills_up =
        !steam_version && (record.category == ItemRecord::ArcaneSpell || record.category == ItemRecord::Crystal ||
                           record.category == ItemRecord::Rune);
    const bool holds_charges = record.invoke == ItemRecord::by_charges ||
                               (record.category == ItemRecord::Weapon && record.ammunition_kind == takes_charges);
    if (record.quantity == 0 || (!fills_up && !holds_charges)) {
        return;
    }
    const auto quantity = static_cast<std::int32_t>(std::min(record.quantity, 1'000'000U));
    carried.amount = fills_up ? std::clamp(item.condition / quantity, 1, 1000) : 1;
    carried.spent = carried.amount * quantity - std::clamp(item.count, 0, carried.amount * quantity);
    carried.recharging = item.clock > 0.0F && item.clock < record.recharge_seconds ? item.clock : 0.0F;
}

// shortcut: heraldries, quests and what NPCs know of the player are left out, because the reader of the original's
// saved games skips them; read them there once a loaded original game must continue where it was.
Character character_of(const formats::SavedGame::Member& member, const ItemTable& items, bool steam_version) {
    Character character;
    character.name = formats::utf8_of(member.name);
    character.race = static_cast<std::uint8_t>(
        std::clamp<std::int32_t>(member.race, 0, std::int32_t{CharacterRules::race_count} - 1));
    character.is_female = member.gender != 0;
    const Look look{member.skin, member.hair_style, member.hair_colour};
    character.look = look.valid() ? look : Look{};
    character.is_right_handed = member.hand != 0;
    character.classes = member.classes;
    std::ranges::transform(member.attributes, character.attributes.begin(),
                           &formats::SavedGame::Attribute::without_gear);
    character.level = member.level;
    character.experience = member.experience;
    character.bank = member.banked_experience;
    for (std::size_t number = 0; number < member.skills.size(); ++number) {
        const auto& [level, skill_experience] = member.skills[number];
        if (level > 0) {
            character.skills[static_cast<std::uint8_t>(number)] = level;
        }
        if (level > 0 && skill_experience > 0) {
            character.skill_experience[static_cast<std::uint8_t>(number)] = skill_experience;
        }
    }
    character.points = member.skill_points;
    character.relic_awards = std::clamp(member.relic_awards, 0, max_number);
    character.attribute_points = member.attribute_points;
    character.hit_points = member.hit_points;
    character.mana = member.mana;
    character.gold = member.gold;
    const auto fatigue_of = [](const formats::SavedGame::Fatigue& fatigue) {
        return Character::Fatigue{std::clamp(fatigue.points, 0, max_number),
                                  static_cast<float>(std::max(fatigue.clock_ms, 0)) / 1000.0F};
    };
    character.identify_fatigue = fatigue_of(member.identify_fatigue);
    character.repair_fatigue = fatigue_of(member.repair_fatigue);
    for (const auto& item : member.items) {
        auto& carried = character.carried.emplace_back();
        carried.item = item.number;
        carried.worn = (item.flags & formats::SavedGame::Item::worn) != 0;
        if (steam_version) {
            carried.slot = static_cast<std::uint16_t>(item.place);
            carried.learned = PackSlot::is_learned(*carried.slot);
        }
        carried.duplicate = !steam_version && (item.flags & formats::SavedGame::Item::duplicate) != 0;
        carried.cooldown = static_cast<float>(std::max(item.cooldown_ms, 0)) / 1000.0F;
        const auto number = static_cast<std::size_t>(std::max<std::int16_t>(item.number, 0));
        const auto* record = number > 0 && number <= items.count() ? &items.item(number) : nullptr;
        carried.identified = record == nullptr || !record->needs_identifying() ||
                             (item.flags & formats::SavedGame::Item::identified) != 0;
        const bool stackable = record != nullptr ? record->has(ItemRecord::Stackable) : item.count > 0;
        // Stackable items never wear, and are made as their record says.
        if (stackable) {
            // An exhausted Nether mixture stays in the pack.
            const bool can_be_empty =
                !steam_version && record != nullptr && record->category == ItemRecord::NetherSpell;
            carried.amount = std::clamp(item.count, can_be_empty ? 0 : 1, max_number);
        }
        // The original keeps the number of casts that the stones pay for there (`004386c0`).
        if (!steam_version && record != nullptr && record->category == ItemRecord::RuneSpell) {
            carried.amount = 1;
        }
        if (record != nullptr) {
            set_charges(carried, item, *record, steam_version);
        }
        if (stackable) {
            continue;
        }
        carried.condition = item.condition;
        if (steam_version && item.quality != ItemRecord::rolled_quality) {
            carried.make = make_of(item);
        }
    }
    return character;
}

std::array<std::int32_t, Character::quick_slot_count> quick_slots_of(const formats::SavedGame& game,
                                                                     const formats::SavedGame::Member& member,
                                                                     const ItemTable& items) {
    auto slots = member.quick_slots;
    // A key whose place holds another item or none is empty in the original, whatever number it still has.
    for (std::size_t number = 0; number < game.quick_keys.size(); ++number) {
        const auto& key = game.quick_keys[number];
        if (std::ranges::any_of(member.items, [&](const formats::SavedGame::Item& item) {
                return std::cmp_equal(item.place, key.place) && item.number == key.item;
            })) {
            slots[number] = key.item;
        }
    }
    std::ranges::replace_if(
        slots, [&](std::int32_t item) { return item < 0 || static_cast<std::size_t>(item) > items.count(); }, 0);
    return slots;
}

// A saved game can say anything. An item without a slot gets a new one once the game goes on.
void forget_impossible_slots(Save& save) {
    for (auto& player : save.players) {
        if (!player.character) {
            continue;
        }
        std::set<std::uint16_t> taken;
        for (auto& carried : player.character->carried) {
            if (carried.slot && (!save.steam_version || *carried.slot >= PackSlot::Count ||
                                 PackSlot::is_worn(*carried.slot) != carried.worn ||
                                 PackSlot::is_learned(*carried.slot) != carried.learned ||
                                 !taken.insert(*carried.slot).second)) {
                carried.slot.reset();
            }
        }
    }
}

void count_crystals(Save& save, const ItemTable& items) {
    for (auto& player : save.players) {
        if (!player.character) {
            continue;
        }
        for (auto& carried : player.character->carried) {
            const auto number = static_cast<std::size_t>(std::max(carried.item, 0));
            const auto* record = number > 0 && number <= items.count() ? &items.item(number) : nullptr;
            if (record != nullptr &&
                (record->category == ItemRecord::Crystal || record->category == ItemRecord::Rune)) {
                const auto quantity = static_cast<std::int32_t>(std::clamp(record->quantity, 1U, 1'000'000U));
                carried.amount = std::max(carried.amount / quantity, 1);
            }
        }
    }
}

// The keys of older files that have another name now.
constexpr std::array<std::pair<std::string_view, std::string_view>, 19> renamed_keys{{
    {"acquaintances", "dialogue_states"},
    {"afflictions", "status_effects"},
    {"forgotten_in", "forget_seconds"},
    {"greets_within", "greeting_range"},
    {"lets_go_beyond", "goodbye_range"},
    {"lies_for", "corpse_seconds"},
    {"loyal_for", "loyal_seconds"},
    {"made", "spawned"},
    {"member_flags", "player_flags"},
    {"members", "players"},
    {"onto_the_ground", "snaps_to_ground"},
    {"others_before", "launch_order"},
    {"owned_for", "owned_seconds"},
    {"practice", "skill_experience"},
    {"stays_awake_in_place", "is_stationary"},
    {"walks_to", "target_offset"},
    {"while_set", "awaited_flag"},
    {"whole", "total_seconds"},
    {"woman", "is_female"},
}};

void rename_old_keys(Json& json) {
    if (json.is_object()) {
        for (const auto& [old_key, key] : renamed_keys) {
            if (const auto found = json.find(old_key); found != json.end()) {
                auto value = std::move(*found);
                json.erase(found);
                json[key] = std::move(value);
            }
        }
    }
    if (json.is_structured()) {
        for (auto& part : json) {
            rename_old_keys(part);
        }
    }
}

} // namespace

Save Save::parse(std::span<const std::byte> json, const ItemTable* items) {
    try {
        auto file = Json::parse(std::string_view(reinterpret_cast<const char*>(json.data()), json.size()));
        rename_old_keys(file);
        const auto file_version = file.at("version").get<std::int32_t>();
        if (file_version < version_without_characters || file_version > version) {
            throw SaveVersionError("saved game: version " + std::to_string(file_version) +
                                   ", and this program reads version " + std::to_string(version));
        }
        Save save;
        const auto release = file.at("release").get<std::string>();
        save.steam_version = release == release_name(true);
        if (release != release_name(save.steam_version)) {
            throw formats::FormatError("saved game: no release is called " + release);
        }
        save.name = file.value("name", "");
        save.saved_at = std::chrono::sys_seconds(
            std::chrono::seconds(std::clamp(file.value("saved_at", std::int64_t{0}), std::int64_t{0}, max_saved_at)));
        save.segment = file.at("segment").get<std::size_t>();
        save.level = file.at("level").get<std::size_t>();
        save.day = std::clamp(file.value("day", 1), 1, max_number);
        save.hour = file.at("hour").get<float>();
        save.players = file.at("players").get<std::vector<Player>>();
        save.flags = file.at("flags").get<std::vector<Flag>>();
        read_sparse(file, "npc_bits", "script", "bits", save.script_state.npc_bits);
        read_sparse(file, "global_flags", "number", "value", save.script_state.global_flags);
        for (auto& timers = save.script_state.timers; const auto& timer : file.value("world_timers", Json::array())) {
            timers[checked_index(timer.at("number"), timers.size(), "world_timers")] = read_time(timer, "seconds");
        }
        save.segments = file.value("segments", std::vector<SegmentState>());
        if (save.players.empty() || !std::ranges::all_of(save.players, is_somewhere)) {
            throw formats::FormatError("saved game: its players are nowhere");
        }
        if (!std::ranges::all_of(save.segments, are_somewhere)) {
            throw formats::FormatError("saved game: a creature or an item is nowhere");
        }
        if (!(save.hour >= 0.0F && save.hour <= static_cast<float>(hours_per_day))) {
            throw formats::FormatError("saved game: an hour that no day has");
        }
        if (file_version < version_with_counted_crystals && items != nullptr) {
            count_crystals(save, *items);
        }
        forget_impossible_slots(save);
        return save;
    } catch (const Json::exception& error) {
        throw formats::FormatError(std::string("saved game: ") + error.what());
    }
}

Save Save::from_original(const formats::SavedGame& game, const SegmentTable& segments, const ItemTable& items) {
    const auto member = std::ranges::find(game.members, game.played, &formats::SavedGame::Member::slot);
    if (member == game.members.end()) {
        throw formats::FormatError("saved game: the player that is played is not in it");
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
                                       " is where the player is");
        }
        save.level = static_cast<std::size_t>(on - levels.begin()) + 1;
        position.x -= static_cast<float>(on->x) * SegmentLevel::cell_size;
        position.z -= static_cast<float>(on->z) * SegmentLevel::cell_size;
    }
    save.players = {{position, std::fmod(member->heading, float{SegmentArrival::heading_units_per_turn}),
                     character_of(*member, items, save.steam_version)}};
    save.players.front().character->quick_slots = quick_slots_of(game, *member, items);
    if (!is_somewhere(save.players.front())) {
        throw formats::FormatError("saved game: its players are nowhere");
    }
    constexpr auto day = seconds_per_hour * hours_per_day;
    save.day = std::max(game.clock / day, 0) + 1;
    save.hour = static_cast<float>((game.clock % day + day) % day) / static_cast<float>(seconds_per_hour);
    for (std::size_t i = 0; i < game.flags.size(); ++i) {
        if (const auto value = static_cast<std::int8_t>(game.flags[i]); value != 0) {
            save.flags.push_back({static_cast<std::int32_t>(i / formats::SavedGame::flags_per_segment),
                                  static_cast<std::int32_t>(i % formats::SavedGame::flags_per_segment), value});
        }
    }
    save.script_state.npc_bits = game.character_bits;
    save.script_state.global_flags = game.global_flags;
    std::ranges::transform(game.timers_ms, save.script_state.timers.begin(),
                           [](std::int32_t ms) { return static_cast<float>(std::max(ms, 0)) / 1000.0F; });
    forget_impossible_slots(save);
    return save;
}

Save Save::read(std::span<const std::byte> file, const SegmentTable& segments, const ItemTable& items) {
    return !file.empty() && file.front() == std::byte{'{'}
               ? parse(file, &items)
               : from_original(formats::SavedGame::parse(file), segments, items);
}

std::string Save::serialize() const {
    Json file;
    file["version"] = version;
    file["release"] = release_name(steam_version);
    file["name"] = name;
    file["saved_at"] = saved_at.time_since_epoch().count();
    file["segment"] = segment;
    file["level"] = level;
    file["day"] = day;
    file["hour"] = hour;
    file["players"] = players;
    file["flags"] = flags;
    write_sparse(file, "npc_bits", "script", "bits", script_state.npc_bits);
    write_sparse(file, "global_flags", "number", "value", script_state.global_flags);
    write_sparse(file, "world_timers", "number", "seconds", script_state.timers);
    // Last, so that a list of saved games can stop reading before them.
    file["segments"] = json_of(segments);
    return file.dump(2) + '\n';
}

} // namespace odl::data
