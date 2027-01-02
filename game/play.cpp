#include "play.h"
#include "rulesets.h"

#include "engine/camera/perspective.h"
#include "engine/data/character_id.h"
#include "engine/platform/window.h"
#include "engine/render/model_renderer.h"
#include "engine/rules/combat.h"
#include "engine/rules/lock_attempt.h"
#include "engine/rules/quest_log.h"
#include "engine/rules/quick_slots.h"
#include "engine/rules/steam_rules.h"
#include "engine/scene/view.h"
#include "engine/simulation/collision.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <iterator>
#include <numbers>
#include <stdexcept>
#include <utility>

using namespace odl;
using formats::Vec3;
using simulation::Notice;
using simulation::SceneEvents;

namespace {

constexpr float level_units_per_world_unit = 1.0F / level::world_units_per_level_unit;
constexpr float near_plane = 32.0F;
constexpr float level_far_plane = 960000.0F;
// The maximum distance to search for a floor below a waypoint or an arrival.
constexpr float max_floor_distance = 4096.0F;
constexpr std::size_t blocks_per_frame = 4;
constexpr float turn = 2.0F * std::numbers::pi_v<float>;

float radians(float units) { return units * turn / data::SegmentArrival::heading_units_per_turn; }

struct Arrival {
    Vec3 feet;
    float heading = 0;
};

// The player's arrival point in the level's segment, if it lies on this level.
std::optional<Arrival> arrival_on(const assets::Level& level, const data::SegmentTable& segments) {
    const auto arrival = level.place ? segments.segment(level.place->segment).arrival_by(0) : std::nullopt;
    if (!arrival || level.bsp.models.empty()) {
        return std::nullopt;
    }
    const Vec3 feet{static_cast<float>(arrival->x - level.x), static_cast<float>(arrival->y),
                    static_cast<float>(arrival->z - level.z)};
    const auto& [low, high] = std::pair(level.bsp.models.front().mins, level.bsp.models.front().maxs);
    const auto at = feet * level_units_per_world_unit;
    const bool inside = at.x >= low.x && at.x <= high.x && at.z >= low.z && at.z <= high.z;
    return inside ? std::optional(Arrival{feet, static_cast<float>(arrival->heading)}) : std::nullopt;
}

// In some levels, the first waypoints are outside the walls and have no links.
Arrival first_linked_waypoint(const assets::Level& level) {
    for (const auto& waypoint : level.navigation.nodes) {
        const auto link = std::ranges::find_if(
            waypoint.links, [](std::int16_t to) { return to != formats::LevelNavigation::none; });
        if (link != waypoint.links.end()) {
            const auto offset = level.navigation.nodes[static_cast<std::size_t>(*link)].position - waypoint.position;
            return {waypoint.position * level::world_units_per_level_unit,
                    std::atan2(offset.x, offset.z) / turn * data::SegmentArrival::heading_units_per_turn};
        }
    }
    throw std::runtime_error(level.name + " has nowhere to start");
}

Arrival overworld_arrival(const data::SegmentTable& segments) {
    const auto arrival = segments.segment(scene::OverworldScene::segment).arrival_by(0);
    if (!arrival) {
        throw std::runtime_error("the player arrives nowhere on the overworld");
    }
    return {{static_cast<float>(arrival->x), 0.0F, static_cast<float>(arrival->z)},
            static_cast<float>(arrival->heading)};
}

level::PlayerOutfit dress_of(const data::Character& character, const data::ItemTable& items) {
    level::PlayerOutfit dress{character.race, character.is_female, character.look, {},
                              rules::holds_ranged_weapon(character, items), character.is_right_handed};
    for (const auto& carried : character.carried) {
        if (carried.worn && carried.item > 0) {
            dress.worn.push_back(static_cast<std::uint16_t>(carried.item));
        }
    }
    return dress;
}

} // namespace

Play::Play(const render::Device& device, VkRenderPass render_pass, const Game& game, const Start& start)
    : device_(device), render_pass_(render_pass), game_(game),
      blocked_doors_try_again_(start.blocked_doors_try_again), first_hour_(start.hour), hour_(start.hour),
      steam_version_(game.install.is_steam_version()),
      inventory_(steam_version_, game.tables.items), growth_(steam_version_, game.tables.character_rules),
      spell_book_(steam_version_, game.tables.items, game.tables.spells),
      random_encounters_(start.random_encounters), monster_difficulty_(start.monster_difficulty), rules_(start.rules),
      no_random_encounters_(start.no_random_encounters), speech_files_(game.install) {
    const auto& segments = game.tables.segments;
    character_ = new_character({.name = "Adventurer"});
    if (start.save) {
        load(*start.save);
    } else if (start.level) {
        enter(game.levels.load(game.levels.find(*start.level)));
        const auto arrival = arrival_on(level_->level(), segments);
        const auto [feet, heading] = arrival ? *arrival : first_linked_waypoint(level_->level());
        stand({feet, heading}, true);
    } else {
        enter_overworld();
        const auto [feet, heading] = overworld_arrival(segments);
        stand({feet, heading}, true);
    }
}

data::Character Play::new_character(const rules::Choice& choice) {
    auto character =
        rules::new_character(game_.tables.character_rules, game_.tables.items, steam_version_, choice, random_);
    spell_book_.learn_kit_spells(character);
    return character;
}

bool Play::level_up() {
    const int gained = growth_.level_up(character_);
    if (gained <= 0) {
        return false;
    }
    const auto spells = spell_book_.learn_level_spells(character_);
    // The Collector's Edition tells of no new level.
    for (int level = character_.level - gained + 1; steam_version_ && level <= character_.level; ++level) {
        notices_.push_back({.kind = Notice::Kind::Level, .amount = level});
        notices_.push_back({.kind = Notice::Kind::BonusPoints, .amount = rules::steam::attribute_points_per_level});
        notices_.push_back({.kind = Notice::Kind::SkillPoints, .amount = rules::steam::skill_points_per_level});
    }
    if (steam_version_) {
        constexpr std::int32_t new_level = 34;
        sounds_.push_back({.number = new_level, .from = player().movement.feet(), .creature = level::player_number});
    }
    for (const auto spell : spells) {
        notices_.push_back({.kind = Notice::Kind::NewSpell, .item = {.item = spell}});
        notices_.push_back({.kind = Notice::Kind::Item, .item = {.item = spell}});
    }
    return true;
}

std::int32_t Play::max_hit_points() const { return rules::CombatRules(steam_version_).max_hit_points(character_); }

std::int32_t Play::max_mana() const { return rules::CombatRules(steam_version_).max_mana(character_); }

std::int32_t Play::max_breath() const {
    rules::CombatRules rules(steam_version_);
    rules.set_survival_rules(is_steam_ruled(data::RuleGroup::Survival));
    return rules.max_breath(character_);
}

std::int32_t Play::breath() const { return std::max(max_breath() - player().breath_spent(), 0); }

SceneEvents* Play::events() {
    if (level_ == nullptr) {
        return overworld_->events();
    }
    return logic_ ? logic_->events() : nullptr;
}

const data::SegmentState* Play::state_of(std::size_t segment) const {
    const auto found = std::ranges::find(segments_, segment, &data::SegmentState::number);
    return found != segments_.end() ? &*found : nullptr;
}

const data::LevelState* Play::state_of(const assets::LevelPlace& place) const {
    const auto* segment = state_of(place.segment);
    if (segment == nullptr) {
        return nullptr;
    }
    const auto found = std::ranges::find(segment->levels, place.number, &data::LevelState::number);
    return found != segment->levels.end() ? &*found : nullptr;
}

std::optional<assets::LevelPlace> Play::player_place() const {
    return level_ != nullptr ? level_->level().place : assets::LevelPlace{scene::OverworldScene::segment, 0};
}

std::vector<data::SegmentState> Play::segments_now() const {
    auto all = segments_;
    const auto place = player_place();
    if (!place) {
        return all;
    }
    auto was = std::ranges::find(all, place->segment, &data::SegmentState::number);
    if (was == all.end()) {
        was = all.insert(was, data::SegmentState{});
    }
    const auto* events = level_ == nullptr ? overworld_->events() : logic_ ? logic_->events() : nullptr;
    auto now = events != nullptr ? events->state() : data::SegmentState{};
    now.number = place->segment;
    now.levels = std::move(was->levels);
    const auto keep = [&](data::LevelState level) {
        std::erase_if(now.levels, [&](const data::LevelState& each) { return each.number == level.number; });
        now.levels.push_back(std::move(level));
    };
    if (level_ == nullptr) {
        keep(overworld_->simulation()->state());
    }
    for (const auto& [number, scene] : levels_) {
        keep(scene->simulation().state());
    }
    *was = std::move(now);
    return all;
}

void Play::enter(assets::Level level) {
    if (level.place && !logic_) {
        logic_ = std::make_unique<scene::SegmentLogic>(game_.install, level.place->segment, &flags_,
                                                       state_of(level.place->segment));
    }
    const auto* state = level.place ? state_of(*level.place) : nullptr;
    auto& scene = levels_[level.place ? level.place->number : 0];
    scene = std::make_unique<scene::LevelScene>(device_, render_pass_, game_.install, &game_.tables, &game_.models,
                                                monster_difficulty_);
    scene->hour = hour_;
    scene->load(std::move(level), 0.0F, logic_.get(), state);
    set_up(scene->simulation());
    level_ = scene.get();
}

void Play::enter_overworld() {
    overworld_.emplace(device_, render_pass_, game_.install, game_.tables, &game_.models, true, &flags_,
                       state_of(scene::OverworldScene::segment), monster_difficulty_);
    if (overworld_->simulation() == nullptr) {
        throw std::runtime_error("the overworld needs the game's props and monsters");
    }
    overworld_->hour = hour_;
    set_up(*overworld_->simulation());
}

bool Play::is_steam_ruled(data::RuleGroup group) const {
    return rules_of(group, rules_, game_.version(), game_.other_version.has_value()) == data::GameVersion::Steam;
}

void Play::set_rules(data::RuleChoice rules) {
    const bool steam_locks = is_steam_ruled(data::RuleGroup::Locks);
    rules_ = std::move(rules);
    if (is_steam_ruled(data::RuleGroup::Locks) != steam_locks) {
        leave_lock();
    }
    for (const auto& [number, scene] : levels_) {
        set_up(scene->simulation());
    }
    if (overworld_) {
        set_up(*overworld_->simulation());
    }
}

void Play::set_up(simulation::Simulation& simulation) {
    simulation.set_blocked_doors_try_again(blocked_doors_try_again_);
    simulation.set_rulesets({.steam_movement = is_steam_ruled(data::RuleGroup::Movement),
                             .steam_survival = is_steam_ruled(data::RuleGroup::Survival),
                             .steam_healing = is_steam_ruled(data::RuleGroup::Healing),
                             .steam_locks = is_steam_ruled(data::RuleGroup::Locks),
                             .steam_loot = is_steam_ruled(data::RuleGroup::Loot)});
    const bool steam_encounters = is_steam_ruled(data::RuleGroup::Encounters);
    const auto& tables = steam_version_ && !steam_encounters ? game_.other_version->tables : game_.tables;
    simulation.set_encounter_rules(rules::Encounters(steam_encounters, random_encounters_, monster_difficulty_),
                                   &tables.encounters);
    simulation.set_encounter_clock(encounter_clock_);
}

void Play::stand(Spot spot, bool snaps_to_ground) {
    end_search();
    leave_lock();
    moon_bridge_.reset();
    if (level_ == nullptr) {
        // The props that can be stood on are loaded with their terrain blocks.
        overworld_->load_whole_view({spot.feet.x, spot.feet.y, spot.feet.z});
    }
    if (const auto floor = !spot.swims && (snaps_to_ground || level_ == nullptr)
                               ? simulation::floor_near(simulation().paths(), spot.feet, 0.0F, max_floor_distance)
                               : std::nullopt) {
        spot.feet.y = floor->height;
    } else if (level_ == nullptr && !spot.swims) {
        spot.feet.y = static_cast<float>(overworld_->land().height_at(spot.feet.x, spot.feet.z));
    }
    if (auto* player = simulation().player()) {
        player->movement.set_position(spot.feet);
        player->movement.face(spot.heading);
        dress_player();
    } else {
        const auto body_type = data::player_body_type(character_.race, character_.is_female);
        const auto style = weapon_stance();
        const auto dress = dress_of(character_, game_.tables.items);
        if (level_ != nullptr) {
            level_->set_player(body_type, spot.feet, spot.heading, style, dress);
        } else {
            overworld_->set_player(body_type, spot.feet, spot.heading, style, dress);
        }
    }
    simulation().player()->character = &character_;
    talking_.reset();
    talk_.reset();
    spoken_lines_.clear_overhead();
    camera_.jump();
    follow(0.0F, false);
}

void Play::leave_statuses_behind() {
    if (!steam_version_) {
        character_.status_effects.statuses.clear();
    }
}

std::uint8_t Play::weapon_stance() const {
    return rules::weapon_stance(character_, game_.tables.items, rules::CombatRules(steam_version_).skills().kung_fu);
}

const level::PlayerOutfit* Play::shown_dress() const {
    return level_ != nullptr ? level_->player_outfit() : overworld_->player_outfit();
}

void Play::dress_player() {
    const auto style = weapon_stance();
    const auto dress = dress_of(character_, game_.tables.items);
    if (level_ != nullptr) {
        level_->dress_player(style, dress);
    } else {
        overworld_->dress_player(style, dress);
    }
}

bool Play::put_on(std::size_t place, rules::Inventory::Hand hand) {
    return !player().dead() && inventory_.put_on(character_, place, hand);
}

void Play::take_off(std::size_t place) {
    if (!player().dead()) {
        inventory_.take_off(character_, place);
    }
}

bool Play::move_item(std::uint16_t from, std::uint16_t to) {
    return !player().dead() && inventory_.move(character_, from, to);
}

void Play::use_item(std::size_t place) { simulation().use_item(place); }

bool Play::identify(std::size_t place) { return !player().dead() && inventory_.identify(character_, place, random_); }

bool Play::mend(std::size_t place) { return !player().dead() && inventory_.mend(character_, place); }

rules::Inventory::KitMend Play::mend_with_kit(std::size_t kit, std::size_t place) {
    return player().dead() ? rules::Inventory::KitMend::Failed
                           : inventory_.mend_with_kit(character_, kit, place, growth_, random_);
}

rules::Refusal Play::cast(std::size_t place) {
    if (place >= character_.carried.size()) {
        return rules::Refusal::NoCharge;
    }
    last_cast_ = character_.carried[place].item;
    face_view();
    return simulation().cast(place);
}

rules::Refusal Play::cast_again() {
    auto refusal = rules::Refusal::None;
    for (const auto& entry : spells()) {
        if (character_.carried[entry.place].item != last_cast_) {
            continue;
        }
        if (entry.refusal == rules::Refusal::None) {
            return cast(entry.place);
        }
        refusal = entry.refusal;
    }
    return refusal;
}

rules::Refusal Play::use_or_cast(std::size_t place) {
    constexpr std::uint16_t charge = 142;
    const auto& carried = character_.carried[place];
    const auto* spell = spell_book_.spell_of(carried);
    // Steam `00453d80`.
    if (steam_version_ && spell != nullptr && spell->number == charge &&
        !simulation().caster_state().has_any_target) {
        return rules::Refusal::NeedsTarget;
    }
    // Steam `0044c050`: a player that rolls or climbs uses nothing.
    if (steam_version_ && player().movement.is_immovable()) {
        return rules::Refusal::Busy;
    }
    const auto& item = game_.tables.items.item(static_cast<std::size_t>(carried.item));
    const auto use_effect = item.use_effect;
    if (spell != nullptr) {
        if (!steam_version_ && use_effect == data::ItemRecord::AttackSpell) {
            return make_ready(place);
        }
        constexpr std::array<std::uint16_t, 3> weapon_spells{29, 39, 40};
        const bool clears_ready_spell = use_effect == data::ItemRecord::EnchantHeldWeapon ||
                                        std::ranges::find(weapon_spells, spell->number) !=
                                                   weapon_spells.end();
        const auto refusal = cast(place);
        if (refusal == rules::Refusal::None && clears_ready_spell) {
            character_.spell_is_ready = false;
        }
        return refusal;
    }
    if (use_effect == 0 && item.invoke != data::ItemRecord::as_horn) {
        return rules::Refusal::None;
    }
    const auto now = simulation().caster_state();
    if (!now.busy && !inventory_.can_use(character_, place)) {
        return rules::Refusal::NoCharge;
    }
    if (!now.busy && now.on_cooldown) {
        return rules::Refusal::OnCooldown;
    }
    return simulation().use_item(place) ? rules::Refusal::None : rules::Refusal::Busy;
}

// 1.5C `00424070`: it takes no charge and asks for none.
rules::Refusal Play::make_ready(std::size_t place) {
    const auto number = character_.carried[place].item;
    const auto now = simulation().caster_state();
    if (player().dead()) {
        return rules::Refusal::Dead;
    }
    if (now.held) {
        return rules::Refusal::Held;
    }
    if (now.busy) {
        return rules::Refusal::Busy;
    }
    if (now.silenced && rules::school_of(game_.tables.items.item(static_cast<std::size_t>(number)))) {
        return rules::Refusal::Silenced;
    }
    character_.ready_spell = number;
    character_.spell_is_ready = true;
    return rules::Refusal::None;
}

std::optional<std::size_t> Play::ready_spell_index() const {
    return rules::quick_item_index(character_, character_.ready_spell, game_.tables.items, steam_version_);
}

// 1.5C `00443e00`.
void Play::toggle_ready_spell() {
    if (steam_version_) {
        return;
    }
    if (character_.spell_is_ready) {
        is_swapping_weapons_ = true;
        return;
    }
    const auto& items = game_.tables.items;
    std::optional<std::size_t> place = ready_spell_index();
    for (std::size_t slot = 0; !place && slot < rules::quick_slot_count(steam_version_); ++slot) {
        const auto item = rules::item_on_quick_slot(character_, slot, items, steam_version_);
        if (item != 0 && items.item(static_cast<std::size_t>(item)).use_effect == data::ItemRecord::AttackSpell) {
            place = rules::quick_slot_index(character_, slot, items, steam_version_);
        }
    }
    if (place) {
        pressed_item_ = character_.carried[*place].item;
    }
}

void Play::press_quick_slot(std::size_t slot) {
    const auto item = rules::item_on_quick_slot(character_, slot, game_.tables.items, steam_version_);
    if (item != 0) {
        pressed_item_ = item;
    }
}

rules::Refusal Play::use_pressed_quick_slot() {
    using enum rules::Refusal;
    if (std::exchange(is_casting_ready_spell_, false)) {
        const auto ready = ready_spell_index();
        return ready ? cast(*ready) : NoCharge;
    }
    const auto& items = game_.tables.items;
    const auto item = std::exchange(pressed_item_, 0);
    const auto place = rules::quick_item_index(character_, item, items, steam_version_);
    if (!place) {
        return None;
    }
    if (!steam_version_) {
        const auto refusal = use_or_cast(*place);
        // 1.5C `0049a4a0`: the press waits.
        if (refusal == Busy || refusal == Held) {
            pressed_item_ = item;
        }
        return refusal;
    }
    // Steam `004f9ed0`: a spell of the book whose target is out of reach fails without a sound.
    const auto number = static_cast<std::size_t>(character_.carried[*place].item);
    const bool is_book_spell = rules::school_of(items.item(number)).has_value();
    const auto refusal = use_or_cast(*place);
    return refusal == OutOfReach && is_book_spell ? None : refusal;
}

bool Play::put_on_quick_slot(std::size_t slot, std::size_t place) {
    return rules::put_on_quick_slot(character_, slot, place, game_.tables.items, steam_version_);
}

void Play::mix(const data::SpellRecipe& recipe, int amount) {
    if (!player().dead()) {
        spell_book_.mix(character_, recipe, amount);
    }
}

void Play::learn(std::size_t place) {
    if (player().dead() || place >= character_.carried.size()) {
        return;
    }
    auto spell = character_.carried[place];
    if (spell_book_.learn_from(character_, place)) {
        notices_.push_back({.kind = Notice::Kind::NewSpell, .item = std::move(spell)});
    }
}

void Play::swap_weapons() { is_swapping_weapons_ = true; }

void Play::teleport_player(const SceneEvents::Teleport& teleport) {
    const float heading = player().movement.heading();
    const auto place = level_ != nullptr ? level_->level().place : std::nullopt;
    if (place && teleport.level > 0 && static_cast<std::size_t>(teleport.level) != place->number) {
        const auto number = static_cast<std::size_t>(teleport.level);
        if (const auto visited_level = levels_.find(number); visited_level != levels_.end()) {
            simulation().end_casts();
            level_ = visited_level->second.get();
        } else {
            try {
                auto next = game_.levels.load(assets::LevelPlace{place->segment, number});
                simulation().end_casts();
                enter(std::move(next));
            } catch (const std::exception& error) {
                game_.install.report("an event leads to level " + std::to_string(number) + ": " + error.what());
                return;
            }
        }
        leave_statuses_behind();
        // A level that the player has been on before keeps the target that it had there.
        simulation().clear_target();
    }
    stand({teleport.position, heading}, teleport.snaps_to_ground);
}

void Play::change_segment(std::optional<assets::Level> level) {
    level_ = nullptr;
    levels_.clear();
    logic_.reset();
    overworld_.reset();
    if (level) {
        enter(std::move(*level));
    } else {
        enter_overworld();
    }
}

void Play::restart() {
    if (level_ == nullptr) {
        overworld_->set_difficulty(monster_difficulty_);
        overworld_->restart(state_of(scene::OverworldScene::segment));
        overworld_->hour = hour_;
        set_up(*overworld_->simulation());
        return;
    }
    const auto place = *level_->level().place;
    std::erase_if(levels_, [&](const auto& level) { return level.second.get() != level_; });
    auto logic = std::make_unique<scene::SegmentLogic>(game_.install, place.segment, &flags_, state_of(place.segment));
    level_->set_difficulty(monster_difficulty_);
    level_->restart(logic.get(), state_of(place));
    logic_ = std::move(logic);
    level_->hour = hour_;
    set_up(level_->simulation());
}

void Play::travel(const SceneEvents::SegmentChange& change) {
    const auto& segments = game_.tables.segments.segments;
    const auto segment = static_cast<std::size_t>(change.segment);
    const float heading = player().movement.heading();
    std::optional<assets::Level> level;
    if (segment != scene::OverworldScene::segment) {
        const auto levels = change.segment > 0 && segment < segments.size() ? segments[segment].levels.size() : 0;
        const auto requested_level = static_cast<std::size_t>(std::max(change.level, 0));
        try {
            const bool exists = requested_level >= 1 && requested_level <= levels;
            level = game_.levels.load(assets::LevelPlace{segment, exists ? requested_level : 1});
        } catch (const std::exception& error) {
            game_.install.report("an event leads to segment " + std::to_string(change.segment) + ": " + error.what());
            return;
        }
    }
    if (on_segment_exit_) {
        on_segment_exit_();
    }
    segments_ = segments_now();
    // The game takes the creatures spawned in mid-play away when the player leaves their segment, but for the kinds
    // that stay (1.5C `00531460`).
    const auto place = player_place();
    const auto left = std::ranges::find(segments_, place ? place->segment : 0, &data::SegmentState::number);
    if (place && left != segments_.end()) {
        left->stops_healing = false;
    }
    if (place && left != segments_.end() && game_.tables.monsters) {
        const auto& monsters = *game_.tables.monsters;
        for (auto& saved_level : left->levels) {
            std::erase_if(saved_level.spawned, [&](const data::LevelState::Spawned& creature) {
                return creature.monster == 0 || creature.monster > monsters.count() ||
                       (formats::MonsterRecord::parse(monsters.record(creature.monster)).flags &
                        formats::MonsterRecord::Stays) == 0;
            });
        }
    }
    change_segment(std::move(level));
    leave_statuses_behind();
    stand({change.position, heading}, true);
    if (auto* there = events(); there != nullptr && change.turned) {
        there->turn_switch(*change.turned, change.on);
    }
}

data::Save Play::save() {
    if (player().dead()) {
        throw std::runtime_error("a dead player cannot save the game");
    }
    data::Save save;
    save.steam_version = steam_version_;
    if (level_ != nullptr) {
        const auto& place = level_->level().place;
        if (!place) {
            throw std::runtime_error("the game cannot be saved in this level");
        }
        save.segment = place->segment;
        save.level = place->number;
    }
    save.day = day_;
    save.hour = hour_;
    if (character_.id.empty()) {
        character_.id = data::new_character_id();
    }
    save.players = {{player().movement.feet(), player().movement.heading(), character_}};
    for (std::int32_t segment = 0; segment < std::int32_t{simulation::WorldFlags::segments}; ++segment) {
        for (std::int32_t flag = 0; flag < std::int32_t{formats::scene_state_count}; ++flag) {
            if (const auto value = flags_.get(segment, flag); value != 0) {
                save.flags.push_back({segment, flag, value});
            }
        }
    }
    save.script_state = flags_.script_state;
    save.segments = segments_now();
    return save;
}

void Play::load(const data::Save& save) {
    if (save.steam_version != steam_version_) {
        throw data::SaveVersionError("the saved game is of the other version of the game");
    }
    const auto& saved = save.players.front();
    auto character = saved.character ? *saved.character : new_character({.name = "Adventurer"});
    const assets::LevelPlace place{save.segment, save.level};
    // The scenes keep the models of the body type that they have been made with.
    const bool stays = (level_ != nullptr || overworld_) && player_place() == place &&
                       data::player_body_type(character.race, character.is_female) == player().body_type();
    std::optional<assets::Level> level;
    if (!stays && place != assets::LevelPlace{scene::OverworldScene::segment, 0}) {
        level = game_.levels.load(place);
    }
    ++loads_;
    flags_ = {};
    for (const auto& flag : save.flags) {
        flags_.set(flag.segment, flag.number, flag.value);
    }
    flags_.script_state = save.script_state;
    segments_ = save.segments;
    day_ = save.day;
    hour_ = save.hour;
    is_swapping_weapons_ = false;
    pressed_item_ = 0;
    is_casting_ready_spell_ = false;
    last_cast_ = 0;
    encounter_clock_ = {};
    camera_ = {};
    notices_.clear();
    hit_reports_.clear();
    sounds_.clear();
    shown_quest_.reset();
    shown_text_.reset();
    spoken_lines_.silence();
    said_.clear();
    character_ = std::move(character);
    bonus_points_.reset();
    if (stays) {
        restart();
    } else {
        change_segment(std::move(level));
    }
    const bool swims = std::as_const(*this).simulation().paths().liquid_at(saved.position) == simulation::Liquid::Water;
    stand({saved.position, saved.heading, swims}, true);
}

void Play::play_as(data::Character character) {
    auto here = save();
    here.players.front().character = std::move(character);
    here.segments.clear();
    load(here);
}

void Play::begin_game(const rules::Choice& choice) {
    const auto [feet, heading] = overworld_arrival(game_.tables.segments);
    data::Save first;
    first.steam_version = steam_version_;
    first.hour = first_hour_;
    first.players = {{feet, heading, new_character(choice)}};
    load(first);
}

std::vector<std::uint8_t> Play::offered_heraldries() const {
    const auto rank = character_.heraldry_offer;
    return rank > 0 ? rules::offered_heraldries(character_, rank) : std::vector<std::uint8_t>{};
}

void Play::take_heraldry(std::uint8_t number) {
    character_.add_heraldry(number);
    character_.heraldry_offer = 0;
}

std::vector<std::uint8_t> Play::open_quest_log() {
    const auto listed = [&] {
        constexpr std::int32_t hides_quest_68 = 3;
        return rules::listed_quests(character_, flags_.get(0, hides_quest_68) != 0, steam_version_);
    };
    // In Steam a quest that ends now is still in the log this time.
    const auto before = listed();
    rules::settle_log_quests(character_);
    return steam_version_ ? before : listed();
}

float Play::scene_units() const { return level_ != nullptr ? level_units_per_world_unit : 1.0F; }

glm::dvec3 Play::camera_position() const {
    const auto position = camera_.position() * scene_units();
    return {position.x, position.y, position.z};
}

void Play::follow(float seconds, bool is_camera_held) {
    const auto& movement = player().movement;
    using Motion = simulation::PlayerMovement::Motion;
    const camera::Followed whom{movement.drawn_feet(),
                                movement.body().height,
                                movement.heading(),
                                movement.pitch(),
                                movement.motion() == Motion::Walks || movement.motion() == Motion::Runs,
                                movement.is_airborne()};
    const auto barriers = level_ != nullptr ? level_->barriers() : overworld_->barriers();
    camera_.update(seconds, whom, barriers, is_camera_held);
    const bool under_water = barriers.under_water({whom.feet.x, whom.feet.y + whom.height, whom.feet.z});
    (level_ != nullptr ? level_->under_water : overworld_->under_water) = under_water;
}

std::optional<float> Play::view_heading() const {
    if (!camera_.handling().orbits || !player().can_turn()) {
        return std::nullopt;
    }
    constexpr float heading_turn = simulation::heading_units_per_turn;
    const float swing = std::remainder(camera_.swung(), heading_turn);
    return std::fmod(player().movement.heading() + swing + heading_turn, heading_turn);
}

void Play::face_view() {
    if (const auto heading = view_heading()) {
        simulation().player()->movement.face(*heading);
        camera_.swing(-camera_.swung());
    }
}

void Play::advance(float seconds, const Controls::Input& input) {
    if (is_behind_page_) {
        seconds = 0.0F;
    }
    auto steering = input.steering;
    camera_.set_handling(input.handling);
    if (input.handling.orbits) {
        camera_.swing(std::exchange(steering.turn, 0.0F));
        const bool moves = steering.forward || steering.back || steering.left || steering.right || steering.jumps;
        const bool fights = steering.strikes || steering.is_strike_held || steering.blocks;
        if ((moves || fights) && !input.is_camera_held) {
            face_view();
        }
    }
    // With no enemy ahead (1.5C `00443af0`) or no target (Steam `0044bf70`), the attack goes to a breakable prop there.
    if (steering.strikes && !player().to_target().foe) {
        const auto prop = simulation().interaction_target(player().movement.heading()).prop;
        if (prop && simulation().can_break(*prop)) {
            use(*prop);
            steering.strikes = false;
        }
    }
    if (steering.strikes && character_.spell_is_ready) {
        is_casting_ready_spell_ = true;
        steering.strikes = false;
    }
    // 1.5C `00419060`.
    if (is_swapping_weapons_ && player().can_use_items()) {
        if (!std::exchange(character_.spell_is_ready, false)) {
            inventory_.swap_weapons(character_);
        }
        is_swapping_weapons_ = false;
    }
    rules::clear_gone_quick_slots(character_, game_.tables.items, steam_version_);
    simulation().set_steering(steering);
    simulation().set_damage_stops_healing(input.damage_stops_healing);
    simulation().set_goblin_mage_footsteps(input.goblin_mage_footsteps);
    simulation().set_attacks_break_props(input.attacks_break_props);
    // The conversations of the Collector's Edition and the locks of both versions run as pages do (1.5C `0043e300`,
    // `0043f9c0`, Steam `004530d0`), but leave the random encounters alone. The page of the Moon Bridge pauses these
    // too (1.5C `004ecf40`, Steam `0050cf00`).
    simulation().hold_creatures(lock_ || moon_bridge_ || (talk_ && !is_steam_ruled(data::RuleGroup::Conversation)));
    simulation().pause_encounters(no_random_encounters_ || moon_bridge_);
    if (level_ != nullptr) {
        level_->advance(seconds, camera_position(), std::nullopt);
    } else {
        overworld_->advance(seconds, camera_position(), std::nullopt);
        overworld_->stream(camera_position(), blocks_per_frame);
    }
    std::ranges::move(simulation().take_sounds(), std::back_inserter(sounds_));
    std::ranges::move(simulation().take_notices(), std::back_inserter(notices_));
    hit_reports_ = simulation().take_hit_reports();
    if (steam_version_) {
        level_up();
    }
    dress_player();
    listen(seconds);
    // Steam `004530d0` shuts its screen once the player is no longer well.
    const bool turned_to_stone = lock_ && lock_->attempt.is_steam_version() && character_.status_effects.stone;
    if (lock_ && (player().dead() || turned_to_stone)) {
        leave_lock();
    } else if (lock_) {
        const bool is_by_player = !lock_->attempt.automatic();
        conclude_lock(lock_->attempt.advance(seconds, random_), is_by_player);
    }
    advance_moon_bridge(seconds);
    if (searched() == nullptr) {
        end_search();
    }
    if (auto* here = events()) {
        if (const auto teleport = here->take_player_teleport()) {
            teleport_player(*teleport);
        }
        if (const auto change = here->take_segment_change()) {
            travel(*change);
        }
    }
    camera_.zoom(input.zoom);
    camera_.swing(input.swing);
    follow(seconds, input.is_camera_held);
}

void Play::listen(float seconds) {
    constexpr std::size_t max_said = 128;
    talking_.reset();
    talk_.reset();
    const auto actors = simulation().actors();
    for (std::size_t i = 0; i < actors.size(); ++i) {
        auto* script = actors[i].life.script();
        if (script == nullptr) {
            continue;
        }
        const auto kind = actors[i].creature.kind;
        if (const auto quest = script->take_shown_quest()) {
            shown_quest_ = quest;
        }
        for (const auto& keyword : script->take_unknown_keywords()) {
            if (reported_keywords_.emplace(script->number(), keyword).second) {
                game_.install.report("script " + std::to_string(script->number()) + " uses " + keyword +
                                     ", which the engine does not do yet");
            }
        }
        for (auto& line : script->take_lines()) {
            using Kind = simulation::NpcScript::Line::Kind;
            if (line.kind == Kind::Cleared) {
                said_.clear();
                continue;
            }
            if (!line.overhead) {
                said_.push_back({line, kind});
            }
            if (line.kind != Kind::Npc) {
                continue;
            }
            const auto recording = line.message ? speech_files_.find(script->number(), *line.message) : std::nullopt;
            spoken_lines_.say({i, script->number(), std::move(line.text), line.overhead, recording});
        }
        // The script has taken back its oldest lines, or goes on from those that are over.
        spoken_lines_.keep_overhead(i, script->overhead_lines());
        while (script->overhead_lines() > spoken_lines_.overhead_of(i)) {
            script->end_overhead_line();
        }
        // 1.5C `0044d5c0`: the script goes on from a message at once, and waits at a question.
        script->read_on();
        if (!talking_ && script->is_in_conversation()) {
            talking_ = i;
            talk_ = Talk{i, kind, script->topics(character_), {script->replies().begin(), script->replies().end()}};
        }
    }
    while (said_.size() > max_said) {
        said_.pop_front();
    }
    spoken_lines_.advance(seconds, talking_.has_value());
    // Steam `00453d80`.
    if (is_steam_conversation() &&
        length(actors[*talking_].creature.position - player().movement.feet()) > talking()->conversation_range()) {
        end_talk();
    }
}

bool Play::is_steam_conversation() const {
    const auto* script = talking_ ? simulation().actors()[*talking_].life.script() : nullptr;
    return script != nullptr && script->talks() && is_steam_ruled(data::RuleGroup::Conversation);
}

simulation::NpcScript* Play::talking() { return talking_ ? simulation().actors()[*talking_].life.script() : nullptr; }

void Play::ask(const std::string& topic) {
    if (auto* script = talking()) {
        spoken_lines_.cut_off_conversation(*talking_);
        script->ask(topic);
    }
}

void Play::answer(std::size_t reply) {
    if (auto* script = talking()) {
        spoken_lines_.cut_off_conversation(*talking_);
        script->answer(reply);
    }
}

void Play::end_talk() {
    if (auto* script = talking()) {
        spoken_lines_.cut_off_conversation(*talking_);
        script->leave(is_steam_ruled(data::RuleGroup::Conversation));
    }
}

std::vector<Play::OverheadText> Play::overhead_texts() const {
    std::vector<OverheadText> texts;
    if (const auto* line = spoken_lines_.overhead()) {
        if (const auto& actor = simulation().actors()[line->speaker]; actor.is_seen()) {
            texts.push_back({actor.creature.position + Vec3{0.0F, actor.life.body_height(), 0.0F}, line->text});
        }
    }
    return texts;
}

simulation::Simulation::Interactable Play::interaction_target() const {
    return simulation().interaction_target(view_heading().value_or(player().movement.heading()));
}

void Play::cycle_target() {
    simulation().cycle_target(view_heading().value_or(player().movement.heading()));
}

void Play::use(std::uint32_t prop) {
    if (level_ != nullptr) {
        level_->use(prop);
    } else {
        overworld_->use(prop);
    }
    if (const auto at = simulation().take_attempt()) {
        lock_.emplace(*at, odl::rules::LockAttempt(is_steam_ruled(data::RuleGroup::Locks),
                                                   odl::rules::LockAttempt::skills(steam_version_), character_,
                                                   at->effect, at->level, at->jammed, game_.tables.scene_rules,
                                                   random_));
        simulation().player()->set_working_at_prop(true);
    }
    if (const auto bridge = simulation().take_moon_bridge()) {
        moon_bridge_.emplace(game_.tables.scene_rules.moon_bridges, *bridge, character_);
    }
}

void Play::leave_lock() {
    lock_.reset();
    if (auto* player = simulation().player()) {
        player->set_working_at_prop(false);
    }
}

void Play::conclude_lock(std::optional<odl::rules::LockAttempt::Outcome> outcome, bool is_by_player) {
    if (outcome) {
        simulation().conclude(lock_->at, *outcome, is_by_player ? lock_->helper : 0);
    }
    if (lock_->attempt.ended()) {
        leave_lock();
    }
}

void Play::choose_for_lock(std::optional<std::size_t> place) {
    if (!lock_ || lock_->attempt.running() || lock_->attempt.ended()) {
        return;
    }
    const auto& items = game_.tables.items;
    const auto number = place && *place < character_.carried.size() ? character_.carried[*place].item : 0;
    const bool known = number > 0 && static_cast<std::size_t>(number) <= items.count();
    const auto* item = known ? &items.item(static_cast<std::size_t>(number)) : nullptr;
    const bool helps = item != nullptr && rules::LockAttempt::is_lockpick(*item);
    lock_->helper = helps ? number : 0;
    lock_->attempt.choose(helps ? item : nullptr);
}

void Play::start_lock() {
    if (lock_) {
        lock_->attempt.start();
    }
}

void Play::bash_lock() {
    if (lock_) {
        conclude_lock(lock_->attempt.bash(random_), false);
    }
}

void Play::pick_symbol(std::size_t index) {
    if (lock_) {
        conclude_lock(lock_->attempt.pick(index, random_), true);
    }
}

void Play::use_interaction_target() {
    face_view();
    const auto [prop, item, creature] = interaction_target();
    if (prop) {
        use(*prop);
    } else if (item) {
        // 1.5C `0042a810`, Steam `004365b0`.
        const auto picked_up = simulation().items().find(*item)->ground_item.item;
        if (const auto text = game_.tables.items.item(picked_up).pickup_text;
            simulation().pick_up(*item) && text != 0) {
            shown_text_ = text;
        }
    } else if (!creature) {
        return;
    } else if (auto& actor = simulation().actors()[*creature]; !actor.life.dead()) {
        // Steam `00453920`: to use somebody ends the conversation, and begins no new one with the same character.
        const bool ends_conversation = is_steam_conversation();
        if (ends_conversation) {
            end_talk();
        }
        if (!ends_conversation || talking_ != creature) {
            actor.life.script()->speak({.distance = 0.0F, .in_sight = true});
        }
    } else if (std::exchange(searched_, creature) == creature) {
        take_all_from_corpse();
    }
}

const simulation::Actor* Play::searched() const {
    const auto actors = simulation().actors();
    return searched_ && actors[*searched_].can_be_searched() && !player().dead() ? &actors[*searched_] : nullptr;
}

void Play::take_from_corpse(std::size_t which) {
    if (searched_) {
        simulation().take_from(simulation().actors()[*searched_], which);
    }
}

void Play::take_all_from_corpse() {
    // The body has no rows once the last item is taken.
    for (std::size_t row = 0; searched() != nullptr && row < searched()->holds.size(); ++row) {
        take_from_corpse(row);
    }
}

void Play::move_doors() { simulation().open_doors(!simulation().doors().are_open()); }

scene::Camera Play::view(float aspect) const {
    const float far_plane = level_ != nullptr ? level_far_plane : static_cast<float>(overworld_->view_distance);
    const auto ahead = camera_.ahead();
    return {render::ModelRenderer::perspective(
                camera::vertical_field_of_view(steam_version_ ? camera::steam_zoom : camera::collectors_zoom, aspect),
                aspect, near_plane * scene_units(), far_plane * scene_units()) *
                glm::lookAtLH(glm::vec3(0.0F), glm::vec3(ahead.x, ahead.y, ahead.z), glm::vec3(0.0F, 1.0F, 0.0F)),
            camera_position()};
}

std::optional<glm::vec2> Play::on_screen(const Vec3& place, float aspect) const {
    const auto camera = view(aspect);
    const auto from_camera = glm::dvec3(place.x, place.y, place.z) * static_cast<double>(scene_units()) - camera.position;
    const auto clip = camera.view_projection * glm::vec4(glm::vec3(from_camera), 1.0F);
    if (clip.w <= 0.0F || std::abs(clip.x) > clip.w || std::abs(clip.y) > clip.w) {
        return std::nullopt;
    }
    return glm::vec2(clip.x, clip.y) / clip.w * 0.5F + 0.5F;
}

simulation::Simulation::Interactable Play::mouse_pick(glm::vec2 place, float aspect) const {
    // Steam `0075665c`.
    constexpr float depth = 65536.0F;
    const auto there = glm::inverse(view(aspect).view_projection) * glm::vec4(place * 2.0F - 1.0F, 0.5F, 1.0F);
    const auto along = glm::normalize(glm::vec3(there) / there.w) * depth;
    const auto& from = camera_.position();
    return simulation().mouse_pick(from, from + Vec3{along.x, along.y, along.z});
}

bool Play::is_kept_secret(const simulation::NpcScript& script) const {
    constexpr std::int32_t secret_script = 88;
    constexpr std::int32_t revealed_flag = 6;
    return script.number() == secret_script && flags_.get(0, revealed_flag) == 0;
}

// 1.5C `00442700`, Steam `0044b450`.
const simulation::Actor* Play::target_cone_actor() const {
    const auto& here = simulation();
    if (!target_cone_shown_ || player().dead()) {
        return nullptr;
    }
    if (steam_version_) {
        return here.target();
    }
    constexpr std::uint16_t melee = 0;
    const auto* weapon = rules::weapon_in_hand(character_, game_.tables.items);
    if (weapon != nullptr && weapon->kind == melee && !character_.spell_is_ready) {
        constexpr float reach = 16384.0F;
        const auto met = here.nearest_creature_within(reach);
        if (met && here.actors()[*met].life.behaviour().provoked) {
            return &here.actors()[*met];
        }
    }
    if (const auto* foe = here.target()) {
        return foe;
    }
    const auto ahead = interaction_target().creature;
    const auto* script = ahead ? here.actors()[*ahead].life.script() : nullptr;
    const bool is_marked = script != nullptr && !here.actors()[*ahead].life.dead() && !is_kept_secret(*script);
    return is_marked ? &here.actors()[*ahead] : nullptr;
}

void Play::draw(VkCommandBuffer commands, VkExtent2D extent) {
    if (auto* effects = level_ != nullptr ? level_->effects() : &overworld_->effects()) {
        const auto* whom = target_cone_actor();
        effects->point_at(whom != nullptr ? std::optional(whom->creature.position +
                                                          Vec3{0.0F, whom->life.body_height(), 0.0F})
                                          : std::nullopt);
    }
    const auto camera = view(platform::aspect(extent));
    const auto& movement = player().movement;
    const scene::LightBearer bearer{movement.drawn_feet() * scene_units(), radians(movement.heading())};
    if (level_ != nullptr) {
        level_->draw(commands, extent, camera, bearer);
    } else {
        overworld_->draw(commands, extent, camera, bearer);
    }
}

bool Play::draws(std::uint32_t creature) const {
    return level_ != nullptr ? level_->draws(creature) : overworld_->draws(creature);
}

void Play::draw_portrait(VkCommandBuffer commands, VkExtent2D extent, const scene::TakePortrait& take,
                         std::uint32_t of) {
    if (level_ != nullptr) {
        level_->draw_portrait(commands, extent, take, of);
    } else {
        overworld_->draw_portrait(commands, extent, take, of);
    }
}

render::Colour Play::clear_colour() const {
    return scene::clear_colour(level_ != nullptr ? level_->fog() : std::optional(overworld_->fog(camera_position())));
}
