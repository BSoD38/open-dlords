#pragma once

#include "engine/data/animation_sound_table.h"
#include "engine/data/character_rules.h"
#include "engine/data/encounter_table.h"
#include "engine/data/scene_rules.h"
#include "engine/data/segment_state.h"
#include "engine/data/segment_table.h"
#include "engine/effects/active_effects.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_navigation.h"
#include "engine/level/doors.h"
#include "engine/rules/attack_sounds.h"
#include "engine/rules/status_effects.h"
#include "engine/rules/combat.h"
#include "engine/rules/encounters.h"
#include "engine/rules/growth.h"
#include "engine/rules/spell_book.h"
#include "engine/rules/spells.h"
#include "engine/rules/treasure.h"
#include "engine/rules/voices.h"
#include "engine/simulation/active_prop.h"
#include "engine/simulation/actor.h"
#include "engine/simulation/animation_sounds.h"
#include "engine/simulation/carried_effects.h"
#include "engine/simulation/ground_items.h"
#include "engine/simulation/hit_report.h"
#include "engine/simulation/notice.h"
#include "engine/simulation/player_character.h"
#include "engine/simulation/scene_events.h"
#include "engine/simulation/spell_flights.h"
#include "engine/simulation/walking.h"
#include "engine/simulation/world_flags.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace odl::simulation {

// The radius that the game tests the place of a spawned creature with, and the least width of a cell for one.
inline constexpr float creature_room = 544.0F;
inline constexpr float min_cell_width = 1280.0F;

struct Side;

// The running state of a level or of the overworld: its creatures, the props that turn or move, its doors, and the
// effects of the scene logic. Everything that it is made from has to outlive it.
class Simulation {
public:
    // An effect of a hit: its kind, and the positions that it is launched from and to.
    struct EffectLaunch {
        // When set, this replaces `to`: the effect appears in front of a shield, towards the attacker. It names the
        // number of the creature that holds the shield, and the shield's socket on its body.
        struct Shield {
            std::uint32_t creature = 0;
            std::uint8_t socket = 0;
            formats::Vec3 hit_origin;
        };

        std::uint8_t kind = 0;
        formats::Vec3 from;
        formats::Vec3 to;
        // The number of the creature that the effect stays with.
        std::optional<std::uint32_t> creature{};
        std::optional<Shield> shield{};
        // The number of the creature that the effect comes from.
        std::optional<std::uint32_t> source{};
        // The socket on its body that a beam or a stream starts from.
        std::optional<std::uint8_t> source_socket{};
        // The flight in `spell_flights()` that the effect shows.
        std::optional<std::uint32_t> flight{};
    };

    // A sound effect that starts.
    struct SoundStart {
        // Of those near a prop, in world units.
        static constexpr float prop_full_distance = 1024.0F;
        static constexpr float prop_silent_distance = 49152.0F;
        static constexpr float door_full_distance = 2048.0F;

        // In MONSOUND.DAT, above 0.
        std::int32_t number = 0;
        // Empty for one without a place, which is heard in full everywhere.
        std::optional<formats::Vec3> from{};
        // In world units: heard in full up to the first distance, and not at all beyond the second.
        float full_within = 5120.0F;
        float silent_beyond = 98304.0F;
        // The number of the creature that the sound stays with, `level::player_number` for the player.
        std::optional<std::uint32_t> creature{};
        // The id of the door that makes it, and whether it ends the sound of the door's movement.
        std::optional<std::uint32_t> door{};
        bool ends_movement = false;
    };

    // A beam of light between two props, in world units.
    struct Beam {
        // The row of `data::SceneRules::beams`.
        std::size_t kind = 0;
        formats::Vec3 from;
        formats::Vec3 to;

        bool operator==(const Beam&) const = default;
    };

    // An item in flight: an arrow, or a thrown weapon (1.5C `0048c7c0`, Steam `004a3ae0`). It is not saved.
    struct Missile {
        // The index in `actors()` of the creature that shot it. Nothing for the player.
        std::optional<std::size_t> shooter;
        // The item as it is drawn now.
        level::GroundItem ground_item;
        // The direction of its flight, a unit vector.
        formats::Vec3 direction;
        float seconds_left = 0;
        // The damage and accuracy of a missile of the player. A creature keeps those of its own.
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

    // The rules that need not be of the version of the combat rules: true for those of the Steam version.
    struct Rulesets {
        bool steam_movement = false;
        // Falls and breath.
        bool steam_survival = false;
        bool steam_healing = false;
        bool steam_locks = false;
        // What the dead leave.
        bool steam_loot = false;
    };
    // Applies at once, to the player and the creatures that are there too. Until this is called they are of the
    // version of the combat rules, which `set_combat_rules` goes back to.
    void set_rulesets(const Rulesets& rulesets);
    // Sets the combat rules for the creatures added from now on, and the item table for the player's weapons, which has
    // to outlive this object. Without these, nobody attacks.
    void set_combat_rules(const rules::CombatRules& rules, const data::ItemTable& items) {
        combat_rules_ = rules;
        const bool steam = rules.is_steam_version();
        rulesets_ = {steam, steam, steam, steam, steam};
        items_ = &items;
        spell_flights_ = SpellFlights(rules.is_steam_version());
    }
    // Sets the spells of the game and what the races of the players resist, which have to outlive this object. This
    // needs combat rules, and comes before the creatures are added. Without this call nobody casts or gets a status
    // effect, and no charge, mana or cooldown of the player comes back.
    void set_spell_rules(const data::SpellTable& spells, const data::CharacterRules& characters) {
        spells_ = &spells;
        characters_ = &characters;
        spell_book_.emplace(combat_rules_->is_steam_version(), *items_, spells);
        spell_rules_.emplace(*combat_rules_, spells);
        status_rules_.emplace(combat_rules_->is_steam_version());
    }
    // Sets how the player is paid for a kill and gains skill experience. Without this call it gains nothing.
    void set_growth_rules(const rules::Growth& growth) { growth_ = growth; }
    // Sets how the dead, containers and broken props drop loot. This needs combat rules. Without this call they drop
    // nothing.
    void set_loot_rules(const rules::TreasureTables& treasures, const data::ItemModelTable& models) {
        treasures_.emplace(treasures);
        item_models_ = &models;
    }
    // Sets the sounds of the monsters. Without this call the creatures and the player have no voice, and attacks, falls
    // and doors that crush make no sound.
    void set_voices(const rules::CreatureVoices& voices) { voices_ = voices; }
    // Sets what the pools and the fires of the events do. The rules have to outlive this object. Without this call
    // these do nothing, nobody climbs the ladders of the segment and none of its props spins. `socket_names` are
    // `data::AttachmentTable::sockets`, which have to outlive this object too: a prop that spins launches nothing
    // from a socket without a name.
    void set_scene_rules(const data::SceneRules& rules, std::size_t segment = 0,
                         std::span<const std::string> socket_names = {}) {
        scene_rules_ = &rules;
        segment_ = segment;
        socket_names_ = socket_names;
    }
    // Sets the sounds and the dust of the animations, by whether the segment has terrain. The table has to outlive this
    // object. Without this call the animations are silent.
    void set_animation_sounds(const data::AnimationSoundTable& table, bool on_terrain) {
        animation_sounds_.emplace(table, on_terrain);
    }
    // What spawns creatures around the player in mid-play: at random, as the segment's settings say (1.5C `004653f0`),
    // or for an event. The tables have to outlive this object.
    struct Spawning {
        const data::EncounterTable* places = nullptr;
        // D6MONS.DAT.
        const formats::RecordTable* monsters = nullptr;
        rules::Encounters rules{false};
        std::uint8_t segment = 0;
        bool with_terrain = false;
        // The settings of the segment, without what the encounter option adds.
        data::SegmentEncounters timing;
    };
    // Without this call no creature is spawned in mid-play.
    void set_spawning(const Spawning& spawning) { spawning_ = spawning; }
    // Replaces the rules that `set_spawning` gave, and its tables unless `places` is null.
    void set_encounter_rules(const rules::Encounters& rules, const data::EncounterTable* places = nullptr) {
        if (spawning_) {
            spawning_->rules = rules;
            spawning_->places = places != nullptr ? places : spawning_->places;
        }
    }
    // While paused, no random encounter starts and the time to the next one does not pass. Events go on spawning
    // creatures. They are paused until this is called.
    void pause_encounters(bool paused) { encounters_paused_ = paused; }
    // The time and the distance to the next random encounter, in seconds and world units.
    struct EncounterClock {
        float wait = 0;
        float rest = 0;
        float since_rest = 0;
        float walked = 0;
    };
    // Has the simulation go on with the clock of the scenes before it, which has to outlive it. Without this call it
    // starts one of its own.
    void set_encounter_clock(EncounterClock& clock) { encounter_clock_ = &clock; }
    // A spell of the player character or creature with the number `caster` brings creatures to its side. `above` and
    // `factor`: see `rules::Summoner`. Returns how many come: they are among `take_spawns`. Needs `set_combat_rules`
    // and `set_spawning`.
    int summon(std::uint32_t caster, std::size_t spell, int above, float factor = 1.0F);
    // Null for a creature that no spell has summoned.
    const data::LevelState::Summoned* summoned(const Actor& actor) const;
    // The creatures spawned since the last call, each where it stands. The caller builds them and adds them with
    // `add_creature`.
    std::vector<level::Spawn> take_spawns() { return std::exchange(spawns_, {}); }
    // Returns the index in `actors()`, or nothing for a creature that is never active. `weapon` is the item that it
    // fights with, null for none.
    std::optional<std::size_t> add_creature(const level::Creature& creature, const formats::MonsterRecord& kind,
                                            std::optional<NpcScript> script, const data::ActionTable& actions,
                                            const data::ItemRecord* weapon = nullptr);
    // `props` are the props of the level that are drawn. Returns, for each entry of `props()`, its index in `props`.
    std::vector<std::size_t> add_props(std::span<const ModelledProp> props);
    // A prop of the overworld that is drawn, to be given once, when its block is first loaded and all of the block
    // have been placed. True for one that turns or breaks: it is in `props()` from then on, as the events and the
    // saved state have left it.
    bool add_prop(const ModelledProp& prop, double now);

    void add_items(std::span<const level::GroundItem> items);

    // Adds the player character.
    // Comes after the combat rules, by whose release the player moves unless `set_rulesets` says otherwise.
    void set_player(PlayerCharacter player);
    // The player's input from the next update on. Turning and jumping apply only once.
    void set_steering(const Steering& steering) { steering_ = steering; }
    PlayerCharacter* player() { return player_ ? &*player_ : nullptr; }
    const PlayerCharacter* player() const { return player_ ? &*player_ : nullptr; }

    // Advances the simulation by `seconds`, up to `now`. `player` stands for the player as long as `set_player` was not
    // called.
    void update(float seconds, double now, const std::optional<Target>& player);

    // Something that the player can use or point at. At most one field is set.
    struct Interactable {
        // The number of a prop in the level.
        std::optional<std::uint32_t> prop{};
        // The id of an item in `items()`.
        std::optional<std::uint32_t> item{};
        // The index in `actors()` of an NPC to speak to or a corpse to search.
        std::optional<std::size_t> creature{};

        bool operator==(const Interactable&) const = default;
    };
    // What the use key takes, for a player who stands where it is and faces `heading`. Empty for a dead one.
    Interactable interaction_target(float heading) const;
    // What the line from `from` to `to` meets before a wall or the ground, for the tooltip of Steam. Of several things
    // it is the one whose position is the nearest to `from`. Props and items count that the player can use and that are
    // near it, and every creature that is there, dead or alive.
    Interactable mouse_pick(const formats::Vec3& from, const formats::Vec3& to) const;
    struct PropInScene {
        formats::SceneObjectId id;
        // Its record of D6PROP.DAT.
        std::size_t kind = 0;
        formats::Vec3 position;
    };
    // The prop with this number in the level, if it is there.
    std::optional<PropInScene> prop_in_scene(std::uint32_t object) const;
    // The player character uses the prop with this number in the level. The player swings at a breakable prop. False
    // when nothing can happen.
    bool use(std::uint32_t object, double now);
    bool can_use(std::uint32_t object) const;
    // False for a prop or an item that nobody can use for now, whatever it is.
    bool is_usable(std::uint32_t object) const;
    // The lock or the trap that the player has come to by `use`, and what the attempt at it has come to. `helper` is
    // the number of the item that the player chose for an attempt that it played itself, 0 for none.
    std::optional<SceneEvents::Attempt> take_attempt();
    void conclude(const SceneEvents::Attempt& attempt, rules::LockAttempt::Outcome outcome, std::int32_t helper = 0);
    // The Moon Bridge that the player has come to by `use`: a row of `SceneRules::moon_bridges`.
    std::optional<std::size_t> take_moon_bridge() { return std::exchange(moon_bridge_, std::nullopt); }
    // Launches the effect of a departure from that bridge, with its sound. Returns where the later sound of the
    // departure comes from. At a bridge in a level there is neither: docs/systems/moon-bridge.md.
    std::optional<formats::Vec3> launch_moon_bridge_effect(std::size_t bridge);
    bool can_break(std::uint32_t object) const;
    // The player picks up an item on the ground, by its id in `items()`, or takes one item from the corpse of a
    // creature, by its index in `Actor::holds`, where the others stay. False when the player gets nothing.
    bool pick_up(std::uint32_t id);
    bool take_from(Actor& body, std::size_t which);
    // What the player has to be told of since the last call, oldest first. All the experience is one notice. What
    // events and NPCs give is there after the next update.
    std::vector<Notice> take_notices() { return std::exchange(notices_, {}); }
    // The hits since the last call that the game shows, oldest first.
    std::vector<HitReport> take_hit_reports() { return std::exchange(hit_reports_, {}); }
    // The player drops this much of an item that it carries, by its index in `Character::carried`, up to
    // `rules::Inventory::max_drop`. It lands beside the player. False when it cannot be dropped.
    bool drop_carried(std::size_t place, std::int32_t amount);
    // The player uses one of an item that it carries, by its index in `Character::carried`. False when it cannot now.
    bool use_item(std::size_t place);
    // What bears on a cast of the player besides its sheet.
    rules::CasterState caster_state() const;
    // The player casts the spell of an item that it carries. When the result is not `None`, no cast begins: see
    // `rules::SpellBook::cast`.
    rules::Refusal cast(std::size_t place);
    // Whom the player has as its target, or null. Its `life.behaviour()` says whether it is an enemy or an ally. In the
    // Steam version the target lasts while it is within 32,768 units and in sight, whatever its angle. In the
    // Collector's Edition it is the foe ahead.
    const Actor* target() const;
    // The index in `actors()` of the creature that an attack of the player would meet now with this reach, foe or not.
    std::optional<std::size_t> nearest_creature_within(float reach) const;
    // Steam version only. Returns whether there was a target.
    bool clear_target();
    // Steam version only. Makes the next of the foes ahead of a player who faces `heading` the target. Does nothing
    // when there is none.
    void cycle_target(float heading);
    // Ends the casts and the flying spells, when the player leaves the level.
    void end_casts();
    // The spell with this number works as the player or the creature with the number `caster` cast it, or nobody. It
    // arrives at `at`, and at the creature `on` if there is one.
    void apply_spell(std::uint16_t spell, std::optional<std::uint32_t> caster, const formats::Vec3& at,
                     std::optional<std::uint32_t> on);
    // The emitters on the hands of the player and the creatures, and the effects of their statuses and conditions.
    std::vector<HandEmitter> hand_emitters() const;
    std::vector<StatusVisual> status_visuals() const;
    const GroundItems& items() const { return ground_items_; }
    std::span<const Missile> missiles() const { return missiles_; }
    bool can_be_picked_up(const GroundItems::Item& item) const;
    // Whether a creature no longer has the item with this item model that was on one of its bones: its shield broke,
    // or it dropped the item when it died.
    bool has_lost(const Actor& actor, std::size_t item_model) const;
    // Opens or shuts all doors at once, whatever the events of the segment do with them.
    void open_doors(bool open);
    // See `MovingDoors::blocked_try_again`.
    void set_blocked_doors_try_again(bool wanted) { doors_.blocked_try_again = wanted; }
    // While held, no creature notices anybody, moves, begins an attack or a cast, or recovers from a stagger or a
    // condition (1.5C `00498852`, Steam `004b1ef3`): docs/systems/ui/message-box.md. One that was walking stands. In a
    // conversation, whoever speaks and the NPCs with bit 1 are not held.
    void hold_creatures(bool held) { creatures_held_ = held; }
    // See `data::Fixes::damage_stops_healing`.
    void set_damage_stops_healing(bool wanted) { damage_stops_healing_ = wanted; }
    // See `data::Fixes::goblin_mage_footsteps`.
    void set_goblin_mage_footsteps(bool wanted) { goblin_mage_footsteps_ = wanted; }
    // See `data::Fixes::attacks_break_props`.
    void set_attacks_break_props(bool wanted) { attacks_break_props_ = wanted; }

    // The props that events have shown or hidden since the last call, by their numbers in the level, in the order of
    // the changes.
    std::vector<std::pair<std::uint32_t, bool>> take_shown_props() { return std::exchange(shown_props_, {}); }
    // From 0 for an opaque prop to `SceneEvents::not_drawn`. A passable prop is in nobody's way. `take_changed_props`
    // are the props of which either has changed since the last call, and those that are not made opaque.
    float prop_transparency(std::uint32_t object) const;
    bool is_prop_passable(std::uint32_t object) const;
    std::vector<std::uint32_t> take_changed_props() { return std::exchange(changed_props_, {}); }
    // Sets the position where the prop with this number was placed, for events that depend on it.
    void place_prop(std::uint32_t object, const formats::Vec3& position);
    // `prop_offset` is how far events have moved a prop from where it was placed. `walked_props` are the props and the
    // items that moved in the last update. The scene moves what it draws of them to match, and on the overworld the
    // solid part of a prop that does not turn.
    formats::Vec3 prop_offset(std::uint32_t object) const;
    std::span<const std::uint32_t> walked_props() const { return walked_props_; }
    // Whether a prop or an item goes round a point.
    bool circles(std::uint32_t object) const;
    // The effects of the hits and other damage of the last update, and those of the spells launched in it.
    std::span<const EffectLaunch> effect_launches() const { return effect_launches_; }
    // A puff of dust at the feet of a creature or the player.
    struct Dust {
        formats::Vec3 feet;
        bool large = false;
    };
    // That of the last update.
    std::span<const Dust> dust() const { return dust_; }
    // The sound effects that have started since the last call.
    std::vector<SoundStart> take_sounds() { return std::exchange(sounds_, {}); }
    // What happened in the last update.
    struct Fighting {
        // A creature chose what to do to the player.
        bool is_player_targeted = false;
        // A creature died.
        bool death = false;
    };
    const Fighting& fighting() const { return fighting_; }
    // The beams that events have put between props of this level.
    std::vector<Beam> beams() const;
    // The light that an event has given a prop with an emitter. Null for a prop without one.
    const data::SegmentState::AddedLight* added_light(std::uint32_t object) const {
        return events_ != nullptr ? events_->light_of(id_of(object)) : nullptr;
    }

    // The effects that carry a spell. They fly with each update.
    SpellFlights& spell_flights() { return spell_flights_; }
    const SpellFlights& spell_flights() const { return spell_flights_; }
    // What the effects need to know about the creatures and the flights of this simulation. It has no sockets, no
    // water and no ground.
    effects::Surroundings surroundings() const;
    // The surroundings with all of these, from the scene that poses the bodies, for the flights of the next updates.
    // Without them a beam or a stream starts in front of its caster's chest.
    void set_effect_surroundings(effects::Surroundings surroundings) { effect_surroundings_ = std::move(surroundings); }

    std::span<Actor> actors() { return actors_; }
    std::span<const Actor> actors() const { return actors_; }
    std::span<ActiveProp> props() { return props_; }
    std::span<const ActiveProp> props() const { return props_; }
    const level::MovingDoors& doors() const { return doors_; }
    bool has_moved_doors() const { return has_moved_doors_; }
    // What creatures collide with. The props of the overworld blocks are added and removed here.
    Obstacles& obstacles() { return obstacles_; }
    const Obstacles& obstacles() const { return obstacles_; }
    const Paths& paths() const { return paths_; }

private:
    // The player or a creature.
    struct Combatant {
        // Null for the player.
        Actor* actor = nullptr;

        bool operator==(const Combatant&) const = default;
    };
    // A melee attack or a missile that reaches somebody.
    struct Attack {
        Combatant by;
        Combatant on;
        // The weapon that strikes, or the missile.
        const data::ItemRecord& item;
        rules::Fighter attacker;
        rules::Weapon weapon;
        rules::Fighter target;
        bool missile = false;
        // `rules::Move::style`.
        std::uint8_t style = 0;
        // Whether `on` reflects a part of the damage.
        bool avenged = false;
    };

    void step(float seconds, double now, const std::optional<Target>& player);
    // Nothing for a number that nobody has, and for a player without a character.
    std::optional<Combatant> find_combatant(std::optional<std::uint32_t> number);
    data::StatusEffects& statuses_of(Combatant who);
    bool lives(Combatant who) const;
    std::int32_t max_hit_points_of(Combatant who) const;
    Side side(Combatant who) const;
    rules::Being being_of(Combatant who) const;
    // As a target, with its guard if that faces `hit_origin`.
    rules::Fighter fighter_of(Combatant who, const formats::Vec3& hit_origin, float half_arc = 128.0F) const;
    // The attack as the status effects of both change it.
    Attack adjusted_by_statuses(Attack attack);
    // On a creature: `Actor::be_struck`, and what it lost by that.
    std::optional<rules::AttackResult> resolve(const Attack& attack, const std::optional<float>& beyond = std::nullopt);
    // What an attack does besides its damage and its push, and its visual effects.
    void apply_side_effects(const Attack& attack, const rules::AttackResult& result);
    void spit_acid_at(const Attack& attack);
    void report(Combatant by, Combatant on, HitReport::Kind kind, std::int32_t amount = 0, bool critical = false);
    void report(const Attack& attack, const rules::AttackResult& result, bool killed);
    rules::Touch touch_of(Combatant who);
    // Takes hit points and returns how many. `by`: who is hurt in turn by one that takes vengeance. `felt`: see
    // `Actor::be_hurt`.
    int hurt(Combatant on, std::int32_t damage, std::optional<Combatant> by, bool felt = false, bool bleeds = true);
    void heal(Combatant who, std::int32_t hit_points, bool reported = false);
    void push(Combatant who, const formats::Vec3& velocity);
    void provoke(Combatant who, std::optional<Combatant> by);
    // In the Steam version an attack, a cast and the use of an item end that.
    void stop_hiding(Combatant who);
    void update_statuses(Combatant who, float seconds);
    void update_all_statuses(float seconds);
    void regenerate_player(float seconds);

    // The player gains experience in the skill of a spell that it casts.
    void add_skill_experience(const data::Spell& spell, const rules::Cast& cast);
    rules::SpellCaster spell_caster(std::optional<Combatant> who, const rules::SpellEffect& effect);
    rules::SpellTarget spell_target(Combatant who, const formats::Vec3& from);
    // Has a creature that is ready for it cast a spell.
    void choose_spell(Actor& actor, const std::optional<Target>& target);
    // It casts the spell with this number on its target, or on the creature or player that it heals.
    void start_cast(Actor& actor, std::uint16_t number, std::optional<std::uint32_t> ally_target = std::nullopt);
    bool has_clear_line(const Actor& actor, const Target& target) const;
    // The number of the one on its side that most needs healing.
    std::optional<std::uint32_t> wounded_ally(const Actor& healer) const;
    // The spells of a cast that leave in this update.
    void launch_spells(Combatant by);
    void launch_spell(Combatant by, const rules::Launch& launch);
    // Where a missile is aimed from and to, turned by `turn` units of angle.
    std::pair<formats::Vec3, formats::Vec3> aim(Combatant by, std::optional<Combatant> at, float turn);
    void apply_effect(const rules::SpellEffect& effect, std::optional<Combatant> by, const formats::Vec3& at,
                      std::optional<Combatant> on);
    // A spell that has arrived.
    struct ArrivedSpell {
        const rules::SpellEffect& effect;
        rules::SpellCaster caster;
        std::optional<Combatant> by;
        formats::Vec3 centre;
        // Rolled once for all that the spell heals.
        std::optional<rules::SpellCure> cure;
    };
    void apply_spell_to(const ArrivedSpell& spell, Combatant on, float apart);
    // Returns what `on` lost.
    int deal_damage(const ArrivedSpell& spell, Combatant on, const rules::SpellTarget& target,
                    const rules::SpellDamage& done);
    void apply_condition(const ArrivedSpell& spell, Combatant on, data::Condition condition, float seconds);
    void apply_statuses(const ArrivedSpell& spell, Combatant on, const rules::SpellTarget& target);
    void cure(Combatant who, const rules::SpellCure& what);
    // Has the player run at whom it charges, until it is there.
    void charge(Steering& steering);
    // The spells that arrive or touch somebody in this update.
    void update_spell_flights();
    void update_spell_streams(float seconds);
    // Whom a creature has as its target or may take for it, having looked round for another target when it is time
    // for that. `player` is the player as a target.
    std::optional<Target> target_or_candidate(Actor& actor, float seconds, const std::optional<Target>& player);
    // Returns whether it chose as one on the side of the player, which never targets a player.
    bool find_target(Actor& actor, const std::optional<Target>& player);
    bool can_target(const Actor& actor, const Actor& other, bool on_player_side);
    // Whether any creature may have another one for its target.
    bool can_creatures_fight() const;
    // Whether an attack of `attacker` that reaches `other` lands on it.
    static bool lands_on(const Actor& attacker, const Actor& other, bool sweeps);
    // In the Steam version no attack or missile of an ally hurts a player (`0042b0d0`, `0042d9b0`).
    bool can_hurt_player(const Actor& actor) const;
    std::optional<std::uint32_t> find_hit_target(const Actor& attacker, float more_reach, bool second) const;
    // A creature without a target takes for it the one that has struck it, if that is of another side.
    static void retaliate(Actor& struck, const Actor& attacker);
    // Null when no active creature has this number.
    Actor* actor_with(std::uint32_t number);
    // Resolves an attack that lands: of a creature, and of the player.
    void strike(Actor& actor, const Landing& landing);
    void strike_player(Actor& actor, const Landing& landing);
    void strike_another(Actor& actor, Actor& struck, const Landing& landing);
    // Returns the rating of the armour that was hit: see `rules::CombatRules::wear_armour`.
    int wear_player_equipment(const rules::AttackResult& result);
    // A creature's hand gets to the gold of the player (1.5C `0042ad90`, Steam `00436b90`).
    void rob(Actor& actor);
    void strike_as_player(std::uint8_t held_combo_state);
    // Whether an attack of this NPC shoots with a magic weapon, and otherwise whether it strikes.
    bool shoots_magic(const data::Character& character) const;
    bool attacks_in_melee(const data::Character& character) const;
    void shoot_player_magic();
    float player_attack_delay(float seconds, bool melee) const;
    // The player's view direction, a unit vector, raised by `pitch_offset` units of angle.
    formats::Vec3 look_direction(float pitch_offset = 0) const;
    void land(const PlayerLanding& landing, double now);
    // The number of the breakable prop that an attack of the player would hit now with this reach.
    std::optional<std::uint32_t> breakable_within(float reach) const;
    void reward_attack(rules::AttackResult::Outcome outcome, std::size_t skill, Actor& target);
    // Pays the player for the death of a creature that it has hurt, once. Nobody is paid for a summoned one.
    void reward_kill(Actor& dead);
    void give_experience(data::Character& character, std::int32_t worth);
    // Whoever killed it.
    void update_kill_quests(const Actor& dead);
    data::Character* player_character() const { return player_ ? player_->character : nullptr; }
    // The number of the creature that the player faces as its foe, among those within `reach` world units. In the Steam
    // version the target goes first, whatever its angle.
    std::optional<std::uint32_t> foe_ahead(float reach) const;
    void clear_target_after_kill(Combatant by, const Actor& struck);
    // The missile of a creature leaves its hand, towards `target` (1.5C `0044ae80`, Steam `0045d0a0`).
    void fire_missile(std::size_t shooter, const std::optional<Target>& target);
    // The cast of a shot of its magic weapon. Nothing without such a weapon.
    std::optional<rules::Cast> magic_shot_of(Actor& actor);
    // The same for the player: at its target or the foe ahead, or without one where the player looks.
    void fire_player_missile();
    // A missile starts at `from`, aimed at `to`. Beyond 2,048 world units the aim strays, less for a higher
    // `steadiness`: twice a player's skill, or a creature's level + 2.
    // shortcut: it starts from three quarters up the shooter, where the game has it start from the hand; take the
    // hand's place from the pose once a missile is seen to start beside it.
    void launch(Missile missile, bool thrown, const formats::Vec3& from, formats::Vec3 to, int steadiness);
    // shortcut: no missile stays stuck in its target; add it once a scene can attach an item to a bone for a time.
    void update_missiles(float seconds);
    // The missile meets the creature with this number, or the player. False when it flies on (1.5C `00428ba0`,
    // Steam `0042d9b0`).
    bool land(const Missile& missile, std::uint32_t on);
    bool land_on_player(const Missile& missile);
    bool land_on(Actor& target, const Missile& missile);
    // Nobody is hurt that levitates, or that falls into water, however shallow.
    void apply_fall_damage();
    // The player holds its breath while its head is under water, and drowns when the breath runs out.
    void update_breath(float seconds);
    // 1.5C `004187f0`, Steam `004269e0`.
    effects::Guard guard_of(std::uint32_t creature, const formats::Vec3& from, float arc) const;
    void break_prop(std::uint32_t object, double now);
    // Places a dropped item where it lands: it starts `raised` above `place` and then moves `by` horizontally.
    void drop(std::uint16_t item, const formats::Vec3& place, float raised, const formats::Vec3& by,
              std::optional<float> seconds_left = std::nullopt, bool with_stars = false,
              std::optional<data::ItemMake> make = std::nullopt, bool flew = false,
              std::optional<data::Character::Carried> carried = std::nullopt);
    // Rolls the quality of a found item. Empty in the Collector's Edition, where every item is made as its record
    // says.
    std::optional<data::ItemMake> found_item_make(std::uint16_t item, int level);
    void drop_broken_prop_treasure(const ActiveProp& prop);
    // Puts an item at the bone of a prop, or takes away what the prop holds.
    void attach(const SceneEvents::AttachedItem& wanted);
    // Has the items that events have placed in this level lie there.
    void sync_placed_items();
    bool is_usable_in_slot(std::int32_t slot) const;
    void move_chessman(const SceneEvents::ChessMove& move);
    void reset_chess(const SceneEvents::Chessmen& men);
    // Takes a placed creature out of the world and spawns it again with full hit points.
    void respawn(Actor& actor, const formats::Vec3& place, float heading);
    // Null when no creature placed in this level has the id.
    Actor* creature_with(formats::SceneObjectId id);
    void teleport_creature(Actor& actor, std::int32_t level, const formats::Vec3& place, bool snaps_to_ground);
    void run_script_commands(Actor& actor, const std::vector<NpcScript::Command>& commands);
    void drop_container_treasure(const SceneEvents::Treasure& treasure);
    // A trap sends the missile of its effect at the player (1.5C `0053bd30`, Steam `0056ef70`).
    void spring(const SceneEvents::Sprung& sprung);
    // A trap without an effect spawns its monster exactly at its prop.
    void ambush(const SceneEvents::Ambush& ambush);
    // A prop that is drawn, where it was placed.
    struct StandingProp {
        // Its record of D6PROP.DAT.
        std::size_t kind = 0;
        // `formats::PropRecord::Flag`.
        std::uint32_t flags = 0;
        formats::Vec3 position;
        float heading = 0;
        float radius = 0;
        // Its own sound effect, 0 for none.
        std::int32_t sound = 0;
        // How far its middle is over its position, where its sounds come from.
        float middle = 0;
        // How far its middle is over its position for who looks at it, half of its height there.
        float seen_middle = 0;
        // The world transform of its bone for items, if it has that bone.
        std::optional<model::Matrix> gem_base{};
        bool usable = true;
        bool is_front_only = false;
        bool used_unseen = false;
        // The place of its bone for effects, if it has that bone.
        std::optional<formats::Vec3> emit_base{};
        const model::Drawable* drawable = nullptr;
        model::Matrix transform = model::identity;
    };
    static StandingProp standing(const ModelledProp& made);
    // Tells the events how a new prop is made, and the prop what they have done to it so far.
    void tell_events_of(const ModelledProp& made, ActiveProp& prop);
    // Null for a prop that is not there.
    const StandingProp* standing_prop(formats::SceneObjectId id) const;
    // The ladder that a prop belongs to, if the player can get onto it now.
    std::optional<Ladder> ladder_in_reach(std::uint32_t object) const;
    // False for a prop that is no Moon Bridge.
    bool use_moon_bridge(std::uint32_t object);
    // A dead creature drops what it carried, and once its corpse is gone, what was still on it.
    void drop_carried_items(Actor& actor);
    void drop_corpse_items(const Actor& actor);
    void drop_beside(const Actor& actor, std::span<const std::uint16_t> items, bool identified = true);
    void drop_beside(const formats::Vec3& feet, std::uint16_t item, std::optional<data::ItemMake> make,
                     std::optional<data::Character::Carried> carried = std::nullopt);
    // An item as the player gets it that nobody has carried yet.
    data::Character::Carried find(std::uint16_t item, std::optional<data::ItemMake> make);
    void give_player(data::Character::Carried given);
    // Steam version: whatever the player got since the last call goes to its book, to its slot, or to the ground when
    // the pack is full.
    void store_new_items();
    formats::Vec3 random_offset(float min, float max);
    void move_doors(float seconds);
    level::Clearance clear_doorway(const level::Door& door, const std::vector<level::ModelPlacement>& next,
                                   const formats::Vec3& by);
    void run_events(float seconds, const std::optional<Target>& player);
    void apply_event_outcome(double now);
    void send(const SceneEvents::SentDoor& sent);
    void launch_event_effect(const SceneEvents::Launched& launched);
    // Nothing for a number of 0 and below. `creature` is the number of the creature, or the player, that the sound
    // stays with.
    void start_sound(std::int32_t number, const formats::Vec3& from, std::optional<std::uint32_t> creature = {});
    // What the animations of a creature or the player play in a step of `seconds` up to `now`.
    void play_animation_sounds(const Actor& actor, float seconds, double now);
    void play_animation_sounds(const PlayerCharacter& player, float seconds, double now);
    void play_cues(const AnimationSounds::Creature& creature, const formats::Vec3& feet, float seconds, double now);
    // A sound of a group of the creature's voice (`rules::CreatureVoices::Group`), whatever its cooldown.
    void play_voice(const Actor& actor, std::size_t group);
    void update_voice(Actor& actor, float seconds, const std::optional<Target>& target, bool held);
    void update_player_voice(float seconds);
    void start_sound_of(Combatant who, std::int32_t number);
    // The number of the sound of whoever a spell damages.
    std::int32_t spell_hit_sound();
    // An emitter on a hand is heard as it appears.
    void start_hand_emitter_sounds();
    // What is heard as something to pick up appears.
    static constexpr std::int32_t find_sound = 64;
    void start_find_sound(const formats::Vec3& from);
    // The player blows Galdryn's Horn, which it can use now.
    void blow_horn();
    // Gives the player the award that world flag 11 of segment 12 asks for, and clears the flag.
    void give_relic_award();
    // The swings, shots and throws that are due, and the falls of giants.
    void play_attack_sounds(Combatant by);
    // `by_magic`: the attack does more than its damage.
    void play_impact(const Attack& attack, const rules::AttackResult& result, bool by_magic);
    // Damage that no attack deals.
    void play_wound(Combatant on, int damage);
    std::uint16_t weapon_sound_class(Combatant who) const;
    // What it wears. Null for none.
    const data::ItemRecord* shield_item_of(Combatant who) const;
    void start_event_sound(const SceneEvents::Sound& sound);
    void start_door_sound(const level::MovingDoors::Leg& leg);
    // What the events did to the player in this update.
    void apply_events_to_player(float seconds);
    // Turns the props of `data::SceneRules::spinners` that are on this level.
    void turn_spinners(float seconds, double now);
    // What Levitation and the `data::SceneRules::force_areas` of this level do to the player in this update.
    void apply_forces_to_player(float seconds);
    void fully_heal_player();
    void apply_hazard_to_player(const SceneEvents::Exposure& exposure, float seconds);
    // Damage at the feet of the player: no guard blocks it, and it pushes nobody. Returns what the resistance has left.
    int damage_player(int amount, data::DamageType type);
    void burn_player(int amount);
    void incinerate_player();
    void push_away(const SceneEvents::Blast& blast);
    // Moves a prop or an item to where the events have it.
    void sync_with_events(formats::SceneObjectId object, double now);
    bool is_player_standing_on(const SolidProp& prop) const;
    void push(const SceneEvents::Push& push);
    void move_solids(float seconds, double now);
    formats::SceneObjectId id_of(std::uint32_t object) const;
    ActiveProp* find_turning_prop(formats::SceneObjectId id);

    // A request for creatures around the player (1.5C `00464540`).
    struct EncounterRequest {
        // Nothing for a monster drawn from the tables of the place.
        std::optional<std::uint16_t> monster;
        // The spot that an event gives. A random encounter finds its own.
        std::optional<formats::Vec3> at;
        bool snaps_to_ground = true;
        // See `level::SpawnFlag`.
        std::uint32_t flags = 0;
        // The most cells around the spot that are tried, and the creatures asked for. 0 stands for 25 cells, and for
        // no count.
        int cells = 0;
        int count = 0;
    };
    // The creatures spawned in mid-play that are there, dead or alive.
    struct SpawnCounts {
        int all = 0;
        int fighting = 0;
        int bystanders = 0;
    };
    // Counts the time and the player's distance to the next random encounter, and spawns it when it is due. `walked`:
    // how far the player went in these `seconds`, in world units.
    void update_encounter_clock(float seconds, float walked);
    void spawn(const EncounterRequest& request);
    struct Spawned;
    Spawned& spawn_at(std::uint16_t monster, const formats::Vec3& place, float heading, std::uint32_t flags,
                      int stronger);
    // The number of the creature. Nothing when there is no room for it.
    std::optional<std::uint32_t> spawn_one(const SceneEvents::NewCreature& wanted);
    using Spawner = SceneEvents::Spawner;
    void update_spawners(float seconds, std::span<const SceneEvents::Occupant> occupants);
    // False once the spawner is done.
    bool update_spawner(Spawner& spawner, float seconds, std::span<const SceneEvents::Occupant> occupants);
    // Whether the creature with this number, spawned in mid-play, is there and alive.
    bool is_alive(std::uint32_t spawned_creature) const;
    // The place of a cell of the square around `spot`, by its place in the order of the cells. Nothing when no
    // creature can be put there.
    std::optional<formats::Vec3> cell_position(const formats::Vec3& spot, int tried, float width,
                                               bool snaps_to_ground) const;
    int summoned_by_players() const;
    // What a summoned creature does first.
    static void start_summoned(Actor& actor, const data::LevelState::Summoned& summoned);
    void update_summoned(float seconds);
    SpawnCounts count_spawned() const;
    // Whether an NPC talks with the player.
    bool is_in_conversation() const;
    bool is_held(const Actor& actor) const;
    rules::Players players() const;
    // Empty on the overworld.
    std::optional<std::uint8_t> current_level() const;
    std::optional<formats::Vec3> place_on_ground(const formats::Vec3& place) const;
    // Whether a creature of this radius can be put at `feet` (1.5C `00463bb0`).
    bool is_free(const formats::Vec3& feet, float radius) const;
    // A free spot of the overworld `away` from the player, with the heading from the player to it (1.5C `004641f0`).
    std::optional<std::pair<formats::Vec3, float>> overworld_spot(float away) const;
    // The same in a level (1.5C `004d5b60`): at a waypoint that no creature stands at and the player does not see from
    // within 28,672 units.
    std::optional<std::pair<formats::Vec3, float>> waypoint_spot();
    // Whether a creature spawned in mid-play is so far from the player that the game removes it (1.5C `00497340`).
    bool is_left_behind(const Actor& actor) const;

    WorldFlags* flags_;
    SceneEvents* events_;
    std::optional<rules::CombatRules> combat_rules_;
    Rulesets rulesets_;
    std::optional<rules::Growth> growth_;
    const data::ItemTable* items_ = nullptr;
    const data::SpellTable* spells_ = nullptr;
    const data::CharacterRules* characters_ = nullptr;
    const data::SceneRules* scene_rules_ = nullptr;
    std::size_t segment_ = 0;
    std::optional<std::size_t> moon_bridge_;
    static constexpr float first_pool_tick_delay = 2.0F;
    // In seconds, for a player who stands in one.
    float pool_tick_timer_ = first_pool_tick_delay;
    float fire_tick_timer_ = 0;
    std::optional<rules::SpellBook> spell_book_;
    std::optional<rules::Spells> spell_rules_;
    std::optional<rules::StatusRules> status_rules_;
    // What the streams have given: by who casts, who is touched and the spell.
    std::map<std::tuple<std::optional<std::uint32_t>, std::uint32_t, std::uint16_t>, rules::StreamDamageTicker>
        stream_tickers_;
    // In seconds. The pools of all creatures fill at once.
    float regeneration_timer_ = rules::give_back_interval;
    std::optional<rules::TreasureTables> treasures_;
    const data::ItemModelTable* item_models_ = nullptr;
    std::minstd_rand random_{std::random_device{}()};
    GroundItems ground_items_;
    std::vector<Missile> missiles_;
    SpellFlights spell_flights_;
    std::optional<effects::Surroundings> effect_surroundings_;
    // Keyed by object number.
    std::map<std::uint32_t, StandingProp> standing_props_;
    // `overworld_level` for the overworld.
    std::int32_t level_ = overworld_level;
    level::MovingDoors doors_;
    bool has_moved_doors_ = false;
    // All doors have been told to move at once, and their waypoints are not yet updated.
    bool all_doors_sent_ = false;
    Obstacles obstacles_;
    Paths paths_;
    // The object numbers, within the level, of the creatures that are dead from the start.
    std::set<std::uint32_t> dead_;
    std::vector<ActiveProp> props_;
    std::vector<std::pair<std::uint32_t, bool>> shown_props_;
    std::vector<std::uint32_t> walked_props_;
    std::vector<std::uint32_t> changed_props_;
    std::vector<EffectLaunch> effect_launches_;
    // For the next update.
    std::vector<EffectLaunch> pending_effects_;
    std::vector<SoundStart> sounds_;
    std::optional<AnimationSounds> animation_sounds_;
    std::vector<Dust> dust_;
    std::optional<rules::CreatureVoices> voices_;
    float cough_timer_ = 0;
    // The creatures and the sockets that had an emitter at the last update.
    std::vector<std::pair<std::uint32_t, std::uint8_t>> lit_hands_;
    // The row of `data::SceneRules::door_sounds` for each door that an event has sent, by the door's id.
    std::map<std::uint32_t, std::size_t> sounds_of_doors_;
    Fighting fighting_;
    std::vector<Notice> notices_;
    std::vector<HitReport> hit_reports_;
    float prop_move_timer_ = 0;
    // The time of the last `update`.
    double now_ = 0;
    std::vector<Actor> actors_;
    // The creatures as they were when the update began.
    std::vector<Fellow> fellows_;
    bool can_creatures_fight_ = false;
    std::vector<data::CreatureState> remembered_;
    // What `sync_placed_items` has put into `ground_items_`.
    std::vector<data::SegmentState::PlacedItem> placed_items_;
    std::vector<std::uint32_t> remembered_broken_;
    std::vector<data::LevelState::Spinner> spinners_;
    // See `data::LevelState`.
    std::optional<std::uint32_t> thrown_by_;
    float pull_seconds_ = 0;
    std::span<const std::string> socket_names_;
    std::optional<PlayerCharacter> player_;
    Steering steering_;
    struct Charge {
        // The number of the creature that the player runs at.
        std::uint32_t at = 0;
        // How far that was at the last step.
        float left = 0;
    };
    std::optional<Charge> charge_;
    std::optional<Spawning> spawning_;
    bool encounters_paused_ = true;
    bool creatures_held_ = false;
    bool is_in_conversation_ = false;
    bool damage_stops_healing_ = false;
    bool goblin_mage_footsteps_ = false;
    bool attacks_break_props_ = false;
    EncounterClock own_encounter_clock_;
    EncounterClock* encounter_clock_ = &own_encounter_clock_;
    std::vector<level::Spawn> spawns_;
    // What the events have asked for and could not be spawned without a player.
    std::vector<SceneEvents::SpawnRequest> pending_spawns_;
    struct Spawned {
        std::uint32_t spawn_flags = 0;
        // What the encounter added to the strength of the creature, in tenths: see `Actor::arm`.
        int stronger = 0;
        bool stays = false;
        bool bystander = false;
        std::optional<data::LevelState::Summoned> summoned{};
    };
    // The creatures spawned in mid-play, keyed by their numbers.
    std::map<std::uint32_t, Spawned> spawned_;
    std::vector<data::LevelState::Spawned> remembered_spawned_;
    std::uint32_t next_spawned_ = level::first_spawned_creature;
};

} // namespace odl::simulation
