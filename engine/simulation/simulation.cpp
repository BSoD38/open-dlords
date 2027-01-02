#include "engine/simulation/simulation.h"

#include "engine/level/floor.h"
#include "engine/level/props.h"
#include "engine/model/world_transform.h"
#include "engine/rules/inventory.h"
#include "engine/rules/item_quality.h"
#include "engine/rules/kill_quests.h"
#include "engine/simulation/collision.h"
#include "engine/simulation/hit_effects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <numbers>
#include <utility>

namespace odl::simulation {

namespace {

using formats::Vec3;

constexpr float max_time_step = 1.0F / 30.0F;
// The time between updates of the collision shapes of moving props.
constexpr float time_between_moves_of_props = 0.1F;
// How far below a position the ground is searched for.
constexpr float max_ground_distance = 4096.0F;

// Kinds of weapon.
constexpr std::uint16_t thrown_weapon = 1;
constexpr std::uint16_t bow = 2;
constexpr std::uint16_t magic_weapon = 3;

// The obstacle blocks of the props: one for all the props of a level that never move, and one for each prop that
// does. The overworld scene numbers the blocks of its own props from 0, and from 0x80000000.
constexpr std::uint32_t still_props = 0;
constexpr std::uint32_t block_of(std::size_t moving) { return static_cast<std::uint32_t>(moving) | 0x40000000U; }
// How long before now a prop is turned that was on already when it was added, so that it is found at rest.
constexpr double long_ago = 60.0;

Vec3 raised(const Vec3& place, float by) { return {place.x, place.y + by, place.z}; }

// The items that are attached to the bones of a creature.
std::vector<std::uint16_t> attached_to(const level::Creature& creature) {
    std::vector<std::uint16_t> attached;
    for (const auto& gear : creature.gear) {
        if (gear.socket && gear.item != 0) {
            attached.push_back(gear.item);
        }
    }
    return attached;
}

// For the items of a corpse, where 0 is the place of one that is taken.
void clear_once_empty(std::vector<std::uint16_t>& items) {
    if (std::ranges::all_of(items, [](std::uint16_t item) { return item == 0; })) {
        items.clear();
    }
}

} // namespace

Simulation::Simulation(const formats::LevelBsp& bsp, const formats::LevelNavigation& navigation,
                       level::MovingDoors doors, std::uint32_t number, WorldFlags& flags, SceneEvents* events)
    : flags_(&flags), events_(events), level_(static_cast<std::int32_t>(number)), doors_(std::move(doors)),
      paths_(bsp, navigation, obstacles_) {
    paths_.open_doors(doors_.are_open());
    obstacles_.set_doors(doors_.placements());
}

Simulation::Simulation(GroundUnder ground, UnderWater under_water, WorldFlags& flags, SceneEvents* events)
    : flags_(&flags), events_(events), paths_(std::move(ground), std::move(under_water), obstacles_) {}

void Simulation::resume(data::LevelState state) {
    for (const auto& door : state.doors) {
        doors_.put(door);
    }
    obstacles_.set_doors(doors_.placements());
    for (const auto& [id, shut] : state.waypoints) {
        paths_.shut_door_at(id, shut);
    }
    if (events_ != nullptr) {
        for (auto& sent : events_->take_doors_under_way(id_of(0).level())) {
            const auto was = std::ranges::find(state.doors, sent.door.record(), &data::LevelState::Door::door);
            if (was != state.doors.end() && was->left) {
                sent.max_distance = was->left;
            }
            send(sent);
        }
    }
    if (items_ != nullptr && item_models_ != nullptr) {
        ground_items_.resume(state, *items_, *item_models_);
    }
    remembered_ = std::move(state.creatures);
    remembered_broken_ = std::move(state.broken);
    spinners_ = std::move(state.spinners);
    thrown_by_ = state.thrown_by;
    pull_seconds_ = state.pull_seconds;
    remembered_spawned_ = std::move(state.spawned);
    for (const auto& spawned : remembered_spawned_) {
        // A saved game can say anything. An encounter adds a few tenths.
        spawned_[spawned.number] = {spawned.flags, std::clamp(spawned.stronger, 0, 100), false, false,
                                    spawned.summoned};
        next_spawned_ = std::max(next_spawned_, spawned.number + 1);
        spawns_.push_back(
            {spawned.monster, spawned.state.position, {0.0F, spawned.state.heading, 0.0F}, spawned.flags,
             spawned.number});
    }
}

void Simulation::settle(double now) {
    for (const auto object : std::exchange(remembered_broken_, {})) {
        if (can_break(object)) {
            find_turning_prop(id_of(object))->turn(true, now - long_ago);
        }
    }
    if (events_ != nullptr) {
        apply_event_outcome(now - long_ago);
        move_solids(0.0F, now);
    }
}

data::LevelState Simulation::state() const {
    data::LevelState state;
    state.number = id_of(0).level();
    state.doors = doors_.state();
    state.waypoints = paths_.changed_waypoints();
    for (const auto& actor : actors_) {
        if (actor.creature.object != 0) {
            state.creatures.push_back(actor.state());
        }
        const auto spawned = spawned_.find(actor.creature.number);
        if (spawned != spawned_.end() && !actor.life.dead() && !actor.life.gone()) {
            state.spawned.push_back({actor.creature.kind, spawned->second.spawn_flags, actor.creature.number,
                                  actor.state(), spawned->second.stronger, spawned->second.summoned});
        }
    }
    for (const auto& prop : props_) {
        if (prop.broken()) {
            state.broken.push_back(prop.prop().object);
        }
    }
    state.broken.insert(state.broken.end(), remembered_broken_.begin(), remembered_broken_.end());
    state.spinners = spinners_;
    state.thrown_by = thrown_by_;
    state.pull_seconds = pull_seconds_;
    ground_items_.put_into(state);
    return state;
}

std::optional<std::size_t> Simulation::add_creature(const level::Creature& creature, const formats::MonsterRecord& kind,
                                                    std::optional<NpcScript> script, const data::ActionTable& actions,
                                                    const data::ItemRecord* weapon) {
    if (creature.dead) {
        dead_.insert(creature.object);
    }
    if (!acts(creature)) {
        return std::nullopt;
    }
    auto& actor = actors_.emplace_back(creature, kind, std::move(script), actions);
    const auto spawned = spawned_.find(creature.number);
    if (combat_rules_) {
        actor.arm(*combat_rules_, kind, weapon, *items_, spawned != spawned_.end() ? spawned->second.stronger : 0,
                  spells_);
    }
    actor.set_steam_loot(rulesets_.steam_loot);
    const auto was = std::ranges::find(remembered_, creature.object, &data::CreatureState::object);
    if (was != remembered_.end() && creature.object != 0) {
        actor.resume(*was);
    }
    if (spawned != spawned_.end()) {
        spawned->second.stays = (kind.flags & formats::MonsterRecord::Stays) != 0;
        spawned->second.bystander = (kind.flags & formats::MonsterRecord::Bystander) != 0;
        if (spawned->second.summoned) {
            // 1.5C `00429dc0`, `0042ac30`.
            actor.life.set_steal_chance(0, false);
        }
        const auto saved = std::ranges::find(remembered_spawned_, creature.number, &data::LevelState::Spawned::number);
        if (saved != remembered_spawned_.end()) {
            actor.resume(saved->state);
        } else if (spawned->second.summoned) {
            start_summoned(actor, *spawned->second.summoned);
        } else {
            actor.life.notice();
        }
    }
    std::erase_if(actor.holds, [&](std::uint16_t item) { return items_ == nullptr || item > items_->count(); });
    clear_once_empty(actor.holds);
    actor.add_to_obstacles(obstacles_);
    return actors_.size() - 1;
}

Simulation::StandingProp Simulation::standing(const ModelledProp& made) {
    const bool is_container = (made.kind.flags & formats::PropRecord::Container) != 0;
    StandingProp prop{.kind = made.prop.kind,
                      .flags = made.kind.flags,
                      .position = made.prop.position,
                      .heading = made.prop.angles.y,
                      .radius = made.kind.radius,
                      .sound = made.kind.sound,
                      .middle = made.kind.middle(),
                      .seen_middle = made.kind.middle(),
                      .usable = !made.prop.unusable,
                      .is_front_only = made.prop.is_front_only || is_container,
                      .used_unseen = made.prop.used_unseen,
                      .drawable = made.model.drawable,
                      .transform = made.prop.transform};
    // 1.5C `00494140`, Steam `004a9700`.
    if (made.kind.emitter > 0) {
        if (const auto sphere = level::bounding_sphere_of(*made.model.drawable, made.model.drawable->initial_pose(),
                                                          made.prop.transform)) {
            prop.seen_middle = sphere->radius * level::world_units_per_level_unit;
        }
    }
    if (const auto bone = made.model.drawable->bone_of("GemBase")) {
        prop.gem_base = model::multiply(made.model.drawable->initial_pose().bones[*bone], made.prop.transform);
    }
    prop.emit_base = level::bone_world_position(*made.model.drawable, made.model.drawable->initial_pose(),
                                                made.prop.transform, "EmitBase");
    return prop;
}

void Simulation::tell_events_of(const ModelledProp& made, ActiveProp& prop) {
    // The Great Tower's door is made at a transparency of 255 (1.5C `0050e7e0`, Steam `00533980`).
    constexpr std::uint16_t great_tower_door = 359;
    const auto id = id_of(made.prop.object);
    if (events_ == nullptr) {
        return;
    }
    if (made.prop.kind == great_tower_door) {
        events_->set_made_transparency(id, SceneEvents::not_drawn);
    }
    if (events_->transparency(id) != 0.0F) {
        changed_props_.push_back(made.prop.object);
    }
    prop.set_passable(events_->is_passable(id));
}

float Simulation::prop_transparency(std::uint32_t object) const {
    return events_ != nullptr ? events_->transparency(id_of(object)) : 0.0F;
}

bool Simulation::is_prop_passable(std::uint32_t object) const {
    return events_ != nullptr && events_->is_passable(id_of(object));
}

std::vector<std::size_t> Simulation::add_props(std::span<const ModelledProp> props) {
    std::vector<std::size_t> indices;
    std::vector<SolidProp> still;
    const auto movable = events_ != nullptr ? events_->moving_objects() : std::set<std::uint32_t>();
    for (std::size_t i = 0; i < props.size(); ++i) {
        const auto& [placed, kind, model, second_model] = props[i];
        standing_props_[placed.object] = standing(props[i]);
        place_prop(placed.object, placed.position);
        ActiveProp prop(props[i]);
        tell_events_of(props[i], prop);
        auto solid = prop.solid(0.0);
        const bool is_moving_obstacle = solid && !solid->body && props[i].model.loops();
        if (!prop.can_turn() && !is_moving_obstacle && !movable.contains(id_of(placed.object).value)) {
            if (solid) {
                still.push_back(std::move(*solid));
            }
            continue;
        }
        if (solid) {
            obstacles_.set_props(block_of(props_.size()), {std::move(*solid)});
        }
        props_.push_back(std::move(prop));
        indices.push_back(i);
    }
    obstacles_.set_props(still_props, std::move(still));
    return indices;
}

bool Simulation::add_prop(const ModelledProp& made, double now) {
    const auto object = made.prop.object;
    const bool is_container = (made.kind.flags & formats::PropRecord::Container) != 0;
    standing_props_[object] = standing(made);
    ActiveProp prop(made);
    tell_events_of(made, prop);
    const bool turns = prop.can_turn();
    if (turns) {
        const bool broken = std::erase(remembered_broken_, object) != 0 && prop.can_break();
        if (broken || (events_ != nullptr && events_->has_turned_on(id_of(object), is_container))) {
            prop.turn(true, now - long_ago);
        }
        if (auto solid = prop.solid(now)) {
            obstacles_.set_props(block_of(props_.size()), {std::move(*solid)});
        }
        props_.push_back(std::move(prop));
    }
    if (events_ != nullptr) {
        sync_with_events(id_of(object), now);
    }
    return turns;
}

void Simulation::add_items(std::span<const level::GroundItem> items) {
    ground_items_.place(items);
    for (const auto& item : items) {
        if (item.object != 0) {
            place_prop(item.object, item.position);
        }
    }
}

formats::SceneObjectId Simulation::id_of(std::uint32_t object) const {
    const auto level = level_ == overworld_level ? 0U : static_cast<std::uint32_t>(level_);
    return {level * formats::SceneObjectId::ids_per_level + object};
}

void Simulation::place_prop(std::uint32_t object, const formats::Vec3& position) {
    if (events_ != nullptr) {
        events_->place_prop(id_of(object), position);
    }
}

formats::Vec3 Simulation::prop_offset(std::uint32_t object) const {
    return events_ != nullptr ? events_->prop_offset(id_of(object)) : formats::Vec3{};
}

bool Simulation::circles(std::uint32_t object) const {
    return object != 0 && events_ != nullptr && events_->circle_of(id_of(object)) != nullptr;
}

void Simulation::set_player(PlayerCharacter player) {
    player_ = std::move(player);
    player_->movement.set_steam_movement(rulesets_.steam_movement);
    obstacles_.set_creature(level::player_number, player_->movement.body(), player_->movement.feet());
}

void Simulation::set_rulesets(const Rulesets& rulesets) {
    if (player_ && rulesets.steam_healing != rulesets_.steam_healing) {
        player_->healing_clock = 0.0F;
    }
    rulesets_ = rulesets;
    // `set_steam_movement` sets the pitch anew.
    if (player_ && player_->movement.is_steam_version() != rulesets_.steam_movement) {
        player_->movement.set_steam_movement(rulesets_.steam_movement);
    }
    if (combat_rules_) {
        combat_rules_->set_survival_rules(rulesets_.steam_survival);
        combat_rules_->set_healing_rules(rulesets_.steam_healing);
    }
    for (auto& actor : actors_) {
        actor.set_steam_loot(rulesets_.steam_loot);
    }
}

void Simulation::update(float seconds, double now, const std::optional<Target>& player) {
    now_ = now;
    has_moved_doors_ = false;
    walked_props_.clear();
    effect_launches_ = std::exchange(pending_effects_, {});
    dust_.clear();
    fighting_ = {};
    spell_flights_.remove_finished();
    for (float left = seconds; left > 0.0F;) {
        const float taken = std::min(left, max_time_step);
        left -= taken;
        // Creatures ignore a dead player.
        auto alive = player_ && !player_->dead() ? std::optional(player_->to_target()) : std::nullopt;
        if (alive) {
            alive->talks = is_in_conversation();
            alive->in_combat = player_->is_in_combat_for_script(combat_rules_ && combat_rules_->is_steam_version());
        }
        is_in_conversation_ = std::ranges::any_of(actors_, [](const Actor& actor) {
            const auto* script = actor.life.script();
            return script != nullptr && script->talks();
        });
        step(taken, now - left, player_ ? alive : player);
    }
    start_hand_emitter_sounds();
    for (const auto& [number, launch] : spell_flights_.take_launched()) {
        effect_launches_.push_back(
            {launch.kind, launch.from, launch.to, launch.target, {}, launch.caster, launch.socket, number});
    }
    for (auto& prop : props_) {
        prop.update(now);
    }
    if (all_doors_sent_ && !doors_.moving()) {
        paths_.open_doors(doors_.are_open());
        all_doors_sent_ = false;
    }
    move_solids(seconds, now);
    if (events_ != nullptr) {
        std::ranges::move(events_->take_notices(), std::back_inserter(notices_));
    }
    for (auto& actor : actors_) {
        if (auto* script = actor.life.script()) {
            for (const auto item : script->take_given()) {
                notices_.push_back({.kind = Notice::Kind::Item, .item = {.item = item}});
            }
            if (const auto worth = script->take_experience(); worth > 0 && growth_ && player_character()) {
                give_experience(*player_character(), worth);
            }
        }
    }
    store_new_items();
    if (items_ != nullptr) {
        ground_items_.pass_time(seconds,
                                player_  ? std::optional(player_->movement.feet())
                                : player ? std::optional(player->feet)
                                         : std::nullopt,
                                *items_);
    }
}

// What a door does to those in its way: it carries those standing on it, and pushes those that it meets. One that it
// cannot push blocks it and is crushed. A rotating door waits instead.
level::Clearance Simulation::clear_doorway(const level::Door& door, const std::vector<level::ModelPlacement>& next,
                                           const Vec3& by) {
    constexpr float units = 1.0F / level::world_units_per_level_unit;
    // How far under the feet a door is checked for, to tell whether someone stands on it, in level units (1.5C
    // `00452400`).
    constexpr float underfoot = 4.0F;
    struct Met {
        // Null for the player.
        Actor* actor;
        Vec3 feet;
        Body body;
        bool rides;
    };
    std::vector<Met> met;
    const auto meet = [&](Actor* actor, const Vec3& feet, const Body& body) {
        const auto at = feet * units;
        const auto& now = doors_.placements()[door.model];
        const bool rides = door.kind == level::Door::Kind::Sliding &&
                           level::passes_through(*paths_.level(), door.model, now, at, {at.x, at.y - underfoot, at.z});
        const Vec3 head{at.x, at.y + body.height * units, at.z};
        if (rides || level::passes_through(*paths_.level(), door.model, next[door.model], at, head)) {
            met.push_back({actor, feet, body, rides});
        }
    };
    if (player_ && !player_->dead()) {
        meet(nullptr, player_->movement.feet(), player_->movement.body());
    }
    for (auto& actor : actors_) {
        if (actor.is_seen() && !actor.life.dead() && actor.life.body().radius > 0.0F) {
            meet(&actor, actor.life.position(), actor.life.body());
        }
    }
    if (met.empty()) {
        return level::Clearance::Free;
    }
    if (door.kind == level::Door::Kind::Rotating) {
        return level::Clearance::Waits;
    }
    obstacles_.set_doors(next);
    bool blocked = false;
    for (auto& who : met) {
        const auto to = pushed(paths_, who.body, who.feet, by * level::world_units_per_level_unit);
        // A rider that cannot move with the door slips off it, unless the door moves up and would crush it against
        // the ceiling.
        if (!to && !(who.rides && by.y <= 0.0F)) {
            blocked = true;
            if (who.actor != nullptr) {
                play_wound({who.actor}, who.actor->crush(door.heavy));
            } else if (combat_rules_) {
                play_wound({}, hurt({}, player_->crushing.damage(door.heavy, random_), std::nullopt));
            }
        }
        who.feet = to.value_or(who.feet);
    }
    if (blocked) {
        obstacles_.set_doors(doors_.placements());
        return level::Clearance::Blocked;
    }
    for (const auto& who : met) {
        if (who.actor != nullptr) {
            who.actor->life.set_position(who.feet);
        } else {
            player_->movement.set_position(who.feet);
        }
    }
    return level::Clearance::Free;
}

void Simulation::move_doors(float seconds) {
    const bool moved = doors_.update(
        seconds, [&](const level::Door& door, const std::vector<level::ModelPlacement>& next, const Vec3& by) {
            return clear_doorway(door, next, by);
        });
    if (moved) {
        obstacles_.set_doors(doors_.placements());
        has_moved_doors_ = true;
    }
    for (const auto& leg : doors_.take_legs()) {
        start_door_sound(leg);
    }
    for (const auto& arrival : doors_.take_arrivals()) {
        if (events_ != nullptr) {
            events_->door_arrived(id_of(arrival.door), arrival.open, arrival.is_at_end, player_character());
        }
    }
}

void Simulation::open_doors(bool open) {
    doors_.open(open);
    all_doors_sent_ = true;
}

void Simulation::step(float seconds, double now, const std::optional<Target>& player) {
    flags_->pass_time(seconds);
    move_doors(seconds);
    const auto started_at = player_ ? player_->movement.feet() : Vec3{};
    if (player_) {
        if (combat_rules_ && player_->character != nullptr) {
            const auto& character = *player_->character;
            const auto* weapon = rules::weapon_in_hand(character, *items_);
            const auto foe = foe_ahead(combat_rules_->combat_range());
            player_->face(foe, weapon != nullptr && weapon->kind == bow);
            // Steam `0044b450`: the foe ahead does not take the place of a target that is lost.
            if (!combat_rules_->is_steam_version()) {
                player_->target = foe;
            } else if (player_->target != foe) {
                player_->target.reset();
            }
            player_->hold_guard(steering_.blocks, combat_rules_->guard());
            const auto held_combo_state = player_->take_held_combo_state();
            if (steering_.strikes && shoots_magic(character)) {
                shoot_player_magic();
            } else if ((steering_.strikes || held_combo_state) && attacks_in_melee(character)) {
                strike_as_player(held_combo_state.value_or(0));
                if (player_->to_target().strikes) {
                    stop_hiding({});
                }
            } else if (steering_.strikes && rules::missile_in_hand(character, *items_) != 0) {
                const bool throws = weapon->kind == thrown_weapon;
                const bool shoots = player_->shoot(
                    rules::player_shot(throws),
                    player_attack_delay(combat_rules_->shot_delay(character, *items_, throws), false));
                // `00437f40`, `004383c0`: with nobody in range the missile still goes at the target.
                if (shoots && combat_rules_->is_steam_version()) {
                    if (const auto reachable_foe = foe_ahead(static_cast<float>(weapon->range))) {
                        player_->target = reachable_foe;
                    }
                }
            }
        }
        if (player_->character != nullptr) {
            rules::recover_from_fatigue(*player_->character, seconds);
        }
        if (spell_book_ && player_->character != nullptr) {
            spell_book_->pass_time(*player_->character, seconds,
                                   {.in_combat = player_->in_combat(),
                                    .casting = player_->casting().under_way(),
                                    .sneaking = player_->character->status_effects.has(data::Status::Sneaking)});
        }
        auto steered = steering_;
        if (combat_rules_ && player_->character != nullptr) {
            const auto& character = *player_->character;
            steered.agility = {rules::skill_of(character, combat_rules_->skills().athletics),
                               rules::has_heraldry(character, rules::acrobat_heraldry)};
            // The haste of a status takes the place of what the gear does.
            if (!character.status_effects.has(data::Status::Quickened)) {
                steered.pace *= combat_rules_->pace_in_gear(character, *items_);
            }
        }
        if (status_rules_ && player_->character != nullptr) {
            steered.pace *= status_rules_->pace(player_->character->status_effects, true);
            charge(steered);
        }
        apply_forces_to_player(seconds);
        player_->update(seconds, now, steered, paths_);
        play_animation_sounds(*player_, seconds, now);
        steering_.turn = 0.0F;
        steering_.pitch = 0.0F;
        steering_.jumps = false;
        steering_.rolls.reset();
        steering_.strikes = false;
        obstacles_.set_creature(level::player_number, player_->movement.body(), player_->movement.feet());
        play_attack_sounds(Combatant{});
        while (const auto landing = player_->take_hit()) {
            if (landing->prop) {
                break_prop(*landing->prop, now);
            } else {
                land(*landing, now);
            }
        }
        if (player_->take_shot()) {
            stop_hiding({});
            fire_player_missile();
        }
        launch_spells(Combatant{});
        apply_fall_damage();
        update_breath(seconds);
    }
    if (events_ != nullptr) {
        give_relic_award();
        run_events(seconds, player);
        apply_event_outcome(now);
        apply_events_to_player(seconds);
    }
    turn_spinners(seconds, now);
    update_summoned(seconds);
    update_all_statuses(seconds);
    fellows_.clear();
    for (const auto& actor : actors_) {
        fellows_.push_back(actor.to_fellow());
    }
    can_creatures_fight_ = can_creatures_fight();
    for (std::size_t i = 0; i < actors_.size(); ++i) {
        auto& actor = actors_[i];
        const bool had_moved = std::exchange(actor.moved, false);
        const bool was_gone = actor.life.gone();
        if (is_left_behind(actor)) {
            actor.life.leave();
            actor.moved = true;
        }
        const auto target = target_or_candidate(actor, seconds, player);
        const bool targets_player = target && target->number == level::player_number;
        const bool held = is_held(actor);
        if (!held && !actor.life.is_waiting_for_conversation(player)) {
            fighting_.is_player_targeted |= targets_player && actor.life.is_ready_for(*target);
            choose_spell(actor, target);
        }
        actor.update(seconds, now, paths_, level_, *flags_, target, fellows_, targets_player ? std::nullopt : player,
                     held);
        play_animation_sounds(actor, seconds, now);
        play_attack_sounds({&actor});
        while (const auto landing = actor.life.take_hit()) {
            strike(actor, *landing);
        }
        if (actor.life.take_theft()) {
            rob(actor);
        }
        if (actor.take_shot()) {
            fire_missile(i, target);
        }
        if (auto* script = actor.life.script()) {
            if (const auto spell = script->take_spell()) {
                start_cast(actor, *spell);
            }
            if (const auto dropped = script->take_dropped(); treasures_ && !dropped.empty()) {
                drop_beside(actor, dropped);
                start_find_sound(actor.creature.position);
            }
            run_script_commands(actor, script->take_commands());
            if (items_ != nullptr) {
                actor.wear(script->orders().equipped, *items_);
            }
            // shortcut: `fightfoe` has it attack at once (1.5C `0042cbb0`) only with a weapon that shoots magic, as
            // script 102, the only one with `fightfoe`, does; have it strike too once a script fights hand to hand.
            if (const auto shot = script->take_attack() ? magic_shot_of(actor) : std::nullopt) {
                actor.casts_on.reset();
                actor.life.cast(*shot);
            }
            if (script->take_suicide()) {
                actor.kill();
            }
        }
        launch_spells({&actor});
        if (const auto blood = actor.take_blood()) {
            effect_launches_.push_back(blood_of(side_of(actor), *blood));
        }
        update_voice(actor, seconds, target, held);
        if (actor.take_death() && !actor.life.gone()) {
            fighting_.death = true;
            play_voice(actor, rules::CreatureVoices::Dies);
            reward_kill(actor);
            update_kill_quests(actor);
            drop_carried_items(actor);
        } else if (actor.life.dead() && actor.life.gone() && !was_gone) {
            drop_corpse_items(actor);
        }
        if (actor.moved || had_moved) {
            actor.add_to_obstacles(obstacles_);
        }
        actor.moved = actor.moved || had_moved;
    }
    update_missiles(seconds);
    if (!spell_flights_.empty()) {
        spell_flights_.advance(
            seconds, [this](const Vec3& from, const Vec3& to) { return paths_.meets(from, to); },
            effect_surroundings_ ? *effect_surroundings_ : surroundings());
        update_spell_flights();
    }
    update_spell_streams(seconds);
    if (player_) {
        update_player_voice(seconds);
        update_encounter_clock(seconds, length(player_->movement.feet() - started_at));
    }
}

void Simulation::run_script_commands(Actor& actor, const std::vector<NpcScript::Command>& commands) {
    constexpr float aim_share = 0.75F;
    for (const auto& command : commands) {
        if (const auto* place = std::get_if<NpcScript::Place>(&command)) {
            const auto& at = place->at.position;
            const bool is_on_overworld = place->at.level == formats::SceneBounds::terrain;
            teleport_creature(actor, place->at.level, is_on_overworld ? place_on_ground(at).value_or(at) : at,
                              place->snaps_to_ground);
        } else if (const auto* effect = std::get_if<NpcScript::ShownEffect>(&command)) {
            const auto feet = actor.life.position();
            const auto to = feet + Vec3{0.0F, aim_share * actor.life.body_height(), 0.0F};
            effect_launches_.push_back({effect->kind, feet, to});
            start_sound(effect->sound, to);
        } else if (const auto* heal = std::get_if<NpcScript::Heal>(&command)) {
            actor.heal(heal->hit_points > 0 ? heal->hit_points : actor.max_hit_points());
        } else if (const auto* animated = std::get_if<NpcScript::AnimatedProp>(&command)) {
            // shortcut: a prop that cannot turn on is left as it is, where the game stops what it plays; stop it once
            // a script names such a prop.
            const auto id = formats::SceneObjectId::in_segment(static_cast<std::int32_t>(segment_), animated->object);
            const bool is_action = animated->action >= static_cast<std::int32_t>(PropAction::StayOff) &&
                                   animated->action <= static_cast<std::int32_t>(PropAction::Twitch);
            if (auto* prop = find_turning_prop(id); prop != nullptr && is_action) {
                prop->act(static_cast<PropAction>(animated->action), now_);
            }
        } else {
            start_sound(std::get<NpcScript::Sound>(command).number, actor.life.position(), actor.creature.number);
        }
    }
}

// 1.5C `00494910`, Steam `004a9e60`.
std::optional<std::uint32_t> Simulation::foe_ahead(float reach) const {
    const bool steam = combat_rules_->is_steam_version();
    if (steam && !player_->can_have_target()) {
        return std::nullopt;
    }
    std::optional<std::uint32_t> foe;
    float nearest = std::numeric_limits<float>::infinity();
    for (const auto& actor : actors_) {
        const bool is_target = steam && actor.creature.number == player_->target;
        const auto away =
            actor.life.foe_distance(player_->to_target(), player_->movement.heading(), reach,
                                    is_target ? std::nullopt : std::optional(combat_rules_->combat_arc()), paths_);
        if (away && is_target) {
            return actor.creature.number;
        }
        if (away && *away < nearest) {
            nearest = *away;
            foe = actor.creature.number;
        }
    }
    return foe;
}

// 1.5C `00417e90`, Steam `0041dc40`.
std::optional<std::size_t> Simulation::nearest_creature_within(float reach) const {
    if (!combat_rules_ || !player_) {
        return std::nullopt;
    }
    std::optional<std::size_t> met;
    float nearest = std::numeric_limits<float>::infinity();
    for (std::size_t i = 0; i < actors_.size(); ++i) {
        const auto& actor = actors_[i];
        const auto away =
            actor.life.hit_score_from(player_->to_target(), player_->movement.heading(), reach, paths_);
        if (away && combat_rules_->is_steam_version() && actor.creature.number == player_->target) {
            return i;
        }
        if (away && *away < nearest) {
            nearest = *away;
            met = i;
        }
    }
    return met;
}

const Actor* Simulation::target() const {
    const auto found = std::ranges::find_if(
        actors_, [&](const Actor& actor) { return player_ && actor.creature.number == player_->target; });
    return found != actors_.end() ? &*found : nullptr;
}

bool Simulation::clear_target() {
    const bool had_one = combat_rules_ && combat_rules_->is_steam_version() && player_ && player_->target;
    if (had_one) {
        player_->target.reset();
    }
    return had_one;
}

// Steam `0044b340`, `004aa280`.
void Simulation::cycle_target(float heading) {
    constexpr std::size_t max_foes = 12;
    if (!combat_rules_ || !combat_rules_->is_steam_version() || !player_ || !player_->can_have_target()) {
        return;
    }
    const auto player = player_->to_target();
    std::vector<std::pair<float, std::uint32_t>> foes;
    for (const auto& actor : actors_) {
        if (actor.life.foe_distance(player, heading, combat_rules_->combat_range(), combat_rules_->combat_arc(),
                                    paths_)) {
            foes.emplace_back(actor.life.away_from(player), actor.creature.number);
        }
    }
    if (foes.empty()) {
        return;
    }
    std::ranges::sort(foes);
    foes.resize(std::min(foes.size(), max_foes));
    const auto now = std::ranges::find_if(foes, [&](const auto& foe) { return foe.second == player_->target; });
    const auto next = now != foes.end() ? std::next(now) : foes.begin();
    player_->target = (next != foes.end() ? next : foes.begin())->second;
}

// Steam `00427eb0`: also when it was another creature that the player has killed.
void Simulation::clear_target_after_kill(Combatant by, const Actor& struck) {
    if (by.actor == nullptr && struck.life.dead()) {
        clear_target();
    }
}

void Simulation::fire_missile(std::size_t shooter, const std::optional<Target>& target) {
    auto& actor = actors_[shooter];
    if (const auto cast = magic_shot_of(actor)) {
        actor.casts_on.reset();
        actor.life.casting().begin(*cast);
        return;
    }
    if (!target || actor.magic_weapon() != 0) {
        return;
    }
    Missile missile;
    missile.shooter = shooter;
    missile.ground_item.item = actor.missile();
    launch(std::move(missile), actor.missile() == actor.creature.ranged_weapon, side_of(actor).chest(),
           target->feet + Vec3{0.0F, 0.75F * target->body.height, 0.0F}, actor.level() + 2);
}

// 1.5C `0042bd10`, Steam `00437a40`.
std::optional<rules::Cast> Simulation::magic_shot_of(Actor& actor) {
    constexpr std::int32_t rod_bearer = 102;
    constexpr std::int32_t rod_target = 103;
    constexpr std::uint16_t rod = 215;
    auto cast = rules::weapon_cast(
        actor.magic_weapon(),
        {.steam_version = combat_rules_->is_steam_version(), .body_type = actor.creature.body_type});
    const auto* script = actor.life.script();
    if (!cast || script == nullptr || script->number() != rod_bearer || actor.creature.weapon != rod) {
        return cast;
    }
    // `0042c121`: the Rod in the hand of this NPC shows its effect on the last creature of the other NPC.
    const auto struck = std::find_if(actors_.rbegin(), actors_.rend(), [](const Actor& other) {
        return other.life.script() != nullptr && other.life.script()->number() == rod_target;
    });
    if (struck == actors_.rend()) {
        cast->launches = {{.after = 0.7F, .sound = 4}};
        return cast;
    }
    actor.life.set_target(struck->creature.number);
    cast->launches = {{.effect = 21, .after = 0.7F, .sound = 41}};
    return cast;
}

// 1.5C `0042cbb0`, Steam `004389d0`. One that cannot shoot with a magic weapon strikes with it.
bool Simulation::shoots_magic(const data::Character& character) const {
    const auto* weapon = rules::weapon_in_hand(character, *items_);
    return spell_book_ && weapon != nullptr && weapon->kind == magic_weapon &&
           (weapon->level == 0 ||
            rules::skill_of(character, combat_rules_->skills().magic_weaponry) >= weapon->level) &&
           (!weapon->has(data::ItemRecord::MagicWeaponUsableInMelee) ||
            spell_book_->charges_of(*rules::carried_in_hand(character, *items_)) > 0);
}

bool Simulation::attacks_in_melee(const data::Character& character) const {
    const auto* weapon = rules::weapon_in_hand(character, *items_);
    return !rules::holds_ranged_weapon(character, *items_) || (spell_book_ && weapon->kind == magic_weapon);
}

// 1.5C `0042bd10`, Steam `00437a40`.
void Simulation::shoot_player_magic() {
    constexpr int default_use_ms = 200;
    auto& character = *player_->character;
    const auto* held = rules::carried_in_hand(character, *items_);
    const auto& weapon = items_->item(static_cast<std::size_t>(held->item));
    if (!player_->can_use_items() || player_->casting().is_steady()) {
        return;
    }
    const bool uses_charge = weapon.ammunition_kind != 0;
    const int delay_ms = static_cast<int>(1000.0F * combat_rules_->attack_delay(character, *items_));
    const auto cast = rules::weapon_cast(
        weapon.charge_type,
        {.steam_version = combat_rules_->is_steam_version(),
         .is_player = true,
         .body_type = player_->body_type(),
         .time_ms = (uses_charge ? static_cast<int>(weapon.use_time_ms) : default_use_ms) + delay_ms});
    if (cast && (!uses_charge || spell_book_->use_charge(
                                        character, static_cast<std::size_t>(held - character.carried.data())))) {
        stop_hiding({});
        player_->cast(*cast);
    }
}

float Simulation::player_attack_delay(float seconds, bool melee) const {
    return status_rules_ ? status_rules_->wait_after_attack(player_->character->status_effects, seconds, melee)
                         : seconds;
}

Vec3 Simulation::look_direction(float pitch_offset) const {
    const float turn = 2.0F * std::numbers::pi_v<float> / heading_units_per_turn;
    const float rise = (pitch_offset - player_->movement.pitch()) * turn;
    return direction_of(player_->movement.heading()) * std::cos(rise) + Vec3{0.0F, std::sin(rise), 0.0F};
}

// The game takes whatever the hand shows when the time comes, so a player that has put its ranged weapon away since
// shoots nothing.
void Simulation::fire_player_missile() {
    // Without a foe the missile flies this much above where the player looks, in units of angle.
    constexpr float aim_pitch_offset = 32.0F;
    const auto& character = *player_->character;
    const auto item = rules::missile_in_hand(character, *items_);
    if (item == 0) {
        return;
    }
    const auto* held = rules::carried_in_hand(character, *items_);
    const auto& weapon = items_->item(static_cast<std::size_t>(held->item));
    const bool throws = weapon.kind == thrown_weapon;
    const auto& flying = items_->item(item);
    const auto from = side_of(*player_).chest();
    // 1.5C `0042c1e0`, Steam `0045d0a0`.
    const auto foe =
        combat_rules_->is_steam_version() ? player_->target : foe_ahead(combat_rules_->combat_range());
    const auto target = std::ranges::find(actors_, foe, [](const Actor& actor) {
        return std::optional(actor.creature.number);
    });
    const auto to = target != actors_.end() ? side_of(*target).chest() : from + look_direction(aim_pitch_offset);
    Missile missile;
    missile.ground_item.item = item;
    missile.weapon =
        throws ? combat_rules_->weapon(flying, held->make, held->condition) : combat_rules_->weapon(flying);
    launch(std::move(missile), throws, from, to, 2 * rules::skill_of(character, flying.skill));
}

void Simulation::launch(Missile missile, bool thrown, const Vec3& from, Vec3 to, int steadiness) {
    constexpr float sure_hit_distance = 2048.0F;
    constexpr float certain_hit_per_level = 512.0F;
    constexpr float max_flight_seconds = 10.0F;
    constexpr float quarter_turn = heading_units_per_turn / 4.0F;
    // The world models of the thrown weapons that fly upright, and of the one that flies sideways (1.5C `0048c550`).
    constexpr std::array<std::size_t, 9> upright{19, 793, 825, 826, 891, 892, 893, 894, 895};
    constexpr std::size_t sideways = 1213;
    if (items_ == nullptr || item_models_ == nullptr) {
        return;
    }
    const float wide =
        (length(to - from) - sure_hit_distance - certain_hit_per_level * static_cast<float>(steadiness)) / 8.0F;
    if (wide > 0.0F) {
        const auto astray = [&] {
            return static_cast<float>(random_below(random_, static_cast<std::size_t>(wide))) - wide / 2.0F;
        };
        to = to + Vec3{astray(), astray(), astray()};
    }
    const float rise = std::atan2(to.y - from.y, std::hypot(to.x - from.x, to.z - from.z)) * heading_units_per_turn /
                       (2.0F * std::numbers::pi_v<float>);
    const auto item = missile.ground_item.item;
    Vec3 angles{-rise, heading_towards(from, to), 0.0F};
    auto made = level::ground_item(item, from, angles, *items_, *item_models_).item;
    if (!made) {
        return;
    }
    if (thrown) {
        angles.x += std::ranges::find(upright, made->model) != upright.end() ? quarter_turn : 0.0F;
        angles.y -= made->model == sideways ? quarter_turn : 0.0F;
        made = level::ground_item(item, from, angles, *items_, *item_models_).item;
    }
    missile.ground_item = *made;
    missile.direction = direction_towards(from, to);
    missile.seconds_left = max_flight_seconds;
    missiles_.push_back(std::move(missile));
}

void Simulation::update_missiles(float seconds) {
    constexpr float speed = 16384.0F;
    constexpr float sinking_speed = 1024.0F;
    constexpr float width = 128.0F;
    // 1.5C `0053cc90`, Steam `00570060`: an arrow that meets the world is gone at once.
    constexpr float thrown_weapon_seconds = 5.0F;
    constexpr float wall_clearance = 64.0F;
    std::erase_if(missiles_, [&](Missile& missile) {
        auto& shot = missile.ground_item;
        auto by = missile.direction * (speed * seconds);
        if (missile.passed) {
            by.y = -sinking_speed * seconds;
        }
        const auto to = shot.position + by;
        if (const auto met = paths_.meets(shot.position, to)) {
            if (items_->item(shot.item).category != data::ItemRecord::Ammunition) {
                drop(shot.item, *met - missile.direction * wall_clearance, 0.0F, {}, thrown_weapon_seconds, false,
                     std::nullopt, true);
            }
            return true;
        }
        const auto shooter = missile.shooter ? actors_[*missile.shooter].creature.number : level::player_number;
        const auto met = obstacles_.first_creature_on(shot.position, to, width, shooter);
        if (met && met != missile.passed) {
            if (land(missile, *met)) {
                return true;
            }
            // It goes back to where it was before the step.
            missile.passed = met;
            return false;
        }
        missile.seconds_left -= seconds;
        shot = *level::ground_item(shot.item, to, shot.angles, *items_, *item_models_).item;
        return missile.seconds_left <= 0.0F;
    });
}

effects::Surroundings Simulation::surroundings() const {
    effects::Surroundings around;
    const auto actor_of = [this](std::uint32_t creature) {
        const auto found =
            std::ranges::find(actors_, creature, [](const Actor& actor) { return actor.creature.number; });
        return found != actors_.end() && found->is_seen() ? &*found : nullptr;
    };
    const auto player_body = [this] {
        const auto& movement = player_->movement;
        return effects::Body{movement.drawn_feet(), movement.heading(), movement.body().height, radius_of({}),
                             !player_->dead()};
    };
    const auto actor_body = [](const Actor& actor) {
        return effects::Body{actor.creature.position, actor.creature.heading, actor.life.body_height(),
                             actor.life.record_radius(), !actor.life.dead()};
    };
    around.body_of = [=, this](std::uint32_t creature) -> std::optional<effects::Body> {
        if (creature < level::first_placed_creature) {
            return player_ ? std::optional(player_body()) : std::nullopt;
        }
        const auto* actor = actor_of(creature);
        return actor != nullptr ? std::optional(actor_body(*actor)) : std::nullopt;
    };
    around.creatures = [=, this] {
        std::vector<std::pair<std::uint32_t, effects::Body>> creatures;
        if (player_ && !player_->dead()) {
            creatures.emplace_back(level::player_number, player_body());
        }
        for (const auto& actor : actors_) {
            if (actor.is_seen() && !actor.life.dead()) {
                creatures.emplace_back(actor.creature.number, actor_body(actor));
            }
        }
        return creatures;
    };
    around.creature_on = [=, this](const Vec3& from, const Vec3& to, float radius,
                                   std::optional<std::uint32_t> but) -> std::optional<effects::Met> {
        const auto met = obstacles_.find_creature_hit(from, to, radius, [&](std::uint32_t number) {
            const auto* actor = actor_of(number);
            return number == but || (actor != nullptr && actor->life.bystander());
        });
        return met ? std::optional(effects::Met{met->number, met->at}) : std::nullopt;
    };
    around.guard_of = [this](std::uint32_t creature, const Vec3& from, float arc) {
        return guard_of(creature, from, arc);
    };
    around.foe_of = [=, this](std::uint32_t creature) -> std::optional<std::uint32_t> {
        if (creature < level::first_placed_creature) {
            return player_ ? player_->to_target().foe : std::nullopt;
        }
        const auto* actor = actor_of(creature);
        return actor != nullptr ? actor->life.target() : std::nullopt;
    };
    around.flight_of = [this](std::uint32_t flight) { return spell_flights_.flight(flight); };
    return around;
}

effects::Guard Simulation::guard_of(std::uint32_t creature, const Vec3& from, float arc) const {
    using effects::Guard;
    const auto magic_guard = [](const data::StatusEffects& on) -> std::optional<Guard> {
        if (!rules::has_magic_shield(on)) {
            return std::nullopt;
        }
        return on.has(data::Status::AntiMagicShield) ? Guard::SendsBack : Guard::Stops;
    };
    const auto behind = [&](const data::ItemRecord& shield) {
        return shield.has(data::ItemRecord::ReflectsProjectiles) ? Guard::SendsBack : Guard::Stops;
    };
    if (items_ == nullptr) {
        return Guard::None;
    }
    if (creature < level::first_placed_creature) {
        if (!player_ || player_->character == nullptr || !player_->guards() ||
            !is_within_guard(side_of(*player_), from, arc)) {
            return Guard::None;
        }
        if (const auto guard = magic_guard(player_->character->status_effects)) {
            return *guard;
        }
        for (const auto& carried : player_->character->carried) {
            if (!carried.worn) {
                continue;
            }
            const auto& item = items_->item(static_cast<std::size_t>(carried.item));
            if (item.category == data::ItemRecord::Shield && item.armour > 0) {
                return behind(item);
            }
        }
        return Guard::None;
    }
    const auto actor =
        std::ranges::find(actors_, creature, [](const Actor& each) { return each.creature.number; });
    if (actor == actors_.end() || !actor->life.guards() || !is_within_guard(side_of(*actor), from, arc)) {
        return Guard::None;
    }
    if (const auto guard = magic_guard(actor->life.status_effects)) {
        return *guard;
    }
    const auto body_type = actor->creature.body_type;
    const auto sparks = rules::sparks_of(body_type);
    if (sparks.guard_kind != sparks.kind) {
        return Guard::SendsBack;
    }
    if (const auto shield = level::shield_of(actor->creature.worn, *items_); shield != 0) {
        return behind(items_->item(shield));
    }
    return rules::has_shield_wear(body_type) ? Guard::None : Guard::Stops;
}

bool Simulation::land(const Missile& missile, std::uint32_t on) {
    if (!combat_rules_) {
        return false;
    }
    if (on == level::player_number) {
        return land_on_player(missile);
    }
    auto* target = actor_with(on);
    return target != nullptr && land_on(*target, missile);
}

bool Simulation::land_on(Actor& target, const Missile& missile) {
    // The game takes this much off the distance for each level of a player's skill with the missile.
    constexpr float range_loss_per_level = 1024.0F;
    using Outcome = rules::AttackResult::Outcome;
    const auto& flying = items_->item(missile.ground_item.item);
    auto* creature = missile.shooter ? &actors_[*missile.shooter] : nullptr;
    if (creature == nullptr && player_->character == nullptr) {
        return false;
    }
    const Combatant by{creature};
    const auto shooter = side(by);
    const int skill = creature != nullptr ? 0 : rules::skill_of(*player_->character, flying.skill);
    const float beyond = length(target.creature.position - shooter.feet) - static_cast<float>(flying.range) -
                         range_loss_per_level * static_cast<float>(skill);
    const auto attack =
        adjusted_by_statuses({.by = by,
                              .on = {&target},
                              .item = flying,
                              .attacker = fighter_of(by, target.creature.position),
                              .weapon = creature != nullptr ? creature->missile_weapon() : missile.weapon,
                              .target = fighter_of({&target}, shooter.feet),
                              .missile = true});
    const auto result = resolve(attack, beyond);
    if (!result) {
        return false;
    }
    apply_side_effects(attack, *result);
    if (creature != nullptr) {
        retaliate(target, *creature);
    } else {
        player_->enter_combat(result->outcome == Outcome::Parried);
        reward_attack(result->outcome, flying.skill, target);
    }
    return result->outcome == Outcome::Hit || result->outcome == Outcome::Blocked;
}

bool Simulation::land_on_player(const Missile& missile) {
    // The missiles that push whoever they meet, and stagger them even when they do no damage.
    constexpr std::array<std::uint16_t, 2> pushing{324, 356};
    if (!missile.shooter || !can_hurt_player(actors_[*missile.shooter])) {
        return false;
    }
    using Outcome = rules::AttackResult::Outcome;
    auto& actor = actors_[*missile.shooter];
    const auto& feet = player_->movement.feet();
    const auto& flying = items_->item(missile.ground_item.item);
    const auto attack = adjusted_by_statuses({.by = {&actor},
                                              .on = {},
                                              .item = flying,
                                              .attacker = actor.fighter(),
                                              .weapon = actor.missile_weapon(),
                                              .target = fighter_of({}, actor.creature.position),
                                              .missile = true});
    auto result = combat_rules_->resolve_missile(
        attack.attacker, attack.weapon, attack.target,
        length(feet - actor.creature.position) - static_cast<float>(flying.range), actor.random());
    player_->enter_combat(result.outcome == Outcome::Parried);
    // A missile wears a shield and armour in the Steam release alone (`0042d9b0`; 1.5C `00428ba0` wears neither).
    if (combat_rules_->is_steam_version()) {
        wear_player_equipment(result);
    }
    result.lost = hurt({}, result.damage, std::nullopt);
    apply_side_effects(attack, result);
    if (std::ranges::find(pushing, missile.ground_item.item) != pushing.end()) {
        if (result.has_sparks()) {
            player_->feel(*combat_rules_);
        }
        const rules::AttackResult felt{Outcome::Hit, 0,
                                       result.outcome == Outcome::Hit ? result.force / 2 : result.force};
        player_->movement.push(direction_towards(actor.creature.position, feet) *
                               rules::push_of(felt, actor.fighter(), attack.target));
    }
    return result.outcome == Outcome::Hit || result.outcome == Outcome::Blocked;
}

void Simulation::rob(Actor& actor) {
    if (!player_ || player_->character == nullptr || player_->dead() ||
        !actor.life.is_in_theft_reach(player_->to_target())) {
        return;
    }
    auto& victim = *player_->character;
    const int thief_level = actor.fighter().level;
    const auto roll = [this](std::size_t below) { return random_below(random_, below); };
    if (static_cast<int>(roll(100)) > rules::theft::chance(thief_level, victim.level)) {
        return;
    }
    const int gold = std::min(rules::theft::gold(victim.level, roll), victim.gold);
    if (gold <= 0) {
        return;
    }
    victim.gold -= gold;
    notices_.push_back({.kind = Notice::Kind::Stolen, .amount = gold, .thief = actor.creature.kind});
    const auto pile = rules::theft::pile(gold);
    // shortcut: what the thief wears takes none of its ten slots; count it too once a thief that wears much is seen
    // to keep gold that the game has it lose.
    const bool has_hold_room = actor.holds.size() < level::max_worn;
    if (has_hold_room && items_ != nullptr && pile <= items_->count()) {
        actor.holds.push_back(pile);
    }
    if (!has_hold_room || static_cast<int>(roll(100)) < rules::theft::flee_chance(thief_level)) {
        actor.life.run_off(paths_);
    }
}

void Simulation::strike(Actor& actor, const Landing& landing) {
    if (!combat_rules_) {
        return;
    }
    const auto on = landing.sweeps ? std::optional(landing.on)
                                   : find_hit_target(actor, landing.bonus.more_reach, landing.second_weapon);
    if (!on) {
        return;
    }
    if (*on == level::player_number) {
        if (can_hurt_player(actor)) {
            strike_player(actor, landing);
        }
    } else if (auto* struck = actor_with(*on); struck != nullptr && lands_on(actor, *struck, landing.sweeps)) {
        strike_another(actor, *struck, landing);
    }
}

void Simulation::strike_another(Actor& actor, Actor& struck, const Landing& landing) {
    const auto& from = actor.creature.position;
    const auto direction = direction_towards(from, struck.creature.position);
    const auto attack = adjusted_by_statuses({.by = {&actor},
                                              .on = {&struck},
                                              .item = *actor.weapon_item(landing.second_weapon),
                                              .attacker = rules::with_style(actor.fighter(), landing.bonus),
                                              .weapon = actor.weapon(landing.second_weapon),
                                              .target = fighter_of({&struck}, from),
                                              .style = landing.style});
    const auto result = resolve(attack);
    if (!result) {
        return;
    }
    actor.wear_weapon(*result, attack.target, attack.target.armour / 2, landing.second_weapon);
    apply_side_effects(attack, *result);
    struck.life.push(direction * rules::push_of(*result, actor.fighter(), struck.fighter(), landing.has_reduced_push));
    retaliate(struck, actor);
}

void Simulation::strike_player(Actor& actor, const Landing& landing) {
    const auto& from = actor.creature.position;
    const auto attack = adjusted_by_statuses({.by = {&actor},
                                              .on = {},
                                              .item = *actor.weapon_item(landing.second_weapon),
                                              .attacker = rules::with_style(actor.fighter(), landing.bonus),
                                              .weapon = actor.weapon(landing.second_weapon),
                                              .target = fighter_of({}, from),
                                              .style = landing.style});
    auto result = combat_rules_->resolve_attack(attack.attacker, attack.weapon, attack.target, actor.random());
    player_->enter_combat();
    const bool is_felt = rules::is_felt_when_stopped(actor.creature.body_type);
    actor.wear_weapon(result, attack.target, wear_player_equipment(result), landing.second_weapon);
    result.lost = hurt({}, result.damage, std::nullopt, is_felt);
    apply_side_effects(attack, result);
    if (result.has_sparks() && is_felt) {
        player_->feel(*combat_rules_);
    }
    player_->movement.push(direction_towards(from, player_->movement.feet()) *
                           rules::push_of(result, actor.fighter(), attack.target, landing.has_reduced_push));
}

// A shield of magic does not wear.
int Simulation::wear_player_equipment(const rules::AttackResult& result) {
    auto& character = *player_->character;
    if (!rules::has_magic_shield(character.status_effects)) {
        combat_rules_->wear_shield(character, *items_, result, random_);
    }
    return combat_rules_->wear_armour(character, *items_, result, random_);
}

// The player starts the next move of its combo (1.5C `0042cbb0`, Steam `004389d0`). A sweep of the move reaches the
// creatures that are inside its arc now, within the reach of the weapon in the main hand (1.5C `004181f0`).
void Simulation::strike_as_player(std::uint8_t held_combo_state) {
    constexpr int min_skilled_level = 5;
    const auto& character = *player_->character;
    if (items_->count() < rules::empty_hand) {
        return;
    }
    const auto* in_hand = rules::carried_in_hand(character, *items_);
    const auto& held = items_->item(in_hand != nullptr ? static_cast<std::size_t>(in_hand->item) : rules::empty_hand);
    const auto player = player_->to_target();
    const auto in_arc = [&](const rules::Hit::Sweep& sweep) {
        std::vector<Swept> reached;
        for (std::size_t i = 0; i < actors_.size(); ++i) {
            const float towards = heading_towards(player.feet, actors_[i].creature.position);
            const auto along = rules::arc_position(sweep, towards - player_->movement.heading());
            // Tested as an attack of a player that faces the creature, since the arc is that of the sweep.
            if (along && actors_[i].life.hit_score_from(player, towards, static_cast<float>(held.reach), paths_)) {
                reached.push_back({i, *along});
            }
        }
        return reached;
    };
    player_->strike(player_attack_delay(combat_rules_->attack_delay(character, *items_), true),
                    combat_rules_->attack_speed(character, player_->style()),
                    {.steam_version = combat_rules_->is_steam_version(),
                     .combo_state = held_combo_state,
                     .skilled = rules::skill_of(character, held.skill) >= min_skilled_level},
                    in_arc);
}

// A hit of the player's attack lands: on the creature that its sweep reached, or on the one that is ahead now (1.5C
// `00417e90`). The second hit of a move is dealt with the weapon in the second hand of a player that holds two.
void Simulation::land(const PlayerLanding& landing, double now) {
    constexpr std::uint8_t light_pair = 3;
    constexpr std::uint8_t medium_pair = 4;
    if (!combat_rules_ || player_->character == nullptr || player_->dead() || items_->count() < rules::empty_hand ||
        !attacks_in_melee(*player_->character)) {
        return;
    }
    const auto& character = *player_->character;
    const bool pair = player_->style() == light_pair || player_->style() == medium_pair;
    const auto* second = landing.second && pair ? rules::second_hand_item(character, *items_) : nullptr;
    const auto* in_hand = second != nullptr ? second : rules::carried_in_hand(character, *items_);
    const auto& held = items_->item(in_hand != nullptr ? static_cast<std::size_t>(in_hand->item) : rules::empty_hand);
    const auto weapon = in_hand != nullptr ? combat_rules_->weapon(held, in_hand->make, in_hand->condition)
                                           : combat_rules_->weapon(held);
    const bool steam = combat_rules_->is_steam_version();
    const float reach = static_cast<float>(held.reach) + landing.bonus.more_reach;
    const auto index = landing.swept ? landing.swept : nearest_creature_within(reach);
    Actor* met = index && *index < actors_.size() && !actors_[*index].life.dead() ? &actors_[*index] : nullptr;
    if (met == nullptr) {
        const auto prop = attacks_break_props_ && !landing.swept ? breakable_within(reach) : std::nullopt;
        if (prop) {
            break_prop(*prop, now);
        }
        return;
    }
    if (steam) {
        player_->target = met->creature.number;
    }
    const auto attacker = rules::with_style(
        combat_rules_->attacker(character, *items_, held, landing.style, landing.second), landing.bonus);
    const auto target = met->fighter();
    const auto attack = adjusted_by_statuses({.by = {},
                                              .on = {met},
                                              .item = held,
                                              .attacker = attacker,
                                              .weapon = weapon,
                                              .target = fighter_of({met}, player_->movement.feet()),
                                              .style = landing.style});
    if (const auto result = resolve(attack)) {
        apply_side_effects(attack, *result);
        player_->enter_combat();
        combat_rules_->wear_weapon(*player_->character, *items_, *result, target, random_, second != nullptr);
        met->life.push(direction_towards(player_->movement.feet(), met->creature.position) *
                       rules::push_of(*result, attacker, met->fighter(), landing.has_reduced_push));
        const bool is_kung_fu = rules::counts_kung_fu(landing.style);
        reward_attack(result->outcome,
                      is_kung_fu ? static_cast<std::size_t>(combat_rules_->skills().kung_fu) : held.skill, *met);
    }
}

// The player gains experience in the skill of an attack that got to `target`, and is paid if the attack killed it.
void Simulation::reward_attack(rules::AttackResult::Outcome outcome, std::size_t skill, Actor& target) {
    using Outcome = rules::AttackResult::Outcome;
    if (!growth_) {
        return;
    }
    // The Steam release gives the skill experience before the shield and the armour are asked (`0042b0d0`), the
    // Collector's Edition after both (`00426d60`).
    if (outcome == Outcome::Hit || (combat_rules_->is_steam_version() && outcome == Outcome::Blocked)) {
        growth_->add_attack_experience(*player_->character, skill, target.fighter().level, random_);
    }
    reward_kill(target);
}

void Simulation::end_casts() {
    if (player_) {
        player_->break_off();
    }
    charge_.reset();
    spell_flights_.clear();
}

void Simulation::give_experience(data::Character& character, std::int32_t worth) {
    const auto gained = growth_->earn(character, worth);
    if (gained <= 0) {
        return;
    }
    const auto told = std::ranges::find(notices_, Notice::Kind::Experience, &Notice::kind);
    if (told != notices_.end()) {
        told->amount += gained;
    } else {
        notices_.push_back({.kind = Notice::Kind::Experience, .amount = gained});
    }
}

void Simulation::reward_kill(Actor& dead) {
    if (!growth_ || !player_ || player_->character == nullptr || summoned(dead) != nullptr) {
        return;
    }
    if (const auto worth = dead.take_worth(); worth > 0) {
        give_experience(*player_->character, worth);
    }
}

void Simulation::update_kill_quests(const Actor& dead) {
    constexpr std::int8_t under_way = 1;
    constexpr std::int8_t done = 2;
    if (summoned(dead) != nullptr) {
        return;
    }
    const auto settled = rules::kill_quests_of(dead.creature.kind, combat_rules_ && combat_rules_->is_steam_version());
    if (auto* character = player_character()) {
        for (const auto quest : settled.quests) {
            if (auto& value = character->quests[quest]; value == under_way) {
                value = done;
            }
        }
    }
    if (settled.flag) {
        flags_->set(0, *settled.flag, 0);
    }
}

bool Simulation::use_item(std::size_t place) {
    if (!combat_rules_ || !player_ || player_->character == nullptr || !player_->can_use_items() ||
        player_->casting().is_steady() || player_->casting().is_held()) {
        return false;
    }
    const rules::Inventory inventory(combat_rules_->is_steam_version(), *items_);
    if (!inventory.can_use(*player_->character, place)) {
        return false;
    }
    constexpr std::int32_t fills = 37;
    constexpr std::int32_t heals = 52;
    // Steam `00435460`.
    stop_hiding({});
    const auto& item = items_->item(static_cast<std::size_t>(player_->character->carried[place].item));
    if (item.invoke == data::ItemRecord::as_horn) {
        blow_horn();
        return true;
    }
    start_sound_of({}, item.use_effect == data::ItemRecord::RestoreMagic ? fills : heals);
    const auto used = inventory.use(*player_->character, place, random_);
    player_->use_item(used.busy);
    if (used.healed > 0) {
        report(Combatant{}, Combatant{}, HitReport::Kind::Healed, used.healed);
    }
    return true;
}

void Simulation::apply_fall_damage() {
    const auto& movement = player_->movement;
    const auto height = movement.landed_fall();
    if (!height || !combat_rules_ || player_->character == nullptr ||
        player_->character->status_effects.has(data::Status::Levitates) ||
        depth_in(Liquid::Water, paths_, movement.body(), movement.feet()) > 0.0F) {
        return;
    }
    const int before = player_->character->hit_points;
    player_->land_after(*height, *combat_rules_);
    play_wound({}, before - player_->character->hit_points);
}

// 1.5C `00496ac0`, Steam `004ac530`.
void Simulation::update_breath(float seconds) {
    constexpr std::uint8_t bubbles = 43;
    constexpr float top_margin = 192.0F;
    if (!combat_rules_ || player_->character == nullptr || player_->dead()) {
        return;
    }
    const auto& movement = player_->movement;
    const float height = movement.body().height;
    const auto head = raised(movement.feet(), height - top_margin);
    const float max_tilt = movement.is_steam_version() ? 248.0F : 256.0F;
    const float bent = height / 2.0F * std::max(movement.tilt(), 0.0F) / max_tilt;
    const auto mouth = raised(head, -bent);
    const bool breathes_water = player_->character->status_effects.has(data::Status::BreathOfAir);
    switch (player_->breathe(seconds, !breathes_water && paths_.liquid_at(head) == Liquid::Water,
                             combat_rules_->max_breath(*player_->character))) {
    case PlayerCharacter::Breath::Lasts: break;
    case PlayerCharacter::Breath::Bubbles:
        effect_launches_.push_back({bubbles, mouth, mouth, std::nullopt, std::nullopt, level::player_number});
        break;
    case PlayerCharacter::Breath::Drowns:
        const int damage = combat_rules_->drowning_damage(*player_->character, random_);
        if (player_->lose(damage, *combat_rules_) > 0 && voices_) {
            start_sound(rules::sound_of_drowning(*player_->character), head, level::player_number);
        }
        break;
    }
}

// 1.5C `0053b420`, Steam `0056e610`.
void Simulation::break_prop(std::uint32_t object, double now) {
    constexpr std::int16_t effect_kind = 1;
    constexpr std::uint8_t dust = 113;
    constexpr std::int32_t breaks = 585;
    constexpr Vec3 up{0.0F, 512.0F, 0.0F};
    if (!can_break(object)) {
        return;
    }
    auto& prop = *find_turning_prop(id_of(object));
    prop.turn(true, now);
    const auto& at = prop.prop().position;
    if (prop.kind().breaking == effect_kind) {
        effect_launches_.push_back({dust, at, at + up});
    }
    if (prop.kind().breaking > 0) {
        start_sound(breaks, at + up);
    }
    // Update collision first, so that the broken prop does not block the items that fall out of it.
    prop_move_timer_ = 0.0F;
    move_solids(0.0F, now);
    drop_broken_prop_treasure(prop);
}

// shortcut: an item appears where it lands at once; make it fly there once something else falls through the air.
void Simulation::drop(std::uint16_t item, const Vec3& place, float raised_by, const Vec3& by,
                      std::optional<float> seconds_left, bool with_stars, std::optional<data::ItemMake> make,
                      bool flew, std::optional<data::Character::Carried> carried) {
    constexpr float floor_clearance = 1.0F;
    const auto from = raised(place, headroom(paths_, {}, place, raised_by));
    auto at = slide(paths_, {}, from, by, 0.0F);
    auto floor = floor_near(paths_, at, 0.0F, max_ground_distance);
    if (!floor) {
        at = place;
        floor = floor_near(paths_, from, 0.0F, max_ground_distance);
    }
    if (floor) {
        at.y = floor->height + (level_ == overworld_level ? level::item_ground_clearance : floor_clearance);
    }
    const auto heading = static_cast<float>(random_below(random_, static_cast<std::size_t>(heading_units_per_turn)));
    if (auto made = level::ground_item(item, at, {0.0F, heading, 0.0F}, *items_, *item_models_).item) {
        if (with_stars) {
            made->emitter = level::blue_stars;
        }
        ground_items_.drop({.ground_item = *made,
                            .seconds_left = seconds_left,
                            .make = std::move(make),
                            .flew = flew,
                            .carried = std::move(carried)});
    }
}

void Simulation::attach(const SceneEvents::AttachedItem& wanted) {
    const auto object = wanted.prop.record();
    if (wanted.item == 0) {
        ground_items_.take_from_prop(object);
        return;
    }
    const auto* prop = standing_prop(wanted.prop);
    if (!treasures_ || prop == nullptr || !prop->gem_base) {
        return;
    }
    const auto& base = *prop->gem_base;
    if (const auto made = level::ground_item(wanted.item, level::world_position(base, {}), model::angles_of(base),
                                             *items_, *item_models_)
                              .item) {
        ground_items_.drop({.ground_item = *made, .held_by = wanted.held ? object : 0});
    }
}

std::optional<data::ItemMake> Simulation::found_item_make(std::uint16_t item, int level) {
    return combat_rules_ && combat_rules_->is_steam_version()
               ? rules::rolled_make(items_->item(item), level, combat_rules_->difficulty(), random_)
               : std::nullopt;
}

Vec3 Simulation::random_offset(float min, float max) {
    const auto random = [&](float below) {
        return static_cast<float>(random_below(random_, static_cast<std::size_t>(below)));
    };
    return direction_of(random(heading_units_per_turn)) * (min + random(max - min + 1.0F));
}

void Simulation::drop_broken_prop_treasure(const ActiveProp& prop) {
    constexpr float attacker_offset = 256.0F;
    if (!treasures_) {
        return;
    }
    const auto kind = prop.prop().kind;
    const auto& position = prop.prop().position;
    const auto record = rules::broken_prop_treasure(
        kind, events_ != nullptr ? static_cast<std::size_t>(events_->segment()) : 0, random_);
    const bool lucky = player_->character != nullptr && rules::has_treasure_luck(*player_->character);
    const auto to_attacker = direction_towards(position, player_->movement.feet()) * attacker_offset;
    const auto found = rules::rolled_treasure(record, *treasures_, lucky, random_).items;
    for (const auto item : found) {
        drop(item, position, 2.0F * prop.kind().height + 16.0F, to_attacker + random_offset(128.0F, 256.0F),
             std::nullopt, true);
    }
    if (!found.empty()) {
        start_event_sound({find_sound, id_of(prop.prop().object)});
    }
}

// 1.5C `0053b860`, Steam `0056eaa0`.
void Simulation::drop_container_treasure(const SceneEvents::Treasure& treasure) {
    constexpr std::array<std::size_t, 5> slots{2, 0, 3, 1, 4};
    // How far the push carries an item before it lands.
    constexpr float thrown = 800.0F;
    const auto* container = standing_prop(treasure.prop);
    if (container != nullptr && (container->flags & formats::PropRecord::Container) != 0) {
        start_event_sound({0, treasure.prop});
        start_event_sound({find_sound, treasure.prop});
    }
    if (!treasures_ || container == nullptr || treasure.record == 0) {
        return;
    }
    const auto kind = container->kind;
    const float raised_by = kind == 454 ? 160.0F : kind == 145 ? 1024.0F : 512.0F;
    auto* character = player_ ? player_->character : nullptr;
    const auto found = rules::rolled_treasure(
        treasure.record, *treasures_, character != nullptr && rules::has_treasure_luck(*character), random_);
    auto next = random_below(random_, slots.size());
    for (const auto item : found.items) {
        const float aside = 64.0F * static_cast<float>(slots[next++ % slots.size()]) - 128.0F;
        drop(item, container->position, raised_by,
             direction_of(container->heading + aside) * thrown + random_offset(0.0F, 96.0F), std::nullopt, true,
             found_item_make(item, treasure.level));
    }
    if (growth_ && character != nullptr && found.experience > 0) {
        give_experience(*character, found.experience);
    }
}

bool Simulation::has_lost(const Actor& actor, std::size_t item_model) const {
    if (std::ranges::find(actor.creature.gear, item_model, &level::Attachment::model) == actor.creature.gear.end()) {
        return true;
    }
    return actor.life.dead() && treasures_ && combat_rules_ && !rulesets_.steam_loot &&
           std::ranges::any_of(actor.creature.gear, [&](const level::Attachment& gear) {
               return gear.socket && gear.item != 0 && gear.model == item_model &&
                      !items_->item(gear.item).has(data::ItemRecord::BoundToOwner);
           });
}

void Simulation::drop_carried_items(Actor& actor) {
    if (!treasures_ || !combat_rules_ || summoned(actor) != nullptr) {
        return;
    }
    const auto attached = attached_to(actor.creature);
    auto loot =
        rules::roll_loot({actor.treasure(), actor.creature.body_type, actor.creature.worn, attached, actor.holds},
                         *treasures_, rulesets_.steam_loot, random_);
    drop_beside(actor, loot.dropped);
    drop_beside(actor, loot.unidentified, false);
    if (!loot.dropped.empty() || !loot.unidentified.empty()) {
        start_find_sound(actor.creature.position);
    }
    actor.holds = std::move(loot.on_corpse);
}

void Simulation::drop_corpse_items(const Actor& actor) {
    if (!treasures_ || !combat_rules_) {
        return;
    }
    const auto attached = attached_to(actor.creature);
    const auto left = rules::loot_left_on_corpse(
        {actor.treasure(), actor.creature.body_type, actor.creature.worn, attached}, *items_, rulesets_.steam_loot);
    drop_beside(actor, left);
    if (!left.empty()) {
        start_find_sound(actor.creature.position);
    }
}

void Simulation::drop_beside(const Actor& actor, std::span<const std::uint16_t> items, bool identified) {
    for (const auto item : items) {
        auto make = found_item_make(item, rules::loot_level(actor.level(), random_));
        std::optional<data::Character::Carried> carried;
        if (!identified && items_->item(item).needs_identifying()) {
            carried = {.item = item, .make = make, .identified = false};
        }
        drop_beside(actor.creature.position, item, std::move(make), std::move(carried));
    }
}

// 1.5C `0053d540`, Steam `005709b0`.
void Simulation::drop_beside(const Vec3& feet, std::uint16_t item, std::optional<data::ItemMake> make,
                             std::optional<data::Character::Carried> carried) {
    constexpr float raised_by = 256.0F;
    drop(item, feet, raised_by, random_offset(256.0F, 512.0F), rules::ground_lifetime(items_->item(item)), false,
         std::move(make), false, std::move(carried));
}

bool Simulation::drop_carried(std::size_t place, std::int32_t amount) {
    if (!treasures_ || !combat_rules_ || !player_ || player_->character == nullptr || player_->dead()) {
        return false;
    }
    auto& character = *player_->character;
    // An item without a model would be lost.
    if (place >= character.carried.size() ||
        !level::ground_item(character.carried[place].item, {}, {}, *items_, *item_models_).item) {
        return false;
    }
    auto dropped = rules::Inventory(combat_rules_->is_steam_version(), *items_).drop(character, place, amount);
    if (!dropped) {
        return false;
    }
    drop_beside(player_->movement.feet(), static_cast<std::uint16_t>(dropped->item), dropped->make, dropped);
    return true;
}

// An item that has flown is never picked up (1.5C `0048c4e0`, `00494bf0`; Steam `004365b0`).
bool Simulation::can_be_picked_up(const GroundItems::Item& item) const {
    return items_ != nullptr && !item.flew && item.held_by == 0 && (!item.slot || is_usable_in_slot(*item.slot)) &&
           (item.ground_item.object == 0 || is_usable(item.ground_item.object)) &&
           !items_->item(item.ground_item.item).has(data::ItemRecord::NotPickable);
}

// 1.5C `0042a810`, Steam `004365b0`.
bool Simulation::pick_up(std::uint32_t id) {
    constexpr std::uint8_t bursts = 102;
    constexpr std::int32_t explodes = 14;
    const auto* found = ground_items_.find(id);
    if (found == nullptr || !can_be_picked_up(*found) || !player_ || player_->character == nullptr || player_->dead()) {
        return false;
    }
    auto picked = *ground_items_.take(id);
    const auto& taken = picked.ground_item;
    const auto object = taken.object != 0 ? id_of(taken.object) : formats::SceneObjectId{};
    if (events_ != nullptr) {
        if (picked.slot) {
            events_->empty_slot(*picked.slot);
            std::erase_if(placed_items_, [&](const auto& placed) { return placed.slot == *picked.slot; });
        }
        if (taken.object != 0) {
            events_->operate(object, player_->character);
            // No lock or trap of either game is on an item that lies, so its screen (1.5C `004a95c0`) is left out.
            if (const auto attempt = events_->take_attempt()) {
                conclude(*attempt, rules::LockAttempt::Outcome::Solved);
            }
        }
        if (const auto set = rules::pickup_flag(items_->item(taken.item), events_->segment(), object.value)) {
            flags_->set(set->segment, set->flag, 1);
        }
        if (rules::enables_encounters(items_->item(taken.item))) {
            events_->enable_encounters();
        }
    }
    if (items_->item(taken.item).has(data::ItemRecord::ConsumedWhenPickedUp)) {
        pending_effects_.push_back({bursts, taken.position, taken.position});
        start_sound(explodes, taken.position);
        if (spell_rules_) {
            const rules::SpellEffect fire{.work = rules::SpellEffect::Work::Damage,
                                          .centre = rules::SpellEffect::Centre::Point,
                                          .one_target = false,
                                          .dice = {1, 6, 4},
                                          .radius = {2556},
                                          .full_within = 1536.0F / 2556.0F,
                                          .damage_traits = {.type = data::DamageType::Fire},
                                          .burns = true};
            apply_effect(fire, std::nullopt, taken.position, std::nullopt);
        }
        return false;
    }
    if (!picked.carried) {
        give_player(find(taken.item, std::move(picked.make)));
        return true;
    }
    picked.carried->item = taken.item;
    picked.carried->amount += rules::added_by_alchemy(items_->item(taken.item), *player_->character,
                                                      combat_rules_ && combat_rules_->is_steam_version(), random_);
    give_player(std::move(*picked.carried));
    return true;
}

bool Simulation::take_from(Actor& body, std::size_t which) {
    if (!body.can_be_searched() || which >= body.holds.size() || body.holds[which] == 0 || !player_ ||
        player_->character == nullptr || player_->dead()) {
        return false;
    }
    const auto item = std::exchange(body.holds[which], std::uint16_t{0});
    clear_once_empty(body.holds);
    give_player(find(item, found_item_make(item, rules::loot_level(body.level(), random_))));
    return true;
}

data::Character::Carried Simulation::find(std::uint16_t item, std::optional<data::ItemMake> make) {
    const bool steam_version = combat_rules_ && combat_rules_->is_steam_version();
    return {.item = item,
            .amount = rules::amount_picked_up(items_->item(item), *player_->character, steam_version, random_),
            .make = std::move(make),
            .identified = steam_version};
}

void Simulation::give_player(data::Character::Carried given) {
    auto& character = *player_->character;
    if (items_->item(static_cast<std::size_t>(given.item)).category == data::ItemRecord::Gold) {
        character.gold += given.amount;
        notices_.push_back({.kind = Notice::Kind::Gold, .amount = given.amount});
        return;
    }
    given.identified = given.identified || rules::recognises(character, *items_, given.item);
    notices_.push_back({.kind = Notice::Kind::Item, .item = given});
    character.give(given);
    const bool steam_version = !combat_rules_ || combat_rules_->is_steam_version();
    if (const rules::Inventory inventory(steam_version, *items_); inventory.set_duplicates_aside(character)) {
        const auto is_same_duplicate = [&](const auto& each) { return each.duplicate && each.item == given.item; };
        const auto discarded = inventory.discard_duplicate(character);
        // One that takes the place of another has come to stay (`0044c3c0`).
        if (discarded && is_same_duplicate(*discarded) && std::ranges::none_of(character.carried, is_same_duplicate)) {
            notices_.back().kind = Notice::Kind::Discarded;
        }
    }
    store_new_items();
}

// Steam `0045ed20` and `0045f010`.
void Simulation::store_new_items() {
    if (!combat_rules_ || !player_ || player_->character == nullptr) {
        return;
    }
    auto& character = *player_->character;
    if (!combat_rules_->is_steam_version()) {
        if (items_ != nullptr) {
            rules::Inventory(false, *items_).set_duplicates_aside(character);
        }
        return;
    }
    for (std::size_t place = 0; spell_book_ && place < character.carried.size();) {
        const auto& carried = character.carried[place];
        const bool is_learned = !carried.slot && !carried.learned && spell_book_->learn_from(character, place);
        place += is_learned ? 0 : 1;
    }
    const auto left_over = rules::Inventory(true, *items_).put_in_slots(character);
    for (const auto& carried : left_over) {
        const auto changes = ground_items_.changes();
        drop_beside(player_->movement.feet(), static_cast<std::uint16_t>(carried.item), carried.make, carried);
        if (ground_items_.changes() == changes) {
            // Without a model it cannot lie on the ground.
            character.carried.push_back(carried);
            continue;
        }
        const auto told = std::find_if(notices_.rbegin(), notices_.rend(), [&](const Notice& notice) {
            return notice.kind == Notice::Kind::Item && notice.item.item == carried.item;
        });
        if (told != notices_.rend()) {
            told->kind = Notice::Kind::PackFull;
        } else {
            notices_.push_back({.kind = Notice::Kind::PackFull, .item = carried});
        }
    }
}

void Simulation::run_events(float seconds, const std::optional<Target>& player) {
    std::vector<SceneEvents::Occupant> occupants;
    if (player) {
        occupants.push_back({player->middle(), std::nullopt});
    }
    for (const auto& actor : actors_) {
        if (!actor.life.gone() && !actor.life.dead()) {
            occupants.push_back({actor.middle(), id_of(actor.creature.object)});
        }
    }
    events_->update(
        seconds, level_, occupants,
        [&](formats::SceneObjectId id) {
            return id == id_of(id.record()) &&
                   (dead_.contains(id.record()) || std::ranges::any_of(actors_, [&](const Actor& actor) {
                        return (actor.life.gone() || actor.life.dead()) && actor.creature.object == id.record();
                    }));
        },
        player_character(),
        player_ && player_->dead() ? std::optional(player_->to_target().middle()) : std::nullopt);
    update_spawners(seconds, occupants);
}

Actor* Simulation::creature_with(formats::SceneObjectId id) {
    const auto found =
        std::ranges::find_if(actors_, [&](const Actor& actor) { return id_of(actor.creature.object) == id; });
    return found != actors_.end() ? &*found : nullptr;
}

// shortcut: a creature stays where it is when an event or its script sends it to another level of the segment; move it
// there once several levels run at a time.
void Simulation::teleport_creature(Actor& actor, std::int32_t level, const Vec3& place, bool snaps_to_ground) {
    if (level != level_) {
        return;
    }
    const auto ground = snaps_to_ground ? floor_near(paths_, place, 0.0F, max_ground_distance) : std::nullopt;
    actor.life.set_position({place.x, ground ? ground->height : place.y, place.z});
    actor.moved = true;
}

// Applies what the events of the segment did in this level.
void Simulation::apply_event_outcome(double now) {
    const auto outcome = events_->take_outcome(id_of(0).level());
    for (const auto id : outcome.woken) {
        if (auto* found = creature_with(id)) {
            found->life.wake();
        }
    }
    for (const auto& [id, can_be_hurt] : outcome.vulnerabilities) {
        auto* found = creature_with(id);
        if (found != nullptr && !found->life.dead() && !found->life.status_effects.stone) {
            found->life.set_can_be_hurt(can_be_hurt);
        }
    }
    for (const auto& [id, on, at_rest] : outcome.switched) {
        if (auto* prop = find_turning_prop(id); prop != nullptr && prop->on() != on) {
            prop->turn(on, at_rest ? now - long_ago : now);
        }
    }
    for (const auto id : outcome.opened) {
        if (auto* prop = find_turning_prop(id); prop != nullptr && !prop->on() &&
                                                (prop->kind().flags & formats::PropRecord::Container) != 0) {
            prop->turn(true, now);
        }
    }
    for (const auto& treasure : outcome.treasures) {
        drop_container_treasure(treasure);
    }
    for (const auto& sprung : outcome.sprung) {
        spring(sprung);
    }
    for (const auto& wanted : outcome.ambushes) {
        ambush(wanted);
    }
    for (const auto& [id, shown] : outcome.shown) {
        shown_props_.emplace_back(id.record(), shown);
    }
    for (const auto id : outcome.walked) {
        walked_props_.push_back(id.record());
        sync_with_events(id, now);
    }
    for (const auto id : outcome.changed) {
        changed_props_.push_back(id.record());
        const auto found = std::ranges::find_if(
            props_, [&](const ActiveProp& active) { return active.prop().object == id.record(); });
        if (found != props_.end()) {
            // `move_solids` then takes its collision shape away or puts it back.
            found->set_passable(events_->is_passable(id));
        }
    }
    for (const auto& pushed_out : events_->take_pushes()) {
        push(pushed_out);
    }
    for (const auto& sent : outcome.doors) {
        send(sent);
    }
    for (const auto id : outcome.stopped) {
        if (const auto door = doors_.with_id(id.record())) {
            doors_.stop(*door);
        }
    }
    for (const auto& [door, waypoint, shut] : outcome.waypoints) {
        paths_.shut_door_at(waypoint, shut);
    }
    for (const auto& teleport : outcome.teleports) {
        if (auto* found = creature_with(*teleport.creature)) {
            teleport_creature(*found, teleport.level, teleport.position, teleport.snaps_to_ground);
        }
    }
    for (const auto& wanted : outcome.new_creatures) {
        spawn_one(wanted);
    }
    for (const auto& wanted : outcome.attached) {
        attach(wanted);
    }
    sync_placed_items();
    if (outcome.chess_reset) {
        reset_chess(*outcome.chess_reset);
    }
    for (const auto& move : outcome.chess_moves) {
        move_chessman(move);
    }
    for (const auto& launched : outcome.launched) {
        launch_event_effect(launched);
    }
    for (const auto& sound : outcome.sounds) {
        start_event_sound(sound);
    }
    for (const auto& blast : outcome.blasts) {
        push_away(blast);
    }
    pending_spawns_.insert(pending_spawns_.end(), outcome.spawn_requests.begin(), outcome.spawn_requests.end());
    if (player_) {
        for (const auto& request : std::exchange(pending_spawns_, {})) {
            if (request.monster > 0 || request.monster == -1) {
                spawn({request.monster > 0 ? std::optional(static_cast<std::uint16_t>(request.monster)) : std::nullopt,
                      request.position, request.snaps_to_ground, request.spawn_flags, request.cells, request.count});
            }
        }
    }
}

void Simulation::launch_event_effect(const SceneEvents::Launched& launched) {
    auto from = launched.from;
    if (launched.prop) {
        const auto* prop = standing_prop(*launched.prop);
        if (prop == nullptr || (launched.is_from_bone && !prop->emit_base)) {
            return;
        }
        from = launched.is_from_bone ? *prop->emit_base : prop->position;
    } else if (launched.snaps_to_ground) {
        const auto ground = floor_near(paths_, from, 0.0F, max_ground_distance);
        from.y = ground ? ground->height : from.y;
    }
    const auto to = from + launched.direction;
    start_sound(launched.sound, to);
    if (launched.kind == 0) {
        return;
    }
    if (launched.spell == 0) {
        pending_effects_.push_back({launched.kind, from, to});
    } else if (spell_rules_ && !spell_flights_.launch({.kind = launched.kind, .spell = launched.spell, .from = from,
                                                       .to = to})) {
        apply_spell(launched.spell, std::nullopt, to, std::nullopt);
    }
}

void Simulation::start_sound(std::int32_t number, const Vec3& from, std::optional<std::uint32_t> creature) {
    if (number > 0) {
        sounds_.push_back({.number = number, .from = from, .creature = creature});
    }
}

void Simulation::start_event_sound(const SceneEvents::Sound& sound) {
    if (!sound.prop) {
        sounds_.push_back({.number = sound.number});
        return;
    }
    const auto* prop = standing_prop(*sound.prop);
    if (prop == nullptr) {
        return;
    }
    if (const auto number = sound.number != 0 ? sound.number : prop->sound; number > 0) {
        sounds_.push_back({.number = number,
                           .from = prop->position + Vec3{0.0F, prop->middle, 0.0F},
                           .full_within = SoundStart::prop_full_distance,
                           .silent_beyond = SoundStart::prop_silent_distance});
    }
}

// 1.5C `0045acf0` and `0045ac40`.
void Simulation::start_door_sound(const level::MovingDoors::Leg& leg) {
    constexpr float too_far = 24576.0F;
    const auto row = sounds_of_doors_.find(leg.door);
    if (scene_rules_ == nullptr || row == sounds_of_doors_.end() || row->second >= scene_rules_->door_sounds.size()) {
        return;
    }
    const auto& sounds = scene_rules_->door_sounds[row->second];
    const auto number = leg.is_over ? sounds.arrival : sounds.moving;
    const auto& door = doors_.door(*doors_.with_id(leg.door));
    const auto& box = paths_.level()->models[door.model];
    const auto middle = doors_.placements()[door.model].to_world((box.mins + box.maxs) * 0.5F) *
                        level::world_units_per_level_unit;
    if (number == 0 || (player_ && length(player_->movement.feet() - middle) > too_far)) {
        return;
    }
    sounds_.push_back({.number = number,
                       .from = middle,
                       .full_within = SoundStart::door_full_distance,
                       .door = leg.door,
                       .ends_movement = leg.is_over});
}

std::vector<Simulation::Beam> Simulation::beams() const {
    // shortcut: only the two sockets that the events of the game name; take the others from the table of attachments
    // when a mod joins those.
    constexpr std::int32_t emit_base_socket = 7;
    constexpr std::int32_t gem_base_socket = 20;
    const auto socket_of = [&](formats::SceneObjectId id, std::int32_t socket) -> std::optional<Vec3> {
        const auto* prop = id == id_of(id.record()) ? standing_prop(id) : nullptr;
        if (prop == nullptr) {
            return std::nullopt;
        }
        if (socket == gem_base_socket && prop->gem_base) {
            return level::world_position(*prop->gem_base, {});
        }
        return socket == emit_base_socket ? prop->emit_base : std::nullopt;
    };
    std::vector<Beam> placed;
    for (const auto& beam : events_ != nullptr ? events_->beams() : std::span<const data::SegmentState::Beam>{}) {
        const auto from = socket_of(beam.from, beam.from_socket);
        const auto to = socket_of(beam.to, beam.to_socket);
        if (from && to && beam.kind >= 0) {
            const Vec3 up{0.0F, beam.raised_by, 0.0F};
            placed.push_back({static_cast<std::size_t>(beam.kind), *from + up, *to + up});
        }
    }
    return placed;
}

void Simulation::send(const SceneEvents::SentDoor& sent) {
    if (const auto door = doors_.with_id(sent.door.record())) {
        sounds_of_doors_[sent.door.record()] = static_cast<std::size_t>(std::max(sent.sounds, 0));
        doors_.send(*door, {sent.open, sent.speed, sent.max_distance, sent.loops},
                    sent.with ? doors_.with_id(sent.with->record()) : std::nullopt);
    } else if (!sent.loops) {
        // The game treats a door that the level does not have as already arrived.
        events_->door_arrived(sent.door, sent.open, true, player_character());
    }
}

void Simulation::sync_with_events(formats::SceneObjectId id, double now) {
    // An isle that carries the player. It is not tilted by its circle.
    constexpr std::size_t shadow_isle = 285;
    const auto to = events_->prop_position(id);
    const auto* circle = events_->circle_of(id);
    if (!to || ground_items_.put(id.record(), *to, circle)) {
        return;
    }
    const auto standing = standing_props_.find(id.record());
    if (standing == standing_props_.end() || (standing->second.position == *to && circle == nullptr)) {
        return;
    }
    auto& prop = standing->second;
    const auto by = *to - prop.position;
    prop.position = *to;
    prop.heading = circle != nullptr ? circle->angle : prop.heading;
    if (prop.gem_base) {
        prop.gem_base = model::put_at(*prop.gem_base, level::world_position(*prop.gem_base, {}) + by);
    }
    if (prop.emit_base) {
        prop.emit_base = *prop.emit_base + by;
    }
    const auto found = std::ranges::find_if(
        props_, [&](const ActiveProp& active) { return active.prop().object == id.record(); });
    if (found == props_.end()) {
        return;
    }
    const auto block = block_of(static_cast<std::size_t>(found - props_.begin()));
    const auto was = prop.kind == shadow_isle ? found->solid(now) : std::nullopt;
    if (was && is_player_standing_on(*was)) {
        player_->movement.set_position(player_->movement.feet() + by);
    }
    const auto& angles = found->prop().angles;
    found->put(*to, circle != nullptr
                        ? std::optional(Vec3{prop.kind == shadow_isle ? angles.x : circle->tilt(), circle->angle, angles.z})
                        : std::nullopt);
    if (auto solid = found->solid(now)) {
        obstacles_.set_props(block, {std::move(*solid)});
    }
}

bool Simulation::is_player_standing_on(const SolidProp& prop) const {
    // 1.5C `004a78a0`.
    constexpr float max_height_above_prop = 128.0F;
    if (!player_ || player_->dead()) {
        return false;
    }
    const auto& feet = player_->movement.feet();
    const auto top = level::surface_at(prop.triangles, feet.x, feet.z, feet.y + max_height_above_prop);
    return top && feet.y - *top <= max_height_above_prop;
}

void Simulation::push(const SceneEvents::Push& push) {
    const auto pushed_position = [&](const Body& body, const Vec3& feet) {
        return slide(paths_, body, feet, push.by, Walk::max_step_height);
    };
    if (!push.creature) {
        if (player_) {
            player_->movement.set_position(pushed_position(player_->movement.body(), player_->movement.feet()));
        }
        return;
    }
    const auto found = std::ranges::find_if(
        actors_, [&](const Actor& actor) { return id_of(actor.creature.object) == *push.creature; });
    if (found != actors_.end()) {
        found->life.set_position(pushed_position(found->life.body(), found->life.position()));
        found->moved = true;
    }
}

const Simulation::StandingProp* Simulation::standing_prop(formats::SceneObjectId id) const {
    const auto found = standing_props_.find(id.record());
    return found != standing_props_.end() ? &found->second : nullptr;
}

ActiveProp* Simulation::find_turning_prop(formats::SceneObjectId id) {
    const auto found = std::ranges::find_if(
        props_, [&](const ActiveProp& prop) { return prop.can_turn() && id_of(prop.prop().object) == id; });
    return found != props_.end() ? &*found : nullptr;
}

bool Simulation::use(std::uint32_t object, double now) {
    if (!is_usable(object)) {
        return false;
    }
    if (const auto ladder = ladder_in_reach(object)) {
        player_->movement.climb(*ladder);
        return true;
    }
    if (use_moon_bridge(object)) {
        return true;
    }
    if (events_ != nullptr && events_->operate(id_of(object), player_character())) {
        apply_event_outcome(now);
        return true;
    }
    if (player_ && can_break(object)) {
        player_->strike_at(object);
        return true;
    }
    return false;
}

// 1.5C `00439500`, Steam `00445e70`.
std::optional<Ladder> Simulation::ladder_in_reach(std::uint32_t object) const {
    constexpr float further = 128.0F;
    if (scene_rules_ == nullptr || !player_) {
        return std::nullopt;
    }
    const auto& ladders = scene_rules_->ladders;
    const auto found = std::ranges::find_if(ladders, [&](const data::Ladder& ladder) {
        return ladder.segment == segment_ && std::ranges::find(ladder.props, id_of(object)) != ladder.props.end();
    });
    if (found == ladders.end()) {
        return std::nullopt;
    }
    // On the overworld the heights of a ladder count from its first prop.
    const auto* prop = standing_prop(found->props.front());
    if (prop == nullptr) {
        return std::nullopt;
    }
    const float base = level_ == overworld_level ? prop->position.y : 0.0F;
    const Ladder ladder{raised(found->bottom, base), raised(found->top, base), raised(found->top_exit, base),
                        prop->heading + heading_units_per_turn / 2.0F};
    const float reach = player_->movement.body().radius + prop->radius + further;
    return player_->can_climb(ladder, reach) ? std::optional(ladder) : std::nullopt;
}

std::optional<SceneEvents::Attempt> Simulation::take_attempt() {
    return events_ != nullptr ? events_->take_attempt() : std::nullopt;
}

void Simulation::conclude(const SceneEvents::Attempt& attempt, rules::LockAttempt::Outcome outcome,
                          std::int32_t helper) {
    using Result = rules::LockAttempt::Outcome;
    auto* character = player_character();
    // 1.5C `004ac7d0`, Steam `004c6910`: a lockpick that helped loses one of its stack.
    const bool known = items_ != nullptr && helper > 0 && static_cast<std::size_t>(helper) <= items_->count();
    if (character != nullptr && known && (outcome == Result::Solved || outcome == Result::Failed) &&
        rules::LockAttempt::is_lockpick(items_->item(static_cast<std::size_t>(helper)))) {
        auto& carried = character->carried;
        const auto lockpicks = std::ranges::find(carried, helper, &data::Character::Carried::item);
        if (lockpicks != carried.end() && --lockpicks->amount <= 0) {
            carried.erase(lockpicks);
        }
    }
    if (events_ == nullptr || !events_->conclude(attempt.prop, outcome, rulesets_.steam_locks, character) || !growth_ ||
        character == nullptr) {
        return;
    }
    // 1.5C `0053c650`; Steam `0056f8b0`, and `004530d0` for its Bash.
    const auto skills = rules::LockAttempt::skills(combat_rules_ && combat_rules_->is_steam_version());
    const auto add_skill_experience = [&](int skill, int min_points) {
        const int points = min_points + static_cast<int>(random_below(random_, static_cast<std::size_t>(min_points)));
        growth_->add_skill_experience(*character, static_cast<std::size_t>(skill), points, attempt.level + 2);
    };
    if (outcome == Result::Solved && attempt.effect > 0) {
        add_skill_experience(skills.disarm_trap, attempt.level + 5);
        add_skill_experience(skills.inspect, attempt.level + 5);
    } else if (outcome == Result::Bashed && rulesets_.steam_locks) {
        add_skill_experience(skills.bash, attempt.level + 2);
    }
}

bool Simulation::can_break(std::uint32_t object) const {
    return std::ranges::any_of(
        props_, [&](const ActiveProp& prop) { return prop.can_break() && prop.prop().object == object; });
}

bool Simulation::can_use(std::uint32_t object) const {
    return is_usable(object) &&
           (ladder_in_reach(object) || (events_ != nullptr && events_->can_operate(id_of(object))));
}

bool Simulation::is_usable(std::uint32_t object) const {
    const auto said = events_ != nullptr ? events_->usable(id_of(object)) : std::nullopt;
    const auto* prop = standing_prop(id_of(object));
    return said.value_or(prop == nullptr || prop->usable);
}

// Updates the collision shapes of the props that move.
void Simulation::move_solids(float seconds, double now) {
    prop_move_timer_ -= seconds;
    if (prop_move_timer_ > 0.0F) {
        return;
    }
    prop_move_timer_ = time_between_moves_of_props;
    for (std::size_t i = 0; i < props_.size(); ++i) {
        if (!props_[i].take_changed()) {
            continue;
        }
        if (auto solid = props_[i].solid(now)) {
            obstacles_.set_props(block_of(i), {std::move(*solid)});
        } else {
            obstacles_.drop_props(block_of(i));
        }
    }
}

} // namespace odl::simulation
