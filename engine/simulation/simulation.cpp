#include "engine/simulation/simulation.h"

#include "engine/level/floor.h"
#include "engine/rules/inventory.h"
#include "engine/rules/item_quality.h"
#include "engine/simulation/collision.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <utility>

namespace odl::simulation {

namespace {

using formats::Vec3;

constexpr float longest_step = 1.0F / 30.0F;
// The time between updates of the collision shapes of moving props.
constexpr float time_between_moves_of_props = 0.1F;
// How far below a position the ground is searched for.
constexpr float farthest_ground = 4096.0F;

// Kinds of weapon.
constexpr std::uint16_t thrown_weapon = 1;
constexpr std::uint16_t bow = 2;

// The obstacle blocks of the props: one for all the props of a level that never move, and one for each prop that
// does. The overworld scene numbers the blocks of its own props from 0, and from 0x80000000.
constexpr std::uint32_t still_props = 0;
constexpr std::uint32_t block_of(std::size_t moving) { return static_cast<std::uint32_t>(moving) | 0x40000000U; }
// How long before now a prop is turned that was on already when it was added, so that it is found at rest.
constexpr double long_ago = 60.0;

// What the effects of a blow need to know about the attacker or the target.
struct Side {
    std::uint32_t number = 0;
    std::size_t body_type = 0;
    Vec3 feet;
    float tall = 0;
    float heading = 0;
    std::optional<std::uint8_t> shield_socket;

    // Three quarters up its body (1.5C `00426300`).
    Vec3 chest() const { return feet + Vec3{0.0F, 0.75F * tall, 0.0F}; }
};

Side side_of(const Actor& actor) {
    const auto& creature = actor.creature;
    return {creature.number,   creature.body_type, creature.position,
            actor.life.tall(), creature.heading, creature.shield_socket};
}

Side side_of(const PartyMember& member) {
    const auto& movement = member.movement;
    return {level::first_party_member, member.body_type(), movement.drawn_feet(),
            movement.body().height,    movement.heading(), level::MembersShield};
}

// 1.5C `00426d60`: a guard blocks what comes from within an eighth of a turn to either side of where it faces.
bool is_at_the_guard_of(const Side& struck, const Vec3& from) {
    constexpr float half_the_arc = 128.0F;
    return std::abs(std::remainder(heading_towards(struck.feet, from) - struck.heading, heading_units_per_turn)) <
           half_the_arc;
}

// The unit vector along a heading.
Vec3 way_of(float heading) {
    const float angle = heading * 2.0F * std::numbers::pi_v<float> / heading_units_per_turn;
    return {std::sin(angle), 0.0F, std::cos(angle)};
}

// 1.5C `0041b340`, as `0041ba50` calls it.
Simulation::BlowEffect blood_of(const Side& hurt, std::uint8_t kind) {
    constexpr float before_it = 212.0F;
    const auto from = hurt.chest();
    return {kind, from, from + way_of(hurt.heading) * before_it, hurt.number};
}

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

// The unit vector from one place towards another.
Vec3 way_towards(const Vec3& from, const Vec3& to) {
    const auto way = to - from;
    const float apart = length(way);
    return apart > 0.0F ? way * (1.0F / apart) : Vec3{};
}

// 1.5C `0041b340`, as `00426780` calls it.
Simulation::BlowEffect hit_effect_between(const Side& striker, const Side& struck, std::uint8_t kind) {
    constexpr float apart = 512.0F;
    const auto from = struck.chest();
    return {kind, from, from + way_towards(struck.feet, striker.feet) * apart, struck.number};
}

// 1.5C `00426340`.
Simulation::BlowEffect sparks_between(const Side& striker, const Side& struck, bool blocked) {
    constexpr float up_from_a_shield_of_magic = 1024.0F;
    const auto where = rules::sparks_of(struck.body_type);
    const auto at = struck.feet + way_towards(struck.feet, striker.feet) * where.apart +
                    Vec3{0.0F, striker.chest().y - striker.feet.y - where.lower, 0.0F};
    Simulation::BlowEffect effect{blocked ? where.kind_at_its_guard : where.kind, at, at};
    if (effect.kind != where.kind) {
        effect.to.y += up_from_a_shield_of_magic;
    }
    if (blocked && struck.shield_socket) {
        effect.shield = {struck.number, *struck.shield_socket, striker.chest()};
    }
    return effect;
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
                sent.at_most = was->left;
            }
            send(sent);
        }
    }
    if (items_ != nullptr && item_models_ != nullptr) {
        lying_.resume(state, *items_, *item_models_);
    }
    remembered_ = std::move(state.creatures);
    remembered_broken_ = std::move(state.broken);
    remembered_made_ = std::move(state.made);
    for (const auto& made : remembered_made_) {
        // A saved game can say anything. An encounter adds a few tenths.
        made_[made.number] = {made.flags, std::clamp(made.stronger, 0, 100)};
        next_made_ = std::max(next_made_, made.number + 1);
        spawns_.push_back(
            {made.monster, made.state.position, {0.0F, made.state.heading, 0.0F}, made.flags, made.number});
    }
}

void Simulation::settle(double now) {
    for (const auto object : std::exchange(remembered_broken_, {})) {
        if (can_break(object)) {
            prop_that_turns(id_of(object))->turn(true, now - long_ago);
        }
    }
    if (events_ != nullptr) {
        see_to_the_outcome(now - long_ago);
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
        const auto made = made_.find(actor.creature.number);
        if (made != made_.end() && !actor.life.dead() && !actor.life.gone()) {
            state.made.push_back({actor.creature.kind, made->second.spawn_flags, actor.creature.number,
                                  actor.state(), made->second.stronger});
        }
    }
    for (const auto& prop : props_) {
        if (prop.broken()) {
            state.broken.push_back(prop.prop().object);
        }
    }
    state.broken.insert(state.broken.end(), remembered_broken_.begin(), remembered_broken_.end());
    lying_.put_into(state);
    return state;
}

std::optional<std::size_t> Simulation::add_creature(const level::Creature& creature, const formats::MonsterRecord& kind,
                                                    std::optional<CharacterScript> script,
                                                    const data::ActionTable& actions,
                                                    const data::ItemRecord* weapon) {
    if (creature.dead) {
        dead_.insert(creature.object);
    }
    if (!acts(creature)) {
        return std::nullopt;
    }
    auto& actor = actors_.emplace_back(creature, kind, std::move(script), actions);
    const auto made = made_.find(creature.number);
    if (fights_) {
        actor.arm(*fights_, kind, weapon, *items_, made != made_.end() ? made->second.stronger : 0);
    }
    const auto was = std::ranges::find(remembered_, creature.object, &data::CreatureState::object);
    if (was != remembered_.end() && creature.object != 0) {
        actor.resume(*was);
        std::erase_if(actor.holds, [&](std::uint16_t item) {
            return items_ == nullptr || item == 0 || item > items_->count();
        });
    }
    if (made != made_.end()) {
        made->second.stays = (kind.flags & formats::MonsterRecord::Stays) != 0;
        made->second.bystander = (kind.flags & formats::MonsterRecord::Bystander) != 0;
        const auto saved = std::ranges::find(remembered_made_, creature.number, &data::LevelState::Made::number);
        if (saved != remembered_made_.end()) {
            actor.resume(saved->state);
        } else {
            actor.life.notice();
        }
    }
    actor.stand_in_the_way(obstacles_);
    return actors_.size() - 1;
}

std::vector<std::size_t> Simulation::add_props(std::span<const ModelledProp> props) {
    std::vector<std::size_t> indices;
    std::vector<SolidProp> still;
    for (std::size_t i = 0; i < props.size(); ++i) {
        const auto& [placed, kind, model, second_model] = props[i];
        if ((kind.flags & formats::PropRecord::Container) != 0) {
            add_container(placed.object, {placed.kind, placed.position, placed.angles.y});
        }
        ActiveProp prop(props[i]);
        auto solid = prop.solid(0.0);
        const bool moves_in_the_way = solid && !solid->body && props[i].model.loops();
        if (!prop.can_turn() && !moves_in_the_way) {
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
    if (is_container) {
        add_container(object, {made.prop.kind, made.prop.position, made.prop.angles.y});
    }
    ActiveProp prop(made);
    if (!prop.can_turn()) {
        return false;
    }
    const bool broken = std::erase(remembered_broken_, object) != 0 && prop.can_break();
    if (broken || (events_ != nullptr && events_->has_turned_on(id_of(object), is_container))) {
        prop.turn(true, now - long_ago);
    }
    if (auto solid = prop.solid(now)) {
        obstacles_.set_props(block_of(props_.size()), {std::move(*solid)});
    }
    props_.push_back(std::move(prop));
    return true;
}

formats::SceneObjectId Simulation::id_of(std::uint32_t object) const {
    const auto level = level_ == the_open ? 0U : static_cast<std::uint32_t>(level_);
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

void Simulation::lead(PartyMember leader) {
    leader_ = std::move(leader);
    obstacles_.set_creature(level::first_party_member, leader_->movement.body(), leader_->movement.feet());
}

void Simulation::update(float seconds, double now, const std::optional<Member>& member) {
    doors_moved_ = false;
    walked_props_.clear();
    blow_effects_ = std::exchange(effects_to_come_, {});
    for (float left = seconds; left > 0.0F;) {
        const float taken = std::min(left, longest_step);
        left -= taken;
        // Creatures ignore a dead leader.
        auto alive = leader_ && !leader_->dead() ? std::optional(leader_->as_member()) : std::nullopt;
        if (alive) {
            alive->talks = in_a_talk();
        }
        step(taken, now - left, leader_ ? alive : member);
    }
    for (auto& prop : props_) {
        prop.update(now);
    }
    if (all_doors_sent_ && !doors_.moving()) {
        paths_.open_doors(doors_.are_open());
        all_doors_sent_ = false;
    }
    move_solids(seconds, now);
    if (items_ != nullptr) {
        lying_.pass_time(seconds, leader_ ? std::optional(leader_->movement.feet())
                                  : member ? std::optional(member->feet) : std::nullopt, *items_);
    }
}

// What a door does to those in its way: it carries those standing on it, and pushes those that it meets. One that it
// cannot push blocks it and is crushed. A rotating door waits instead.
level::Clearance Simulation::clear_the_way(const level::Door& door, const std::vector<level::ModelPlacement>& next,
                                           const Vec3& by) {
    constexpr float units = 1.0F / level::world_units_per_level_unit;
    // How far under the feet a door is checked for, to tell whether someone stands on it, in level units (1.5C
    // `00452400`).
    constexpr float underfoot = 4.0F;
    struct Met {
        // Null for the leader.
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
    if (leader_) {
        meet(nullptr, leader_->movement.feet(), leader_->movement.body());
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
            // shortcut: the leader has no hit points to lose until characters can be made.
            if (who.actor != nullptr) {
                who.actor->crush(door.heavy);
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
            who.actor->life.put(who.feet);
        } else {
            leader_->movement.put(who.feet);
        }
    }
    return level::Clearance::Free;
}

void Simulation::move_doors(float seconds) {
    const bool moved = doors_.update(
        seconds, [&](const level::Door& door, const std::vector<level::ModelPlacement>& next, const Vec3& by) {
            return clear_the_way(door, next, by);
        });
    if (moved) {
        obstacles_.set_doors(doors_.placements());
        doors_moved_ = true;
    }
    for (const auto& arrival : doors_.take_arrivals()) {
        if (events_ != nullptr) {
            events_->door_arrived(id_of(arrival.door), arrival.open, arrival.at_the_end);
        }
    }
}

void Simulation::open_doors(bool open) {
    doors_.open(open);
    all_doors_sent_ = true;
}

void Simulation::step(float seconds, double now, const std::optional<Member>& member) {
    move_doors(seconds);
    const auto started_at = leader_ ? leader_->movement.feet() : Vec3{};
    if (leader_) {
        if (fights_ && leader_->character != nullptr) {
            const auto& character = *leader_->character;
            const auto* weapon = rules::weapon_in_hand(character, *items_);
            leader_->face(foe_ahead(fights_->reach_of_a_fight()), weapon != nullptr && weapon->kind == bow);
            leader_->hold_guard(steering_.blocks, fights_->guard());
            const auto held_row = leader_->take_held_row();
            if ((steering_.strikes || held_row) && !rules::holds_ranged_weapon(character, *items_)) {
                strike_with_the_leader(held_row.value_or(0));
            } else if (steering_.strikes && rules::missile_in_hand(character, *items_) != 0) {
                // shortcut: an attack with a magic weapon in hand does nothing; add it with the spells.
                const bool throws = weapon->kind == thrown_weapon;
                leader_->shoot(rules::shot_of_a_member(throws),
                               fights_->wait_after_a_shot(character, *items_, throws));
            }
        }
        if (leader_->character != nullptr) {
            for (auto& carried : leader_->character->carried) {
                carried.cooldown = std::max(carried.cooldown - seconds, 0.0F);
            }
        }
        leader_->update(seconds, now, steering_, paths_);
        steering_.turn = 0.0F;
        steering_.look = 0.0F;
        steering_.jumps = false;
        steering_.strikes = false;
        obstacles_.set_creature(level::first_party_member, leader_->movement.body(), leader_->movement.feet());
        while (const auto landing = leader_->take_blow()) {
            if (landing->prop) {
                break_prop(*landing->prop, now);
            } else {
                land(*landing);
            }
        }
        if (leader_->take_shot()) {
            loose_from_the_leader();
        }
        breathe(seconds);
    }
    if (events_ != nullptr) {
        run_events(seconds, member);
        see_to_the_outcome(now);
    }
    fellows_.clear();
    for (const auto& actor : actors_) {
        fellows_.push_back(actor.as_others_see_it());
    }
    for (std::size_t i = 0; i < actors_.size(); ++i) {
        auto& actor = actors_[i];
        const bool had_moved = std::exchange(actor.moved, false);
        const bool was_gone = actor.life.gone();
        if (is_left_behind(actor)) {
            actor.life.leave();
            actor.moved = true;
        }
        actor.update(seconds, now, paths_, level_, *flags_, member, fellows_);
        while (const auto landing = actor.life.take_blow()) {
            strike(actor, *landing);
        }
        if (actor.life.take_theft()) {
            rob(actor);
        }
        if (actor.take_shot()) {
            loose(i, member);
        }
        if (const auto blood = actor.take_blood()) {
            blow_effects_.push_back(blood_of(side_of(actor), *blood));
        }
        if (actor.take_death()) {
            leave_remains(actor);
        } else if (actor.life.dead() && actor.life.gone() && !was_gone) {
            leave_the_rest(actor);
        }
        if (actor.moved || had_moved) {
            actor.stand_in_the_way(obstacles_);
        }
        actor.moved = actor.moved || had_moved;
    }
    fly(seconds);
    if (leader_) {
        pass_encounter_time(seconds, length(leader_->movement.feet() - started_at));
    }
}

std::optional<std::uint32_t> Simulation::foe_ahead(float reach) const {
    std::optional<std::uint32_t> foe;
    float nearest = std::numeric_limits<float>::infinity();
    for (const auto& actor : actors_) {
        const auto away = actor.life.away_as_a_foe(leader_->as_member(), leader_->movement.heading(), reach,
                                                   fights_->arc_of_a_fight(), paths_);
        if (away && *away < nearest) {
            nearest = *away;
            foe = actor.creature.number;
        }
    }
    return foe;
}

void Simulation::loose(std::size_t shooter, const std::optional<Member>& target) {
    const auto& actor = actors_[shooter];
    if (!target) {
        return;
    }
    Missile missile;
    missile.shooter = shooter;
    missile.lying.item = actor.missile();
    launch(std::move(missile), actor.missile() == actor.creature.ranged_weapon, side_of(actor).chest(),
           target->feet + Vec3{0.0F, 0.75F * target->body.height, 0.0F}, actor.level() + 2);
}

// The game takes whatever the hand shows when the time comes, so a member that has put its ranged weapon away since
// shoots nothing.
void Simulation::loose_from_the_leader() {
    // Without a foe the missile flies this much above where the leader looks, in units of angle.
    constexpr float above_its_look = 32.0F;
    const auto& character = *leader_->character;
    const auto item = rules::missile_in_hand(character, *items_);
    if (item == 0) {
        return;
    }
    const auto* held = rules::carried_in_hand(character, *items_);
    const auto& weapon = items_->item(static_cast<std::size_t>(held->item));
    const bool throws = weapon.kind == thrown_weapon;
    const auto& flying = items_->item(item);
    const auto from = side_of(*leader_).chest();
    // The Steam release looks for a foe as far as the weapon carries (`00437f40`), the Collector's Edition as far as
    // for a blow (`0042c1e0`).
    const auto foe =
        foe_ahead(fights_->is_steam_version() ? static_cast<float>(weapon.range) : fights_->reach_of_a_fight());
    const auto target = std::ranges::find(actors_, foe, [](const Actor& actor) {
        return std::optional(actor.creature.number);
    });
    const float turn = 2.0F * std::numbers::pi_v<float> / heading_units_per_turn;
    const float rise = (above_its_look - leader_->movement.look()) * turn;
    const auto to = target != actors_.end()
                        ? side_of(*target).chest()
                        : from + way_of(leader_->movement.heading()) * std::cos(rise) + Vec3{0.0F, std::sin(rise), 0.0F};
    Missile missile;
    missile.lying.item = item;
    missile.weapon = throws ? fights_->weapon(flying, held->make, held->condition) : fights_->weapon(flying);
    launch(std::move(missile), throws, from, to, 2 * rules::skill_of(character, flying.skill));
}

void Simulation::launch(Missile missile, bool thrown, const Vec3& from, Vec3 to, int steadiness) {
    constexpr float sure_within = 2048.0F;
    constexpr float sure_for_a_level = 512.0F;
    constexpr float longest_flight = 10.0F;
    constexpr float quarter_turn = heading_units_per_turn / 4.0F;
    // The world models of the thrown weapons that fly upright, and of the one that flies sideways (1.5C `0048c550`).
    constexpr std::array<std::size_t, 9> upright{19, 793, 825, 826, 891, 892, 893, 894, 895};
    constexpr std::size_t sideways = 1213;
    if (items_ == nullptr || item_models_ == nullptr) {
        return;
    }
    const float wide = (length(to - from) - sure_within - sure_for_a_level * static_cast<float>(steadiness)) / 8.0F;
    if (wide > 0.0F) {
        const auto astray = [&] {
            return static_cast<float>(random_below(random_, static_cast<std::size_t>(wide))) - wide / 2.0F;
        };
        to = to + Vec3{astray(), astray(), astray()};
    }
    const float rise = std::atan2(to.y - from.y, std::hypot(to.x - from.x, to.z - from.z)) * heading_units_per_turn /
                       (2.0F * std::numbers::pi_v<float>);
    const auto item = missile.lying.item;
    Vec3 angles{-rise, heading_towards(from, to), 0.0F};
    auto lying = level::lying(item, from, angles, *items_, *item_models_).item;
    if (!lying) {
        return;
    }
    if (thrown) {
        angles.x += std::ranges::find(upright, lying->model) != upright.end() ? quarter_turn : 0.0F;
        angles.y -= lying->model == sideways ? quarter_turn : 0.0F;
        lying = level::lying(item, from, angles, *items_, *item_models_).item;
    }
    missile.lying = *lying;
    missile.way = way_towards(from, to);
    missile.seconds_left = longest_flight;
    missiles_.push_back(std::move(missile));
}

void Simulation::fly(float seconds) {
    constexpr float speed = 16384.0F;
    constexpr float sinking_speed = 1024.0F;
    constexpr float width = 128.0F;
    // 1.5C `0053cc90`, Steam `00570060`: an arrow that meets the world is gone at once.
    constexpr float time_a_thrown_weapon_lies = 5.0F;
    constexpr float back_from_a_wall = 64.0F;
    std::erase_if(missiles_, [&](Missile& missile) {
        auto& lying = missile.lying;
        auto by = missile.way * (speed * seconds);
        if (missile.passed) {
            by.y = -sinking_speed * seconds;
        }
        const auto to = lying.position + by;
        if (const auto met = paths_.meets(lying.position, to)) {
            if (items_->item(lying.item).category != data::ItemRecord::Ammunition) {
                drop(lying.item, *met - missile.way * back_from_a_wall, 0.0F, {}, time_a_thrown_weapon_lies, false,
                     std::nullopt, true);
            }
            return true;
        }
        const auto shooter = missile.shooter ? actors_[*missile.shooter].creature.number : level::first_party_member;
        const auto met = obstacles_.first_creature_on(lying.position, to, width, shooter);
        if (met && met != missile.passed) {
            if (land(missile, *met)) {
                return true;
            }
            // It goes back to where it was before the step.
            missile.passed = met;
            return false;
        }
        missile.seconds_left -= seconds;
        lying = *level::lying(lying.item, to, lying.angles, *items_, *item_models_).item;
        return missile.seconds_left <= 0.0F;
    });
}

bool Simulation::land(const Missile& missile, std::uint32_t on) {
    if (!fights_) {
        return false;
    }
    if (on == level::first_party_member) {
        return land_on_the_leader(missile);
    }
    const auto target = std::ranges::find(actors_, on, [](const Actor& actor) { return actor.creature.number; });
    return target != actors_.end() && land_on(*target, missile);
}

bool Simulation::land_on(Actor& target, const Missile& missile) {
    // The game takes this much off the distance for each level of a member's skill with the missile.
    constexpr float nearer_for_a_level = 1024.0F;
    using End = rules::Blow::End;
    const auto& flying = items_->item(missile.lying.item);
    const auto struck = side_of(target);
    const auto range = static_cast<float>(flying.range);
    if (missile.shooter) {
        auto& shooter = actors_[*missile.shooter];
        auto fighter = target.fighter();
        fighter.guards = target.life.guards() && is_at_the_guard_of(struck, shooter.creature.position);
        const auto blow = shooter.shoot(*fights_, fighter, length(struck.feet - shooter.creature.position) - range);
        target.suffer(blow);
        return blow.end == End::Hit || blow.end == End::Blocked;
    }
    if (leader_->character == nullptr) {
        return false;
    }
    auto& character = *leader_->character;
    const auto shooter = side_of(*leader_);
    const auto striker = fights_->member(character, *items_);
    const float beyond = length(struck.feet - shooter.feet) - range -
                         nearer_for_a_level * static_cast<float>(rules::skill_of(character, flying.skill));
    const auto blow = target.be_struck(*fights_, striker, missile.weapon,
                                       target.life.guards() && is_at_the_guard_of(struck, shooter.feet), beyond);
    if (!blow) {
        return false;
    }
    if (blow->throws_sparks()) {
        blow_effects_.push_back(sparks_between(shooter, struck, blow->meets_shield()));
    }
    if (const auto kind = rules::hit_effect_of(flying, striker); kind && blow->shows_hit_effect()) {
        blow_effects_.push_back(hit_effect_between(shooter, struck, *kind));
    }
    reward(blow->end, flying.skill, target);
    return blow->end == End::Hit || blow->end == End::Blocked;
}

bool Simulation::land_on_the_leader(const Missile& missile) {
    // The missiles that push whoever they meet, and make it reel when they do no damage.
    constexpr std::array<std::uint16_t, 2> pushing{324, 356};
    if (!missile.shooter || !leader_ || leader_->character == nullptr || leader_->dead()) {
        return false;
    }
    using End = rules::Blow::End;
    auto& actor = actors_[*missile.shooter];
    const auto& feet = leader_->movement.feet();
    auto target = fights_->member(*leader_->character, *items_);
    target.guards = leader_->guards() && is_at_the_guard_of(side_of(*leader_), actor.creature.position);
    const auto range = static_cast<float>(items_->item(missile.lying.item).range);
    const auto blow = actor.shoot(*fights_, target, length(feet - actor.creature.position) - range);
    // A missile wears a shield and armour in the Steam release alone (`0042d9b0`; 1.5C `00428ba0` wears neither).
    if (fights_->is_steam_version()) {
        fights_->wear_shield(*leader_->character, *items_, blow, random_);
        fights_->wear_armour(*leader_->character, *items_, blow, random_);
    }
    if (blow.harm > 0) {
        leader_->lose(blow.harm, *fights_);
        blow_effects_.push_back(blood_of(side_of(*leader_), kinds_of_blood.front()));
    }
    if (blow.throws_sparks()) {
        blow_effects_.push_back(sparks_between(side_of(actor), side_of(*leader_), blow.meets_shield()));
    }
    if (std::ranges::find(pushing, missile.lying.item) != pushing.end()) {
        if (blow.throws_sparks()) {
            leader_->feel(*fights_);
        }
        const rules::Blow felt{End::Hit, 0, blow.end == End::Hit ? blow.force / 2 : blow.force};
        leader_->movement.push(way_towards(actor.creature.position, feet) *
                               rules::push_of(felt, actor.fighter(), target));
    }
    return blow.end == End::Hit || blow.end == End::Blocked;
}

void Simulation::rob(Actor& actor) {
    if (!leader_ || leader_->character == nullptr || leader_->dead() ||
        !actor.life.reaches_to_rob(leader_->as_member())) {
        return;
    }
    auto& victim = *leader_->character;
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
    const auto pile = rules::theft::pile(gold);
    const bool holds_it = actor.holds.size() < level::max_worn;
    if (holds_it && items_ != nullptr && pile <= items_->count()) {
        actor.holds.push_back(pile);
    }
    if (!holds_it || static_cast<int>(roll(100)) < rules::theft::chance_to_run_off(thief_level)) {
        actor.life.run_off(paths_);
    }
}

void Simulation::strike(Actor& actor, const Landing& landing) {
    if (!fights_ || !leader_ || leader_->character == nullptr || leader_->dead() ||
        !(landing.sweeps ||
          actor.life.reaches(leader_->as_member(), landing.bonus.more_reach, landing.second_weapon))) {
        return;
    }
    const auto& movement = leader_->movement;
    auto target = fights_->member(*leader_->character, *items_);
    target.guards = leader_->guards() && is_at_the_guard_of(side_of(*leader_), actor.creature.position);
    const auto blow = actor.strike(*fights_, target, landing.bonus, landing.second_weapon);
    fights_->wear_shield(*leader_->character, *items_, blow, random_);
    fights_->wear_armour(*leader_->character, *items_, blow, random_);
    if (blow.harm > 0) {
        leader_->lose(blow.harm, *fights_, rules::is_felt_though_stopped(actor.creature.body_type));
        blow_effects_.push_back(blood_of(side_of(*leader_), kinds_of_blood.front()));
    }
    if (blow.throws_sparks()) {
        blow_effects_.push_back(
            sparks_between(side_of(actor), side_of(*leader_), blow.meets_shield()));
        if (rules::is_felt_though_stopped(actor.creature.body_type)) {
            leader_->feel(*fights_);
        }
    }
    if (const auto kind = actor.hit_effect(landing.second_weapon); kind && blow.shows_hit_effect()) {
        blow_effects_.push_back(hit_effect_between(side_of(actor), side_of(*leader_), *kind));
    }
    leader_->movement.push(way_towards(actor.creature.position, movement.feet()) *
                           rules::push_of(blow, actor.fighter(), target, landing.pushes_less));
}

// The item id that the game gives an empty hand.
constexpr std::size_t empty_hand = 1;

// The leader starts the next move of its combo (1.5C `0042cbb0`, Steam `004389d0`). A sweep of the move reaches the
// creatures that are inside its arc now, within the reach of the weapon in the main hand (1.5C `004181f0`).
void Simulation::strike_with_the_leader(std::uint8_t held_row) {
    constexpr int skilled_from = 5;
    const auto& character = *leader_->character;
    if (items_->count() < empty_hand) {
        return;
    }
    const auto* in_hand = rules::carried_in_hand(character, *items_);
    const auto& held = items_->item(in_hand != nullptr ? static_cast<std::size_t>(in_hand->item) : empty_hand);
    const auto member = leader_->as_member();
    const auto in_arc = [&](const rules::Hit::Sweep& sweep) {
        std::vector<Swept> reached;
        for (std::size_t i = 0; i < actors_.size(); ++i) {
            const float towards = heading_towards(member.feet, actors_[i].creature.position);
            const auto along = rules::met_along(sweep, towards - leader_->movement.heading());
            // Asked as for a blow of a member that faces the creature, since the arc is that of the sweep.
            if (along && actors_[i].life.away_from_a_blow(member, towards, static_cast<float>(held.reach), paths_)) {
                reached.push_back({i, *along});
            }
        }
        return reached;
    };
    leader_->strike(fights_->wait_after_a_blow(character, *items_),
                    fights_->quickness_of_swings(character, leader_->style()),
                    {.steam_version = fights_->is_steam_version(),
                     .row = held_row,
                     .skilled = rules::skill_of(character, held.skill) >= skilled_from},
                    in_arc);
}

// A hit of the leader's attack lands: on the creature that its sweep reached, or on the one that is ahead now (1.5C
// `00417e90`). The second hit of a move is dealt with the weapon in the second hand of a member that holds two.
void Simulation::land(const MemberLanding& landing) {
    constexpr std::uint8_t light_pair = 3;
    constexpr std::uint8_t medium_pair = 4;
    if (!fights_ || leader_->character == nullptr || leader_->dead() || items_->count() < empty_hand ||
        rules::holds_ranged_weapon(*leader_->character, *items_)) {
        return;
    }
    const auto& character = *leader_->character;
    const bool pair = leader_->style() == light_pair || leader_->style() == medium_pair;
    const auto* second = landing.second && pair ? rules::carried_in_second_hand(character, *items_) : nullptr;
    const auto* in_hand = second != nullptr ? second : rules::carried_in_hand(character, *items_);
    const auto& held = items_->item(in_hand != nullptr ? static_cast<std::size_t>(in_hand->item) : empty_hand);
    const auto weapon = in_hand != nullptr ? fights_->weapon(held, in_hand->make, in_hand->condition)
                                           : fights_->weapon(held);
    Actor* met = nullptr;
    if (landing.swept) {
        met = *landing.swept < actors_.size() && !actors_[*landing.swept].life.dead() ? &actors_[*landing.swept]
                                                                                    : nullptr;
    } else {
        const float reach = static_cast<float>(held.reach) + landing.bonus.more_reach;
        float nearest = std::numeric_limits<float>::infinity();
        for (auto& actor : actors_) {
            const auto away =
                actor.life.away_from_a_blow(leader_->as_member(), leader_->movement.heading(), reach, paths_);
            if (away && *away < nearest) {
                nearest = *away;
                met = &actor;
            }
        }
    }
    if (met == nullptr) {
        return;
    }
    const auto striker = rules::with_style(
        fights_->striker(character, *items_, held, landing.style, landing.second), landing.bonus);
    const bool at_its_guard =
        met->life.guards() && is_at_the_guard_of(side_of(*met), leader_->movement.feet());
    const auto target = met->fighter();
    const auto blow = met->be_struck(*fights_, striker, weapon, at_its_guard);
    if (blow && blow->throws_sparks()) {
        blow_effects_.push_back(
            sparks_between(side_of(*leader_), side_of(*met), blow->meets_shield()));
    }
    if (const auto kind = rules::hit_effect_of(held, striker); kind && blow && blow->shows_hit_effect()) {
        blow_effects_.push_back(hit_effect_between(side_of(*leader_), side_of(*met), *kind));
    }
    if (blow) {
        fights_->wear_weapon(*leader_->character, *items_, *blow, target, random_, second != nullptr);
        met->life.push(way_towards(leader_->movement.feet(), met->creature.position) *
                       rules::push_of(*blow, striker, met->fighter(), landing.pushes_less));
        const bool of_kung_fu = rules::counts_kung_fu(landing.style);
        reward(blow->end, of_kung_fu ? static_cast<std::size_t>(fights_->skills().kung_fu) : held.skill, *met);
    }
}

// The leader practises the skill of an attack that got to `target`, and is paid if the attack killed it.
void Simulation::reward(rules::Blow::End end, std::size_t skill, const Actor& target) {
    using End = rules::Blow::End;
    if (!growth_) {
        return;
    }
    // The Steam release gives the practice before the shield and the armour are asked (`0042b0d0`), the Collector's
    // Edition after both (`00426d60`).
    if (end == End::Hit || (fights_->is_steam_version() && end == End::Blocked)) {
        growth_->practise_attack(*leader_->character, skill, target.fighter().level, random_);
    }
    if (target.life.dead()) {
        growth_->earn(*leader_->character, target.worth());
    }
}

bool Simulation::use_item(std::size_t place) {
    if (!fights_ || !leader_ || leader_->character == nullptr || !leader_->can_use_items()) {
        return false;
    }
    const rules::Inventory inventory(fights_->is_steam_version(), *items_);
    if (!inventory.can_use(*leader_->character, place)) {
        return false;
    }
    leader_->use_item(inventory.use(*leader_->character, place, random_));
    return true;
}

// 1.5C `00496ac0`, Steam `004ac530`.
// shortcut: Breath of Air does not keep the breath full; check for it once a member has statuses.
void Simulation::breathe(float seconds) {
    constexpr std::uint8_t bubbles = 43;
    constexpr float under_its_top = 192.0F;
    if (!fights_ || leader_->character == nullptr || leader_->dead()) {
        return;
    }
    const auto& movement = leader_->movement;
    const float height = movement.body().height;
    const float bent = height / 2.0F * movement.look() / (fights_->is_steam_version() ? 248.0F : 256.0F);
    const auto head = raised(movement.feet(), height - under_its_top - bent);
    switch (leader_->breathe(seconds, paths_.liquid_at(head) == Liquid::Water,
                             fights_->most_breath(*leader_->character))) {
    case PartyMember::Breath::Lasts: break;
    case PartyMember::Breath::Bubbles:
        blow_effects_.push_back({bubbles, head, head, std::nullopt, std::nullopt, level::first_party_member});
        break;
    case PartyMember::Breath::Drowns:
        leader_->lose(fights_->harm_of_drowning(*leader_->character, random_), *fights_);
        break;
    }
}

// 1.5C `0053b420`, Steam `0056e610`.
void Simulation::break_prop(std::uint32_t object, double now) {
    constexpr std::int16_t with_an_effect = 1;
    constexpr std::uint8_t dust = 113;
    constexpr Vec3 up{0.0F, 512.0F, 0.0F};
    if (!can_break(object)) {
        return;
    }
    auto& prop = *prop_that_turns(id_of(object));
    prop.turn(true, now);
    if (prop.kind().breaking == with_an_effect) {
        const auto& at = prop.prop().position;
        blow_effects_.push_back({dust, at, at + up});
    }
    // Update collision first, so that the broken prop does not block the items that fall out of it.
    until_props_move_ = 0.0F;
    move_solids(0.0F, now);
    drop_from_a_broken_prop(prop);
}

// shortcut: an item appears where it lands at once; make it fly there once something else falls through the air.
void Simulation::drop(std::uint16_t item, const Vec3& place, float raised_by, const Vec3& by,
                      std::optional<float> seconds_left, bool with_stars, std::optional<data::ItemMake> make,
                      bool flew) {
    constexpr float over_a_floor = 1.0F;
    const auto from = raised(place, headroom(paths_, {}, place, raised_by));
    auto at = slide(paths_, {}, from, by, 0.0F);
    auto floor = floor_near(paths_, at, 0.0F, farthest_ground);
    if (!floor) {
        at = place;
        floor = floor_near(paths_, from, 0.0F, farthest_ground);
    }
    if (floor) {
        at.y = floor->height + (level_ == the_open ? level::item_over_the_ground : over_a_floor);
    }
    const auto heading = static_cast<float>(random_below(random_, static_cast<std::size_t>(heading_units_per_turn)));
    if (auto made = level::lying(item, at, {0.0F, heading, 0.0F}, *items_, *item_models_).item) {
        if (with_stars) {
            made->emitter = level::blue_stars;
        }
        lying_.drop(*made, seconds_left, std::move(make), flew);
    }
}

std::optional<data::ItemMake> Simulation::make_of_a_find(std::uint16_t item, int level) {
    return fights_ && fights_->is_steam_version()
               ? rules::rolled_make(items_->item(item), level, random_)
               : std::nullopt;
}

Vec3 Simulation::somewhere(float least, float most) {
    const auto random = [&](float below) {
        return static_cast<float>(random_below(random_, static_cast<std::size_t>(below)));
    };
    return way_of(random(heading_units_per_turn)) * (least + random(most - least + 1.0F));
}

void Simulation::drop_from_a_broken_prop(const ActiveProp& prop) {
    constexpr float towards_the_striker = 256.0F;
    if (!treasures_) {
        return;
    }
    const auto& [kind, model, position, angles, transform, hidden, second, stopped, object] = prop.prop();
    const auto record = rules::treasure_of_a_broken_prop(
        kind, events_ != nullptr ? static_cast<std::size_t>(events_->segment()) : 0, random_);
    const bool lucky = leader_->character != nullptr && rules::finds_better_treasure(*leader_->character);
    const auto to_the_striker = way_towards(position, leader_->movement.feet()) * towards_the_striker;
    for (const auto item : rules::rolled_treasure(record, *treasures_, lucky, random_).items) {
        drop(item, position, 2.0F * prop.kind().height + 16.0F, to_the_striker + somewhere(128.0F, 256.0F),
             std::nullopt, true);
    }
}

// 1.5C `0053b860`, Steam `0056eaa0`.
void Simulation::drop_from_a_container(const SceneEvents::Treasure& treasure) {
    constexpr std::array<std::size_t, 5> slots{2, 0, 3, 1, 4};
    // How far the push carries an item before it lands.
    constexpr float thrown = 800.0F;
    const auto container = containers_.find(treasure.prop.record());
    if (!treasures_ || container == containers_.end()) {
        return;
    }
    const auto& [kind, position, heading] = container->second;
    const float raised_by = kind == 454 ? 160.0F : kind == 145 ? 1024.0F : 512.0F;
    auto* character = leader_ ? leader_->character : nullptr;
    const auto found = rules::rolled_treasure(
        treasure.record, *treasures_, character != nullptr && rules::finds_better_treasure(*character), random_);
    auto next = random_below(random_, slots.size());
    for (const auto item : found.items) {
        const float aside = 64.0F * static_cast<float>(slots[next++ % slots.size()]) - 128.0F;
        drop(item, position, raised_by, way_of(heading + aside) * thrown + somewhere(0.0F, 96.0F), std::nullopt,
             true, make_of_a_find(item, treasure.level));
    }
    if (growth_ && character != nullptr && found.experience > 0) {
        growth_->earn(*character, found.experience);
    }
}

bool Simulation::has_lost(const Actor& actor, std::size_t item_model) const {
    if (std::ranges::find(actor.creature.gear, item_model, &level::Attachment::model) == actor.creature.gear.end()) {
        return true;
    }
    return actor.life.dead() && treasures_ && fights_ && !fights_->is_steam_version() &&
           std::ranges::any_of(actor.creature.gear, [&](const level::Attachment& gear) {
               return gear.socket && gear.item != 0 && gear.model == item_model &&
                      !items_->item(gear.item).has(data::ItemRecord::BoundToOwner);
           });
}

void Simulation::leave_remains(Actor& actor) {
    if (!treasures_ || !fights_) {
        return;
    }
    const auto attached = attached_to(actor.creature);
    auto remains = rules::remains_of({actor.treasure(), actor.creature.body_type, actor.creature.worn, attached},
                                     *treasures_, fights_->is_steam_version(), random_);
    drop_beside(actor, remains.beside);
    actor.holds = std::move(remains.on_the_body);
}

void Simulation::leave_the_rest(const Actor& actor) {
    if (!treasures_ || !fights_) {
        return;
    }
    const auto attached = attached_to(actor.creature);
    drop_beside(actor,
                rules::left_by_a_body({actor.treasure(), actor.creature.body_type, actor.creature.worn, attached},
                                    *items_, fights_->is_steam_version()));
}

// 1.5C `0053d540`, Steam `005709b0`.
void Simulation::drop_beside(const Actor& actor, std::span<const std::uint16_t> items) {
    constexpr float raised_by = 256.0F;
    for (const auto item : items) {
        drop(item, actor.creature.position, raised_by, somewhere(256.0F, 512.0F),
             rules::seconds_to_lie(items_->item(item)), false,
             make_of_a_find(item, rules::level_of_remains(actor.level(), random_)));
    }
}

// shortcut: an item that has flown is never picked up, as in the Steam release (`004365b0`). The routine of the
// Collector's Edition does not ask (`0042a810`); follow it once the original is seen to hand a thrown weapon back.
bool Simulation::can_be_picked_up(const LyingItems::Item& item) const {
    return items_ != nullptr && !item.flew && !items_->item(item.lying.item).has(data::ItemRecord::CannotBePickedUp);
}

// 1.5C `0042a810`, Steam `004365b0`.
// shortcut: an item that is consumed hurts nobody around it; make it do so once effects deal damage.
std::optional<Simulation::Got> Simulation::pick_up(std::uint32_t id) {
    constexpr std::uint8_t bursts = 102;
    const auto* found = lying_.find(id);
    if (found == nullptr || !can_be_picked_up(*found) || !leader_ || leader_->character == nullptr ||
        leader_->dead()) {
        return std::nullopt;
    }
    auto picked = *lying_.take(id);
    const auto& taken = picked.lying;
    const auto object = taken.object != 0 ? id_of(taken.object) : formats::SceneObjectId{};
    if (events_ != nullptr) {
        if (taken.object != 0) {
            events_->operate(object);
        }
        if (const auto set = rules::flag_of_a_pickup(items_->item(taken.item), events_->segment(), object.value)) {
            flags_->set(set->segment, set->flag, 1);
        }
        if (rules::turns_encounters_on(items_->item(taken.item))) {
            events_->turn_encounters_on();
        }
    }
    if (items_->item(taken.item).has(data::ItemRecord::ConsumedWhenPickedUp)) {
        effects_to_come_.push_back({bursts, taken.position, taken.position});
        return std::nullopt;
    }
    return give_to_the_leader(taken.item, std::move(picked.make));
}

std::optional<Simulation::Got> Simulation::take_from(Actor& body, std::size_t which) {
    if (!body.can_be_searched() || which >= body.holds.size() || !leader_ || leader_->character == nullptr ||
        leader_->dead()) {
        return std::nullopt;
    }
    const auto item = body.holds[which];
    body.holds.erase(body.holds.begin() + static_cast<std::ptrdiff_t>(which));
    return give_to_the_leader(item, make_of_a_find(item, rules::level_of_remains(body.level(), random_)));
}

Simulation::Got Simulation::give_to_the_leader(std::uint16_t number, std::optional<data::ItemMake> make) {
    const auto& item = items_->item(number);
    auto& member = *leader_->character;
    const auto amount =
        rules::amount_picked_up(item, member, fights_ && fights_->is_steam_version(), random_);
    const bool gold = item.category == data::ItemRecord::Gold;
    if (gold) {
        member.gold += amount;
    } else {
        member.give(number, amount, std::move(make));
    }
    return {number, amount, gold};
}

void Simulation::run_events(float seconds, const std::optional<Member>& member) {
    std::vector<SceneEvents::Occupant> occupants;
    if (member) {
        occupants.push_back({member->middle(), std::nullopt});
    }
    for (const auto& actor : actors_) {
        if (!actor.life.gone() && !actor.life.dead()) {
            occupants.push_back({actor.middle(), id_of(actor.creature.object)});
        }
    }
    events_->update(seconds, level_, occupants, [&](formats::SceneObjectId id) {
        return id == id_of(id.record()) &&
               (dead_.contains(id.record()) || std::ranges::any_of(actors_, [&](const Actor& actor) {
                    return (actor.life.gone() || actor.life.dead()) && actor.creature.object == id.record();
                }));
    });
}

// Applies what the events of the segment did in this level.
void Simulation::see_to_the_outcome(double now) {
    const auto outcome = events_->take_outcome(id_of(0).level());
    for (const auto id : outcome.woken) {
        const auto found =
            std::ranges::find_if(actors_, [&](const Actor& actor) { return id_of(actor.creature.object) == id; });
        if (found != actors_.end()) {
            found->life.wake();
        }
    }
    for (const auto& [id, on, at_rest] : outcome.switched) {
        if (auto* prop = prop_that_turns(id); prop != nullptr && prop->on() != on) {
            prop->turn(on, at_rest ? now - long_ago : now);
        }
    }
    for (const auto id : outcome.opened) {
        if (auto* prop = prop_that_turns(id); prop != nullptr && !prop->on() &&
                                              (prop->kind().flags & formats::PropRecord::Container) != 0) {
            prop->turn(true, now);
        }
    }
    for (const auto& treasure : outcome.treasures) {
        drop_from_a_container(treasure);
    }
    for (const auto& [id, shown] : outcome.shown) {
        shown_props_.emplace_back(id.record(), shown);
    }
    for (const auto id : outcome.walked) {
        walked_props_.push_back(id.record());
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
    for (const auto& moved : outcome.moved) {
        const auto found = std::ranges::find_if(
            actors_, [&](const Actor& actor) { return id_of(actor.creature.object) == moved.creature; });
        // shortcut: a creature stays where it is when an event sends it to another level of the segment; move it
        // there once several levels run at a time.
        if (found == actors_.end() || moved.level != level_) {
            continue;
        }
        const auto ground = moved.onto_the_ground ? floor_near(paths_, moved.position, 0.0F, farthest_ground)
                                                  : std::nullopt;
        found->life.put({moved.position.x, ground ? ground->height : moved.position.y, moved.position.z});
        found->moved = true;
    }
    asked_for_.insert(asked_for_.end(), outcome.made.begin(), outcome.made.end());
    if (leader_) {
        for (const auto& made : std::exchange(asked_for_, {})) {
            if (made.monster > 0 || made.monster == -1) {
                make({made.monster > 0 ? std::optional(static_cast<std::uint16_t>(made.monster)) : std::nullopt,
                      made.position, made.onto_the_ground, made.spawn_flags, made.cells, made.count});
            }
        }
    }
}

void Simulation::send(const SceneEvents::SentDoor& sent) {
    if (const auto door = doors_.with_id(sent.door.record())) {
        doors_.send(*door, {sent.open, sent.speed, sent.at_most, sent.on_and_on},
                    sent.with ? doors_.with_id(sent.with->record()) : std::nullopt);
    } else if (!sent.on_and_on) {
        // The game treats a door that the level does not have as already arrived.
        events_->door_arrived(sent.door, sent.open, true);
    }
}

ActiveProp* Simulation::prop_that_turns(formats::SceneObjectId id) {
    const auto found = std::ranges::find_if(
        props_, [&](const ActiveProp& prop) { return prop.can_turn() && id_of(prop.prop().object) == id; });
    return found != props_.end() ? &*found : nullptr;
}

bool Simulation::use(std::uint32_t object, double now) {
    if (events_ != nullptr && events_->operate(id_of(object))) {
        see_to_the_outcome(now);
        return true;
    }
    if (leader_ && can_break(object)) {
        leader_->strike_at(object);
        return true;
    }
    return false;
}

bool Simulation::can_break(std::uint32_t object) const {
    return std::ranges::any_of(
        props_, [&](const ActiveProp& prop) { return prop.can_break() && prop.prop().object == object; });
}

bool Simulation::can_use(std::uint32_t object) const {
    return events_ != nullptr && events_->can_operate(id_of(object));
}

// Updates the collision shapes of the props that move.
void Simulation::move_solids(float seconds, double now) {
    until_props_move_ -= seconds;
    if (until_props_move_ > 0.0F) {
        return;
    }
    until_props_move_ = time_between_moves_of_props;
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
