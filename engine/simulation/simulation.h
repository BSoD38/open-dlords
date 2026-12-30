#pragma once

#include "engine/data/segment_state.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_navigation.h"
#include "engine/level/doors.h"
#include "engine/rules/fight.h"
#include "engine/rules/growth.h"
#include "engine/rules/treasure.h"
#include "engine/simulation/active_prop.h"
#include "engine/simulation/actor.h"
#include "engine/simulation/lying_items.h"
#include "engine/simulation/party_member.h"
#include "engine/simulation/scene_events.h"
#include "engine/simulation/walking.h"
#include "engine/simulation/world_flags.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace odl::simulation {

// The running state of a level or of the overworld: its creatures, the props that turn or move, its doors, and the
// effects of the scene logic. Everything that it is made from has to outlive it.
class Simulation {
public:
    // The effect of a blow: its kind, and the positions that it is launched from and to.
    struct BlowEffect {
        // When set, this replaces `to`: the effect appears in front of a shield, towards the attacker. It names the
        // number of the creature that holds the shield, and the shield's socket on its body.
        struct Shield {
            std::uint32_t creature = 0;
            std::uint8_t socket = 0;
            formats::Vec3 struck_from;
        };

        std::uint8_t kind = 0;
        formats::Vec3 from;
        formats::Vec3 to;
        // The number of the creature that the effect stays with.
        std::optional<std::uint32_t> creature{};
        std::optional<Shield> shield{};
        // The number of the creature that the effect comes from.
        std::optional<std::uint32_t> source{};
    };

    // An item in flight: an arrow, or a thrown weapon (1.5C `0048c7c0`, Steam `004a3ae0`). It is not saved.
    struct Missile {
        // The index in `actors()` of the creature that shot it. Nothing for the leader.
        std::optional<std::size_t> shooter;
        // The item as it is drawn now.
        level::LyingItem lying;
        // The direction of its flight, a unit vector.
        formats::Vec3 way;
        float seconds_left = 0;
        // The damage and accuracy of a missile of the leader. A creature keeps those of its own.
        rules::Weapon weapon{};
        // The number of the creature that it has gone by without hitting it, which it does not meet again. From then
        // on it sinks.
        std::optional<std::uint32_t> passed{};
    };

    // A level, where `number` is its number in the segment. `events` is null when the segment has none.
    Simulation(const formats::LevelBsp& bsp, const formats::LevelNavigation& navigation, level::MovingDoors doors,
               std::uint32_t number, WorldFlags& flags, SceneEvents* events);
    // The overworld.
    Simulation(GroundUnder ground, UnderWater under_water, WorldFlags& flags, SceneEvents* events);
    // Not copyable: the creatures' pathfinding uses its paths.
    Simulation(const Simulation&) = delete;
    Simulation& operator=(const Simulation&) = delete;

    // Restores a saved state: the doors, the door moves that events wait for, and the creatures that are added after
    // this call.
    void resume(data::LevelState state);
    // Applies what the events did before this level was loaded as already finished. Call it once everything has been
    // added.
    void settle(double now);
    data::LevelState state() const;

    // Sets the combat rules for the creatures added from now on, and the item table for the leader's weapons, which
    // has to outlive this object. Without these, nobody attacks.
    void fight_by(const rules::Fights& rules, const data::ItemTable& items) {
        fights_ = rules;
        items_ = &items;
    }
    // Sets how the leader is paid for a kill and practises its skills. Without this call it gains nothing.
    void grow_by(const rules::Growth& growth) { growth_ = growth; }
    // Sets how the dead, containers and broken props drop loot. This needs combat rules. Without this call they drop
    // nothing.
    void drop_by(const rules::TreasureTables& treasures, const data::ItemModelTable& models) {
        treasures_.emplace(treasures);
        item_models_ = &models;
    }
    // Returns the index in `actors()`, or nothing for a creature that is never active. `weapon` is the item that it
    // fights with, null for none.
    std::optional<std::size_t> add_creature(const level::Creature& creature, const formats::MonsterRecord& kind,
                                            std::optional<CharacterScript> script, const data::ActionTable& actions,
                                            const data::ItemRecord* weapon = nullptr);
    // `props` are the props of the level that are drawn. Returns, for each entry of `props()`, its index in `props`.
    std::vector<std::size_t> add_props(std::span<const ModelledProp> props);

    void add_items(std::span<const level::LyingItem> items) { lying_.place(items); }

    // Adds the leader, the party member that the player controls. Creatures then react to the leader only.
    void lead(PartyMember leader);
    // The leader's input from the next update on. Turning and jumping apply only once.
    void steer(const Steering& steering) { steering_ = steering; }
    PartyMember* leader() { return leader_ ? &*leader_ : nullptr; }
    const PartyMember* leader() const { return leader_ ? &*leader_ : nullptr; }

    // Advances the simulation by `seconds`, up to `now`. `member` is the party member when there is no leader.
    void update(float seconds, double now, const std::optional<Member>& member);

    // The party member uses the prop with this number in the level. The leader swings at a breakable prop. False when
    // nothing can happen.
    bool use(std::uint32_t object, double now);
    bool can_use(std::uint32_t object) const;
    bool can_break(std::uint32_t object) const;
    // What the leader received: an amount of an item, or of gold.
    struct Got {
        std::uint16_t item = 0;
        std::int32_t amount = 0;
        bool gold = false;
    };
    // The leader picks up a lying item, by its id in `items()`, or takes one item from the corpse of a creature, by
    // its index in `Actor::holds`. Nothing when the leader cannot take it.
    std::optional<Got> pick_up(std::uint32_t id);
    std::optional<Got> take_from(Actor& body, std::size_t which);
    // The leader uses one of an item that it carries, by its index in `Character::carried`. False when it cannot now.
    bool use_item(std::size_t place);
    const LyingItems& items() const { return lying_; }
    std::span<const Missile> missiles() const { return missiles_; }
    bool can_be_picked_up(const LyingItems::Item& item) const;
    // Whether a creature no longer has the item with this item model that was on one of its bones: its shield broke,
    // or it dropped the item when it died.
    bool has_lost(const Actor& actor, std::size_t item_model) const;
    // Opens or shuts all doors at once, whatever the events of the segment do with them.
    void open_doors(bool open);
    // See `MovingDoors::blocked_try_again`.
    void set_blocked_doors_try_again(bool wanted) { doors_.blocked_try_again = wanted; }

    // The props that events have shown or hidden since the last call, by their numbers in the level, in the order of
    // the changes.
    std::vector<std::pair<std::uint32_t, bool>> take_shown_props() { return std::exchange(shown_props_, {}); }
    // Sets the position where the prop with this number was placed, for events that depend on it.
    void place_prop(std::uint32_t object, const formats::Vec3& position);
    // An overworld prop that drops its treasure when it opens.
    struct Container {
        // Its record of D6PROP.DAT.
        std::size_t kind = 0;
        formats::Vec3 position;
        float heading = 0;
    };
    void add_container(std::uint32_t object, const Container& container) {
        containers_.insert_or_assign(object, container);
    }
    // `prop_offset` is how far events have moved a prop from where it was placed. `walked_props` are those that moved
    // in the last update. The scene moves their drawn and solid parts to match.
    formats::Vec3 prop_offset(std::uint32_t object) const;
    std::span<const std::uint32_t> walked_props() const { return walked_props_; }
    // The effects of the blows that hit in the last update, and of other damage.
    std::span<const BlowEffect> blow_effects() const { return blow_effects_; }

    std::span<Actor> actors() { return actors_; }
    std::span<const Actor> actors() const { return actors_; }
    std::span<ActiveProp> props() { return props_; }
    std::span<const ActiveProp> props() const { return props_; }
    const level::MovingDoors& doors() const { return doors_; }
    bool doors_moved() const { return doors_moved_; }
    // What creatures collide with. The props of the overworld blocks are added and removed here.
    Obstacles& obstacles() { return obstacles_; }
    const Obstacles& obstacles() const { return obstacles_; }
    const Paths& paths() const { return paths_; }

private:
    void step(float seconds, double now, const std::optional<Member>& member);
    // Resolves a blow that hits: of a creature, and of the leader.
    void strike(Actor& actor, const Landing& landing);
    void strike_with_the_leader(std::uint8_t held_row);
    void land(const MemberLanding& landing);
    void reward(rules::Blow::End end, std::size_t skill, const Actor& target);
    // The number of the creature that the leader faces as its foe, among those within `reach` world units.
    std::optional<std::uint32_t> foe_ahead(float reach) const;
    // The missile of a creature leaves its hand, towards `target` (1.5C `0044ae80`, Steam `0045d0a0`).
    void loose(std::size_t shooter, const std::optional<Member>& target);
    // The same for the leader: at the foe ahead, or without one where the leader looks.
    void loose_from_the_leader();
    // A missile starts at `from`, aimed at `to`. Beyond 2,048 world units the aim strays, less for a higher
    // `steadiness`: twice a member's skill, or a creature's level + 2.
    // shortcut: it starts from three quarters up the shooter, where the game has it start from the hand; take the
    // hand's place from the pose once a missile is seen to start beside it.
    void launch(Missile missile, bool thrown, const formats::Vec3& from, formats::Vec3 to, int steadiness);
    // shortcut: no missile stays stuck in its target; add it once a scene can attach an item to a bone for a time.
    void fly(float seconds);
    // The missile meets the creature with this number, or the leader. False when it flies on (1.5C `00428ba0`,
    // Steam `0042d9b0`).
    bool land(const Missile& missile, std::uint32_t on);
    bool land_on_the_leader(const Missile& missile);
    // shortcut: a creature's missile only costs another creature hit points; add the provoking and the wear once
    // creatures fight each other.
    bool land_on(Actor& target, const Missile& missile);
    // The leader holds its breath while its head is under water, and drowns when the breath runs out.
    void breathe(float seconds);
    void break_prop(std::uint32_t object, double now);
    // Places a dropped item where it lands: it starts `raised` above `place` and then moves `by` horizontally.
    void drop(std::uint16_t item, const formats::Vec3& place, float raised, const formats::Vec3& by,
              std::optional<float> seconds_left = std::nullopt, bool with_stars = false,
              std::optional<data::ItemMake> make = std::nullopt, bool flew = false);
    // Rolls the quality of a found item. Empty in the Collector's Edition, where every item is made as its record
    // says.
    std::optional<data::ItemMake> make_of_a_find(std::uint16_t item, int level);
    void drop_from_a_broken_prop(const ActiveProp& prop);
    void drop_from_a_container(const SceneEvents::Treasure& treasure);
    // A dead creature drops what it carried, and once its corpse is gone, what was still on it.
    void leave_remains(Actor& actor);
    void leave_the_rest(const Actor& actor);
    void drop_beside(const Actor& actor, std::span<const std::uint16_t> items);
    Got give_to_the_leader(std::uint16_t item, std::optional<data::ItemMake> make);
    formats::Vec3 somewhere(float least, float most);
    void move_doors(float seconds);
    level::Clearance clear_the_way(const level::Door& door, const std::vector<level::ModelPlacement>& next,
                                   const formats::Vec3& by);
    void run_events(float seconds, const std::optional<Member>& member);
    void see_to_the_outcome(double now);
    void send(const SceneEvents::SentDoor& sent);
    void move_solids(float seconds, double now);
    formats::SceneObjectId id_of(std::uint32_t object) const;
    ActiveProp* prop_that_turns(formats::SceneObjectId id);

    WorldFlags* flags_;
    SceneEvents* events_;
    std::optional<rules::Fights> fights_;
    std::optional<rules::Growth> growth_;
    const data::ItemTable* items_ = nullptr;
    std::optional<rules::TreasureTables> treasures_;
    const data::ItemModelTable* item_models_ = nullptr;
    std::minstd_rand random_{std::random_device{}()};
    LyingItems lying_;
    std::vector<Missile> missiles_;
    // Keyed by object number.
    std::map<std::uint32_t, Container> containers_;
    // `the_open` for the overworld.
    std::int32_t level_ = the_open;
    level::MovingDoors doors_;
    bool doors_moved_ = false;
    // All doors have been told to move at once, and their waypoints are not yet updated.
    bool all_doors_sent_ = false;
    Obstacles obstacles_;
    Paths paths_;
    // The object numbers, within the level, of the creatures that are dead from the start.
    std::set<std::uint32_t> dead_;
    std::vector<ActiveProp> props_;
    std::vector<std::pair<std::uint32_t, bool>> shown_props_;
    std::vector<std::uint32_t> walked_props_;
    std::vector<BlowEffect> blow_effects_;
    // For the next update.
    std::vector<BlowEffect> effects_to_come_;
    float until_props_move_ = 0;
    std::vector<Actor> actors_;
    std::vector<data::CreatureState> remembered_;
    std::vector<std::uint32_t> remembered_broken_;
    std::optional<PartyMember> leader_;
    Steering steering_;
};

} // namespace odl::simulation
