#pragma once

#include "engine/data/segment_state.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_navigation.h"
#include "engine/level/doors.h"
#include "engine/rules/fight.h"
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

// What goes on in a level or on the overworld: its creatures, the props that turn or move, its
// doors, and what the scene logic makes of them. Whatever it is made from has to outlive it.
class Simulation {
public:
    // The effect that a blow shows: its kind, and from where to where it is launched.
    struct BlowEffect {
        // A shield that has the effect in front of it, towards the one that strikes, in place of `to`: the
        // number of the creature that holds it, and the socket of its body.
        struct Shield {
            std::uint32_t creature = 0;
            std::uint8_t socket = 0;
            formats::Vec3 struck_from;
        };

        std::uint8_t kind = 0;
        formats::Vec3 from;
        formats::Vec3 to;
        // The number of the creature that it stays with.
        std::optional<std::uint32_t> creature{};
        std::optional<Shield> shield{};
        // The number of the creature that it comes from.
        std::optional<std::uint32_t> source{};
    };

    // Of a level, `number` being its number in the segment. `events` is null where the segment has none.
    Simulation(const formats::LevelBsp& bsp, const formats::LevelNavigation& navigation, level::MovingDoors doors,
               std::uint32_t number, WorldFlags& flags, SceneEvents* events);
    // Of the overworld.
    Simulation(GroundUnder ground, UnderWater under_water, WorldFlags& flags, SceneEvents* events);
    // The creatures look for ways by its paths.
    Simulation(const Simulation&) = delete;
    Simulation& operator=(const Simulation&) = delete;

    // Has the doors be as they were, those that events wait for go on, and the creatures that are added
    // from now on be as they were.
    void resume(data::LevelState state);
    // Has what the events did here before the level was there be long done: once all of it is added.
    void settle(double now);
    data::LevelState state() const;

    // The rules that blows go by, for the creatures that are added from now on, and the items that the
    // leader strikes with, which have to outlive it. Without them nobody strikes.
    void fight_by(const rules::Fights& rules, const data::ItemTable& items) {
        fights_ = rules;
        items_ = &items;
    }
    // What the dead, the containers and the broken props leave, once it fights by rules. Without it they
    // leave nothing.
    void drop_by(const rules::TreasureTables& treasures, const data::ItemModelTable& models) {
        treasures_.emplace(treasures);
        item_models_ = &models;
    }
    // Gives the index in `actors()` of one that acts. `weapon` is the item that it fights with, null for none.
    std::optional<std::size_t> add_creature(const level::Creature& creature, const formats::MonsterRecord& kind,
                                            std::optional<CharacterScript> script, const data::ActionTable& actions,
                                            const data::ItemRecord* weapon = nullptr);
    // Those of the level that are drawn. Gives for each of `props()` its index among them.
    std::vector<std::size_t> add_props(std::span<const ModelledProp> props);

    void add_items(std::span<const level::LyingItem> items) { lying_.place(items); }

    // Puts the member there whom the player leads. The creatures then mind that one and no other.
    void lead(PartyMember leader);
    // What the leader is to do from the next update on. It turns and jumps once.
    void steer(const Steering& steering) { steering_ = steering; }
    // Null without one.
    PartyMember* leader() { return leader_ ? &*leader_ : nullptr; }
    const PartyMember* leader() const { return leader_ ? &*leader_ : nullptr; }

    // Has all go on for the last `seconds` before `now`, with a member of the party there or without.
    void update(float seconds, double now, const std::optional<Member>& member);

    // The member of the party uses the prop of a number of the level: the leader swings at one that breaks.
    // False when nothing can come of it.
    bool use(std::uint32_t object, double now);
    bool can_use(std::uint32_t object) const;
    bool can_break(std::uint32_t object) const;
    // What the leader has got: so many of an item, or so much gold.
    struct Got {
        std::uint16_t item = 0;
        std::int32_t amount = 0;
        bool gold = false;
    };
    // The leader picks up what lies there, by its number among `items()`, or takes one thing from the body of a
    // creature, by its place in `Actor::holds`. Nothing when it cannot have it.
    std::optional<Got> pick_up(std::uint32_t id);
    std::optional<Got> take_from(Actor& body, std::size_t which);
    const LyingItems& items() const { return lying_; }
    bool can_be_picked_up(const LyingItems::Item& item) const;
    // Whether it no longer has what is drawn on a bone of its with a model of the item models: a shield that
    // broke, or what fell as it died.
    bool has_lost(const Actor& actor, std::size_t item_model) const;
    // All of them at once, whatever the events of the segment have them do.
    void open_doors(bool open);
    // See `MovingDoors::blocked_try_again`.
    void set_blocked_doors_try_again(bool wanted) { doors_.blocked_try_again = wanted; }

    // The props that the events have shown or hidden since this was last asked, by their numbers
    // in the level and in that order.
    std::vector<std::pair<std::uint32_t, bool>> take_shown_props() { return std::exchange(shown_props_, {}); }
    // Says where a prop of a number of the level was made, for the events that go by where it is.
    void place_prop(std::uint32_t object, const formats::Vec3& position);
    // A prop of the overworld that opens to drop its treasure.
    struct Container {
        // Its record of D6PROP.DAT.
        std::size_t kind = 0;
        formats::Vec3 position;
        float heading = 0;
    };
    void add_container(std::uint32_t object, const Container& container) {
        containers_.insert_or_assign(object, container);
    }
    // How far the events have taken a prop from there, and those that they moved with the last
    // update. The scene has what is drawn and what is solid of them follow.
    formats::Vec3 prop_offset(std::uint32_t object) const;
    std::span<const std::uint32_t> walked_props() const { return walked_props_; }
    // Of the blows that landed with the last update, and of what else hurt somebody.
    std::span<const BlowEffect> blow_effects() const { return blow_effects_; }

    std::span<Actor> actors() { return actors_; }
    std::span<const Actor> actors() const { return actors_; }
    std::span<ActiveProp> props() { return props_; }
    std::span<const ActiveProp> props() const { return props_; }
    const level::MovingDoors& doors() const { return doors_; }
    // Whether a door moved with the last update.
    bool doors_moved() const { return doors_moved_; }
    // What creatures collide with. The props of the overworld's blocks come and go here.
    Obstacles& obstacles() { return obstacles_; }
    const Obstacles& obstacles() const { return obstacles_; }
    const Paths& paths() const { return paths_; }

private:
    void step(float seconds, double now, const std::optional<Member>& member);
    // The blow of a creature lands, and that of the leader.
    void strike(Actor& actor);
    void strike_ahead();
    // The leader holds its breath while its head is under water, and drowns without any.
    void breathe(float seconds);
    void break_prop(std::uint32_t object, double now);
    // Has an item lie where it lands: raised over `place`, and then sent `by` over the ground.
    void drop(std::uint16_t item, const formats::Vec3& place, float raised, const formats::Vec3& by,
              std::optional<float> seconds_left = std::nullopt, bool with_stars = false,
              std::optional<data::ItemMake> make = std::nullopt);
    // Nothing in the Collector's Edition, where each is made as its record says.
    std::optional<data::ItemMake> make_of_a_find(std::uint16_t item, int level);
    void drop_from_a_broken_prop(const ActiveProp& prop);
    void drop_from_a_container(const SceneEvents::Treasure& treasure);
    // One that has died leaves what it had, and once its body is gone what was still on it.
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
    const data::ItemTable* items_ = nullptr;
    std::optional<rules::TreasureTables> treasures_;
    const data::ItemModelTable* item_models_ = nullptr;
    std::minstd_rand random_{std::random_device{}()};
    LyingItems lying_;
    // By their numbers.
    std::map<std::uint32_t, Container> containers_;
    // `the_open` for the overworld.
    std::int32_t level_ = the_open;
    level::MovingDoors doors_;
    bool doors_moved_ = false;
    // All were sent at once, and the waypoints at them have yet to follow.
    bool all_doors_sent_ = false;
    Obstacles obstacles_;
    Paths paths_;
    // The numbers of the creatures that are dead from the start, among the objects of the level.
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
