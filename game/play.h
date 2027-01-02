#pragma once

#include "controls.h"

#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/speech_files.h"
#include "engine/assets/tables.h"
#include "engine/camera/follow.h"
#include "engine/data/save.h"
#include "engine/data/settings.h"
#include "engine/render/device.h"
#include "engine/render/targets.h"
#include "engine/rules/encounters.h"
#include "engine/rules/growth.h"
#include "engine/rules/inventory.h"
#include "engine/rules/lock_attempt.h"
#include "engine/rules/making.h"
#include "engine/rules/moon_bridge.h"
#include "engine/scene/level_scene.h"
#include "engine/scene/overworld_scene.h"
#include "engine/simulation/hit_report.h"
#include "engine/simulation/notice.h"
#include "engine/simulation/player_character.h"
#include "engine/simulation/scene_events.h"
#include "engine/simulation/spoken_lines.h"
#include "engine/simulation/world_flags.h"

#include <cstddef>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What is read of the version that is not played, for the rules that need it.
struct OtherVersion {
    OtherVersion(const std::filesystem::path& directory, const std::filesystem::path& import_dir,
                 odl::assets::Install::Report report)
        : install(directory, std::move(report)), tables(odl::assets::Tables::read(install, import_dir)) {}

    odl::assets::Install install;
    odl::assets::Tables tables;
};

// Data read from the installed game.
struct Game {
    Game(const std::filesystem::path& directory, const std::filesystem::path& import_dir,
         odl::assets::Install::Report report)
        : install(directory, std::move(report)), tables(odl::assets::Tables::read(install, import_dir)),
          models(install, tables), levels(install, &tables) {}

    odl::assets::Install install;
    odl::assets::Tables tables;
    odl::assets::ModelLibrary models;
    odl::assets::LevelLibrary levels;
    // Empty when the player has not given its folder.
    std::optional<OtherVersion> other_version;

    // Reads a file of the version in play, or of the other one when only that has it.
    std::vector<std::byte> read(std::string_view path) const {
        const bool is_from_other_version = other_version && !install.find(path) && other_version->install.find(path);
        return (is_from_other_version ? other_version->install : install).read(path);
    }

    odl::data::GameVersion version() const {
        return install.is_steam_version() ? odl::data::GameVersion::Steam : odl::data::GameVersion::Collectors;
    }
};

struct Start {
    // Takes precedence over `level` and `hour`.
    std::optional<odl::data::Save> save;
    // A level name. Without one, the game starts on the overworld.
    std::optional<std::string> level;
    // Time of day, from 0 to 24. Each new game begins at it.
    float hour = 12.0F;
    // See `odl::level::MovingDoors::blocked_try_again`.
    bool blocked_doors_try_again = true;
    // The game's options for the random encounters and for the difficulty of the monsters: see
    // `odl::rules::Encounters`.
    int random_encounters = 1;
    int monster_difficulty = 1;
    odl::data::RuleChoice rules;
    // No random encounter starts: see `odl::simulation::Simulation::pause_encounters`.
    bool no_random_encounters = false;
};

// A running game: the player in a level or on the overworld, the event-driven moves between them, and the follow
// camera. Everything passed to the constructor must outlive it.
// shortcut: only the player's current level is simulated; advance every loaded level of the segment.
class Play {
public:
    // A conversation between the player and a character.
    struct Talk {
        // The index of the character's simulation actor, and its creature kind.
        std::size_t speaker = 0;
        std::uint16_t kind = 0;
        // Topics that the player can ask about. Empty for a question outside a conversation.
        std::vector<odl::simulation::NpcScript::Topic> topics;
        // The replies to pick from, when what was said last is a question. They take the place of the topics.
        std::vector<std::string> replies;
    };
    struct Said : odl::simulation::NpcScript::Line {
        // The creature kind of the character that said it or was spoken to.
        std::uint16_t npc_kind = 0;
    };
    // Text shown over an NPC's head for a while, and the head position in world units.
    struct OverheadText {
        odl::formats::Vec3 above;
        std::string text;
    };

    Play(const odl::render::Device& device, VkRenderPass render_pass, const Game& game, const Start& start);

    // Applies at once. A player who is at a lock leaves it when the rules of the locks change.
    void set_rules(odl::data::RuleChoice rules);
    bool is_steam_ruled(odl::data::RuleGroup group) const;
    // Whether the player is in a conversation that goes by the rules of Steam. A question outside one does not count.
    bool is_steam_conversation() const;

    void advance(float seconds, const Controls::Input& input);
    // `advance` calls `does` when the player is about to leave a segment, with the player and the scene still there.
    void set_on_segment_exit(std::function<void()> does) { on_segment_exit_ = std::move(does); }
    // Whether a full page lies over the game. No time passes in the world behind it, but `advance` still shows what the
    // player does on the page. What stops in a conversation or at a lock needs no call.
    void set_behind_page(bool behind) { is_behind_page_ = behind; }
    // What the use key takes now. Ask again after each `advance`.
    odl::simulation::Simulation::Interactable interaction_target() const;
    // What is drawn at `place` of the screen, which is as for `on_screen`: see `Simulation::mouse_pick`.
    odl::simulation::Simulation::Interactable mouse_pick(glm::vec2 place, float aspect) const;
    // Makes the player use that: it works a prop, picks up an item, speaks to an NPC or searches a corpse. Using the
    // corpse again while searching it takes everything.
    void use_interaction_target();
    const odl::simulation::WorldFlags& flags() const { return flags_; }
    // See `Simulation::clear_target`.
    bool clear_target() { return simulation().clear_target(); }
    void cycle_target();
    // The option `target_cone` of the settings: a cone over the head of the target, and in Steam its name too. In the
    // Collector's Edition the cone is also over an NPC that the use key would speak to.
    void show_target_cone(bool shown) { target_cone_shown_ = shown; }
    bool is_target_cone_shown() const { return target_cone_shown_; }
    // An NPC that the game neither names nor marks until an event sets a flag for it.
    bool is_kept_secret(const odl::simulation::NpcScript& script) const;
    // Opens or closes every door of the level.
    void move_doors();
    const Talk* talk() const { return talk_ ? &*talk_ : nullptr; }
    // What was said since the last conversation began, by anybody, and the lines of the game among it, oldest first.
    // To be shown while `talk` is there.
    const std::deque<Said>& said() const { return said_; }
    // `ask`: asks about a topic. `answer`: picks one of `Talk::replies`. `end_talk`: ends the conversation, and picks
    // a reply when a question is open.
    void ask(const std::string& topic);
    void answer(std::size_t reply);
    void end_talk();
    std::vector<OverheadText> overhead_texts() const;
    const odl::simulation::SpokenLines& spoken_lines() const { return spoken_lines_; }
    // The corpse that the player is searching. Null when there is none.
    const odl::simulation::Actor* searched() const;
    // `which` is an index into `Actor::holds`.
    void take_from_corpse(std::size_t which);
    void take_all_from_corpse();
    void end_search() { searched_.reset(); }
    // The lock or the trap that the player is at since it used its prop, and the attempt that it makes there.
    struct Lock {
        odl::simulation::SceneEvents::Attempt at;
        odl::rules::LockAttempt attempt;
        // The number of the lockpick that the player chose to help, 0 for none.
        std::int32_t helper = 0;
    };
    // Null when the player is at none.
    const Lock* lock() const { return lock_ ? &*lock_ : nullptr; }
    // What the player does there. `start_lock` begins the countdown to the run of the pointer, `bash_lock` is the
    // button BASH, `pick_symbol` a click on one of `LockAttempt::wanted_symbols`, and `leave_lock` gives up.
    // `choose_for_lock` takes the lockpick at `place` of `Character::carried` to help, or none, until the pointer runs.
    void choose_for_lock(std::optional<std::size_t> place);
    void start_lock();
    void bash_lock();
    void pick_symbol(std::size_t index);
    void leave_lock();
    // The choice of the player at the Moon Bridge whose prop it has used, null when it is at none:
    // docs/systems/moon-bridge.md. The page of the bridge shows the choice and calls what follows, each as
    // `MoonBridgeChoice` has it. None of them counts during a departure, after which the choice is gone.
    // `activate_moon_bridge` departs, with the effect and the sounds: a page without a button for it calls it after
    // the third rune.
    const odl::rules::MoonBridgeChoice* moon_bridge() const { return moon_bridge_ ? &*moon_bridge_ : nullptr; }
    void show_next_moon_bridge(int step);
    void pick_rune(std::uint8_t rune);
    void clear_runes();
    void activate_moon_bridge();
    void leave_moon_bridge();
    // What the player has to be told of since the last call, oldest first. What it picks up is there after the next
    // `advance`.
    std::vector<odl::simulation::Notice> take_notices() { return std::exchange(notices_, {}); }
    // The hits of the last `advance` that the game shows, oldest first.
    std::vector<odl::simulation::HitReport> take_hit_reports() { return std::exchange(hit_reports_, {}); }
    // Projects a world position to screen coordinates, from 0 (left, top) to 1, for a screen of aspect ratio `aspect`
    // (width over height). Nothing when the position is off screen.
    std::optional<glm::vec2> on_screen(const odl::formats::Vec3& place, float aspect) const;
    // The sound effects that have started since the last call.
    std::vector<odl::simulation::Simulation::SoundStart> take_sounds() { return std::exchange(sounds_, {}); }
    // The quest that an NPC has shown the player since the last call.
    std::optional<std::int32_t> take_shown_quest() { return std::exchange(shown_quest_, std::nullopt); }
    // The heraldries that an NPC has the player choose from, empty for none. `take_heraldry` takes one of them. Until
    // then the offer stays, also in a saved game.
    std::vector<std::uint8_t> offered_heraldries() const;
    void take_heraldry(std::uint8_t number);
    // The number of the text of an item that the player has picked up since the last call.
    std::optional<std::uint32_t> take_shown_text() { return std::exchange(shown_text_, std::nullopt); }
    // Call it when the quest log opens. Returns the numbers of the quests that it lists until it closes.
    std::vector<std::uint8_t> open_quest_log();
    // Gives the character an id if it has none. Throws when the player is dead, or when the current level belongs to no
    // segment.
    odl::data::Save save();
    // Throws for a save from the other release, or in a level that cannot be read, and leaves the game unchanged. A
    // saved player without a character gets a new game's starting character.
    void load(const odl::data::Save& save);
    // Begins a new game on the overworld, with nothing of the one before. Throws std::out_of_range for a race that
    // does not exist.
    void begin_game(const odl::rules::Choice& choice);
    // As in `Start`. They hold from the next game that is begun or loaded.
    void set_encounters(int random_encounters, int monster_difficulty) {
        random_encounters_ = random_encounters;
        monster_difficulty_ = monster_difficulty;
    }
    // How many times `load`, `begin_game` or `play_as` has succeeded.
    std::uint32_t loads() const { return loads_; }
    // The player character, and its maximum hit points and mana.
    const odl::data::Character& character() const { return character_; }
    std::int32_t max_hit_points() const;
    std::int32_t max_mana() const;
    // How long the player can still hold its breath, and the maximum, in seconds.
    std::int32_t breath() const;
    std::int32_t max_breath() const;
    // An event has ended the game.
    bool is_over() { return events() != nullptr && events()->game_is_over(); }
    // Whether it ends with the film of the end and the credits.
    bool has_ending_films() { return events() != nullptr && events()->has_ending_films(); }
    // What the player can put on and use. A dead player does nothing of what follows. `place` is an index into
    // `Character::carried`.
    const odl::rules::Inventory& inventory() const { return inventory_; }
    bool put_on(std::size_t place, odl::rules::Inventory::Hand hand);
    void take_off(std::size_t place);
    // Steam version: moves the item of one `data::PackSlot` to another. False when it stays where it is.
    bool move_item(std::uint16_t from, std::uint16_t to);
    void use_item(std::size_t place);
    // The player drops `amount` of an item, identifies one, or mends one: by its skill in the Collector's Edition, and
    // with the repair kit at the place `kit` in the Steam version. False when it did not work.
    bool drop(std::size_t place, std::int32_t amount) { return simulation().drop_carried(place, amount); }
    bool identify(std::size_t place);
    bool mend(std::size_t place);
    odl::rules::Inventory::KitMend mend_with_kit(std::size_t kit, std::size_t place);
    // Collector's Edition: takes a duplicate out of the junk.
    bool keep_duplicate(std::size_t place) { return inventory_.keep_duplicate(character_, place); }
    // What the player can cast, mix and learn. `cast_again` repeats the spell of the last `cast`, and refuses nothing
    // without one.
    const odl::rules::SpellBook& spell_book() const { return spell_book_; }
    std::vector<odl::rules::SpellBook::Entry> spells() const {
        return spell_book_.entries(character_, simulation().caster_state());
    }
    odl::rules::Refusal cast(std::size_t place);
    odl::rules::Refusal cast_again();
    // Casts the spell of an item, or uses an item without one. In the Collector's Edition a spell that attacks becomes
    // ready instead, and the strikes of the player cast it until `toggle_ready_spell` or `swap_weapons` puts it away.
    odl::rules::Refusal use_or_cast(std::size_t place);
    bool has_ready_spell() const { return character_.spell_is_ready; }
    // The place in `Character::carried` of the spell that is ready or was ready last.
    std::optional<std::size_t> ready_spell_index() const;
    // Puts the spell that is ready away, or makes one ready: the last one, or else the first on a quick slot.
    // Does nothing in the Steam version.
    void toggle_ready_spell();
    // The key of a slot of `Character::quick_slots` was pressed. `use_pressed_quick_slot`, to be called once a frame,
    // then uses or casts what it holds, and after a strike casts the spell that is ready. In the Collector's Edition
    // the press waits until the player is free to act.
    void press_quick_slot(std::size_t slot);
    odl::rules::Refusal use_pressed_quick_slot();
    // Puts the item at `place` of `Character::carried` on a slot, and returns false when it does not fit.
    bool put_on_quick_slot(std::size_t slot, std::size_t place);
    void empty_quick_slot(std::size_t slot) { character_.quick_slots.at(slot) = 0; }
    void mix(const odl::data::SpellRecipe& recipe, int amount);
    void learn(std::size_t place);
    // Swaps the melee weapon in hand for the ranged weapon, or back, once the player is done with what it is doing.
    // A spell that is ready is put away instead.
    void swap_weapons();
    // How the player grows. `open_character_page` is when the Collector's Edition works out the player's level, and
    // returns true when it has risen.
    const odl::rules::Growth& growth() const { return growth_; }
    bool open_character_page() { return level_up(); }
    bool raise(odl::data::Attribute attribute) { return growth_.raise(character_, attribute); }
    // A player that learns Kung Fu holds its fists another way.
    bool raise_skill(std::size_t skill) {
        const bool raised = growth_.raise_skill(character_, skill);
        if (raised) {
            dress_player();
        }
        return raised;
    }
    // Steam version: what the player puts into its attributes, from when its equipment window opens to when it closes,
    // which raises them. Nothing while it is closed.
    const std::optional<odl::rules::BonusPoints>& bonus_points() const { return bonus_points_; }
    void open_equipment_window() { bonus_points_.emplace(character_); }
    void close_equipment_window() {
        if (bonus_points_) {
            bonus_points_->spend(character_);
            bonus_points_.reset();
        }
    }
    void put_in_bonus_point(odl::data::Attribute attribute) {
        if (bonus_points_) {
            bonus_points_->put_in_one(character_, attribute);
        }
    }
    void take_back_bonus_point(odl::data::Attribute attribute) {
        if (bonus_points_) {
            bonus_points_->take_back_one(attribute);
        }
    }
    // Replaces the player with `character` at the same position, on the same day and with the same flags. Every segment
    // is reset.
    void play_as(odl::data::Character character);
    // To be called inside the render pass, once per frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent);
    // Whether the scene draws the creature with this number: see `scene::LevelScene::draws`.
    bool draws(std::uint32_t creature) const;
    // Draws the player alone, or the creature with the number `of`, for an image of it. To be called inside a render
    // pass of its own, while no frame of `draw` is in flight.
    void draw_portrait(VkCommandBuffer commands, VkExtent2D extent, const odl::scene::TakePortrait& take,
                       std::uint32_t of = odl::level::player_number);
    // What the scene draws the player dressed by: what it wore at the end of the last `advance`. Null without a player.
    const odl::level::PlayerOutfit* shown_dress() const;
    odl::render::Colour clear_colour() const;

    const odl::simulation::PlayerCharacter& player() const { return *simulation().player(); }
    const odl::camera::FollowCamera& camera() const { return camera_; }
    const odl::simulation::Simulation& simulation() const {
        return level_ != nullptr ? level_->simulation() : *overworld_->simulation();
    }
    // The launched effects where the player is. Null on a level that shows no effects.
    const odl::scene::Effects* effects() const {
        return level_ != nullptr ? level_->effects() : &overworld_->effects();
    }
    // The level that the player is on. Null on the overworld.
    const odl::assets::Level* level() const { return level_ != nullptr ? &level_->level() : nullptr; }
    // Of the props around the player: see `scene::LevelScene::prop_sounds`.
    std::vector<odl::level::PropSound> prop_sounds() const {
        return level_ != nullptr ? level_->prop_sounds() : overworld_->prop_sounds();
    }
    // Whether the view is under water, by the head of the player.
    bool under_water() const { return level_ != nullptr ? level_->under_water : overworld_->under_water; }
    // From 1, and from 0 to 24.
    std::int32_t day() const { return day_; }
    float hour() const { return hour_; }

private:
    struct Spot {
        odl::formats::Vec3 feet;
        float heading = 0;
        // The player stays at `feet` and is not moved down to the ground.
        bool swims = false;
    };

    odl::simulation::Simulation& simulation() {
        return level_ != nullptr ? level_->simulation() : *overworld_->simulation();
    }
    odl::data::Character new_character(const odl::rules::Choice& choice);
    bool level_up();
    // Null when there are no scene events here.
    odl::simulation::SceneEvents* events();
    // Null for a segment that the player has not visited.
    const odl::data::SegmentState* state_of(std::size_t segment) const;
    const odl::data::LevelState* state_of(const odl::assets::LevelPlace& place) const;
    std::optional<odl::assets::LevelPlace> player_place() const;
    // The states of the visited segments, with the current segment's state up to date.
    std::vector<odl::data::SegmentState> segments_now() const;
    // Enters a level that the player has not visited since it came to the segment.
    void enter(odl::assets::Level level);
    void enter_overworld();
    // Places the player at `spot` in the current level or on the overworld.
    void stand(Spot spot, bool snaps_to_ground);
    // In the Collector's Edition the statuses of a player end when it changes level (`004922f0`), and its conditions do
    // not. The Steam version keeps both.
    void leave_statuses_behind();
    std::uint8_t weapon_stance() const;
    // Shows on the player what its character wears and holds now.
    void dress_player();
    void teleport_player(const odl::simulation::SceneEvents::Teleport& teleport);
    void travel(const odl::simulation::SceneEvents::SegmentChange& change);
    // Unloads the current segment and enters `level`, or the overworld without one.
    void change_segment(std::optional<odl::assets::Level> level);
    // Starts the level or the overworld that the player is in again, from `segments_`.
    void restart();
    void follow(float seconds, bool is_camera_held);
    // Turns the player to face away from a camera that orbits it. Does nothing with the game's own camera.
    void face_view();
    // The heading that this gives the player.
    std::optional<float> view_heading() const;
    // Takes what the characters have said since the last update.
    void listen(float seconds);
    // Null when the player is not in a conversation.
    odl::simulation::NpcScript* talking();
    void use(std::uint32_t prop);
    // Does to the lock or the trap what an outcome of the attempt says, and closes an attempt that is over.
    // `is_by_player` is false for what a Bash or the attempt that the player makes by itself comes to.
    void conclude_lock(std::optional<odl::rules::LockAttempt::Outcome> outcome, bool is_by_player);
    void advance_moon_bridge(float seconds);
    // The factor from world units to the units of the current scene.
    float scene_units() const;
    glm::dvec3 camera_position() const;
    // Null for nobody.
    const odl::simulation::Actor* target_cone_actor() const;
    odl::scene::Camera view(float aspect) const;

    const odl::render::Device& device_;
    const VkRenderPass render_pass_;
    const Game& game_;
    const bool blocked_doors_try_again_;
    const float first_hour_;
    std::int32_t day_ = 1;
    float hour_;
    const bool steam_version_;
    const odl::rules::Inventory inventory_;
    const odl::rules::Growth growth_;
    std::optional<odl::rules::BonusPoints> bonus_points_;
    const odl::rules::SpellBook spell_book_;
    int random_encounters_;
    int monster_difficulty_;
    odl::data::RuleChoice rules_;
    const bool no_random_encounters_;
    // One for all the scenes. No saved game has it.
    odl::simulation::Simulation::EncounterClock encounter_clock_;
    // Gives the simulation of a scene what the player has set, and the clock of the encounters.
    void set_up(odl::simulation::Simulation& simulation);
    bool is_swapping_weapons_ = false;
    odl::rules::Refusal make_ready(std::size_t place);
    // The number of the item that the pressed quick slot holds, 0 for none.
    std::int32_t pressed_item_ = 0;
    bool is_casting_ready_spell_ = false;
    bool is_behind_page_ = false;
    bool target_cone_shown_ = false;
    // The item whose spell was cast last. 0 for none.
    std::int32_t last_cast_ = 0;
    std::minstd_rand random_{std::random_device{}()};
    odl::data::Character character_;
    odl::simulation::WorldFlags flags_;
    // The states of the segments that the player has visited, as it left them.
    std::vector<odl::data::SegmentState> segments_;
    // The logic of the current segment. Empty on the overworld.
    std::unique_ptr<odl::scene::SegmentLogic> logic_;
    // The visited levels of the current segment, keyed by level number.
    std::map<std::size_t, std::unique_ptr<odl::scene::LevelScene>> levels_;
    // The player's current level. Null on the overworld.
    odl::scene::LevelScene* level_ = nullptr;
    std::optional<odl::scene::OverworldScene> overworld_;
    odl::camera::FollowCamera camera_;

    // The simulation actor index of the NPC that the player is talking with.
    std::optional<std::size_t> talking_;
    std::optional<Talk> talk_;
    std::deque<Said> said_;
    odl::assets::SpeechFiles speech_files_;
    odl::simulation::SpokenLines spoken_lines_;
    // The simulation actor index of the corpse that the player is searching.
    std::optional<std::size_t> searched_;
    std::optional<Lock> lock_;
    std::optional<odl::rules::MoonBridgeChoice> moon_bridge_;
    // Where the second sound of a departure from a Moon Bridge comes from. None at a bridge in a level.
    std::optional<odl::formats::Vec3> moon_bridge_sound_place_;
    std::vector<odl::simulation::Notice> notices_;
    std::vector<odl::simulation::HitReport> hit_reports_;
    std::optional<std::int32_t> shown_quest_;
    // The scripts and their instructions or functions that were reported as unknown to the interpreter.
    std::set<std::pair<std::int32_t, std::string>> reported_keywords_;
    std::optional<std::uint32_t> shown_text_;
    std::vector<odl::simulation::Simulation::SoundStart> sounds_;
    std::uint32_t loads_ = 0;
    std::function<void()> on_segment_exit_;
};
