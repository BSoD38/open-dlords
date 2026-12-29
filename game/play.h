#pragma once

#include "controls.h"

#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/camera/follow.h"
#include "engine/data/save.h"
#include "engine/render/device.h"
#include "engine/render/targets.h"
#include "engine/rules/making.h"
#include "engine/scene/level_scene.h"
#include "engine/scene/overworld_scene.h"
#include "engine/simulation/party_member.h"
#include "engine/simulation/scene_events.h"
#include "engine/simulation/world_flags.h"

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

// What is read of the installed game.
struct Game {
    Game(const std::filesystem::path& directory, const std::filesystem::path& import_dir,
         odl::assets::Install::Report report)
        : install(directory, std::move(report)), tables(odl::assets::Tables::read(install, import_dir)),
          models(install, tables), levels(install, &tables) {}

    odl::assets::Install install;
    odl::assets::Tables tables;
    odl::assets::ModelLibrary models;
    odl::assets::LevelLibrary levels;
};

struct Start {
    // Goes before the level and the hour.
    std::optional<odl::data::Save> save;
    // The name of a level; without one, the overworld.
    std::optional<std::string> level;
    // From 0 to 24.
    float hour = 12.0F;
    // See `odl::level::MovingDoors::blocked_try_again`.
    bool blocked_doors_try_again = true;
};

// The game as it is played: the leader of the party in a level or on the overworld, going from one
// to another as the events have it, and the camera that follows. All it is made from has to outlive it.
// shortcut: nothing goes on in those levels of a segment that the party is not on; have every level that
// is loaded go on.
class Play {
public:
    // A conversation of the leader with a character.
    struct Talk {
        // The kind of monster that the character is.
        std::uint16_t kind = 0;
        // What it has said, the oldest first.
        std::vector<std::string> said;
        // What the leader can ask it about. Nothing while there is more to read.
        std::vector<odl::simulation::CharacterScript::Topic> topics;
        bool more_to_read = false;
    };
    // What a character says over its head for a while, and where its head is, in world units.
    struct Aside {
        odl::formats::Vec3 above;
        std::string text;
    };

    Play(const odl::render::Device& device, VkRenderPass render_pass, const Game& game, const Start& start);

    void advance(float seconds, const Controls::Input& input);
    // Has the leader pick up the item at its feet, or else use the nearest thing in front of it: a prop, an item,
    // a character to speak to, or a body to search. To use a body that it searches takes all.
    void use_what_is_ahead();
    // Opens or shuts every door of the level.
    void move_doors();
    // Null while the leader talks with nobody.
    const Talk* talk() const { return talk_ ? &*talk_ : nullptr; }
    // The leader has read what was said, asks about one of the topics, or ends the conversation.
    void read_on();
    void ask(const std::string& topic);
    void end_talk();
    std::vector<Aside> asides() const;
    // The body that the leader searches. Null while it searches none.
    const odl::simulation::Actor* searched() const;
    // By its place in `Actor::holds`.
    void take_from_the_body(std::size_t which);
    void end_search() { searched_.reset(); }
    // What the leader has got lately, the oldest first.
    struct Gain {
        odl::simulation::Simulation::Got got;
        float seconds_left = 0;
    };
    const std::vector<Gain>& gains() const { return gains_; }
    // Where a place of the world is in a picture as wide as `aspect` times its height, from 0 at
    // the left and the top to 1. Nothing for one that is not in it.
    std::optional<glm::vec2> on_screen(const odl::formats::Vec3& place, float aspect) const;
    // The quest that a character has shown the leader since this was last asked.
    std::optional<std::int32_t> take_shown_quest() { return std::exchange(shown_quest_, std::nullopt); }
    // Refuses a level that no segment has, and a leader that is dead.
    odl::data::Save save() const;
    // Refuses a game of the other release, or one in a level that cannot be read, and goes on as it was.
    // A member that the game has no character for gets the one that a new game starts with.
    void load(const odl::data::Save& save);
    // The member that the player leads, and the most hit points that it can have.
    const odl::data::Character& character() const { return character_; }
    std::int32_t most_hit_points() const;
    // The seconds for which it can still hold its breath, and the most of them.
    std::int32_t breath() const;
    std::int32_t most_breath() const;
    // Another in its place, where it stands. Every segment begins anew.
    void play_as(odl::data::Character character);
    // One that is made as a new game makes it. Throws std::out_of_range for a race that there is not.
    void play_as(const odl::rules::Choice& choice);
    // To be called inside the render pass, once per frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent);
    odl::render::Colour clear_colour() const;

    const odl::simulation::PartyMember& leader() const { return *simulation().leader(); }
    const odl::camera::FollowCamera& camera() const { return camera_; }
    const odl::simulation::Simulation& simulation() const {
        return level_ != nullptr ? level_->simulation() : *overworld_->simulation();
    }
    // What is launched where the party is. Null on a level that shows none.
    const odl::scene::Effects* effects() const {
        return level_ != nullptr ? level_->effects() : &overworld_->effects();
    }
    // The level that the party is on. Null on the overworld.
    const odl::assets::Level* level() const { return level_ != nullptr ? &level_->level() : nullptr; }

private:
    struct Spot {
        odl::formats::Vec3 feet;
        float heading = 0;
        // It stays there, and is not put on what is under it.
        bool swims = false;
    };

    odl::simulation::Simulation& simulation() {
        return level_ != nullptr ? level_->simulation() : *overworld_->simulation();
    }
    // The member that a new game starts with.
    odl::data::Character new_member();
    // Null where nothing happens.
    odl::simulation::SceneEvents* events();
    // Null for a segment that the party has not been in.
    const odl::data::SegmentState* state_of(std::size_t segment) const;
    // What has become of those that it has been in, with the one that it is in as that is now.
    std::vector<odl::data::SegmentState> segments_now() const;
    // Has the party be on a level that it has not been on since it came to the segment.
    void enter(odl::assets::Level level);
    void enter_the_overworld();
    // Puts the leader on what the party has come to.
    void stand(Spot spot, bool onto_the_ground);
    void move(const odl::simulation::SceneEvents::Moved& moved);
    void travel(const odl::simulation::SceneEvents::Journey& journey);
    // Leaves everything of the segment behind. Without a level, for the overworld.
    void change_segment(std::optional<odl::assets::Level> level);
    void follow(float seconds, bool holds_the_swing);
    // Takes what the characters have said since the last update.
    void listen(float seconds);
    // Null while the leader talks with nobody.
    odl::simulation::CharacterScript* talking();
    // How far in front of the leader a thing is that is within its reach, in world units.
    std::optional<float> in_reach(const odl::formats::Vec3& centre, float radius) const;
    // The nearest thing that the leader can use: one of these or none.
    struct Ahead {
        std::optional<std::uint32_t> prop{};
        // The id of an item that lies there.
        std::optional<std::uint32_t> item{};
        // The index of a creature among the actors, one to speak to or a body to search.
        std::optional<std::size_t> creature{};
    };
    Ahead what_is_ahead(bool items_too = true);
    void use(std::uint32_t prop);
    void gain(const std::optional<odl::simulation::Simulation::Got>& got);
    // In the units of the scene that is on show, from world units.
    float scene_units() const;
    glm::dvec3 camera_position() const;
    odl::scene::Camera view(float aspect) const;

    const odl::render::Device& device_;
    const VkRenderPass render_pass_;
    const Game& game_;
    const bool blocked_doors_try_again_;
    float hour_;
    const bool steam_release_;
    std::minstd_rand random_{std::random_device{}()};
    odl::data::Character character_;
    odl::simulation::WorldFlags flags_;
    // Those that the party has been in, as it left them.
    std::vector<odl::data::SegmentState> segments_;
    // Of the segment that the party is in, unless that is the overworld.
    std::optional<odl::scene::SegmentLogic> logic_;
    // Those of its levels that the party has been on, by their numbers in the segment.
    std::map<std::size_t, std::unique_ptr<odl::scene::LevelScene>> levels_;
    // The one that the party is on, or else it is on the overworld.
    odl::scene::LevelScene* level_ = nullptr;
    std::optional<odl::scene::OverworldScene> overworld_;
    odl::camera::FollowCamera camera_;

    struct Said {
        std::size_t actor = 0;
        std::string text;
        float seconds_left = 0;
    };
    // The actor that the leader talks with, among those of the simulation.
    std::optional<std::size_t> talking_;
    std::optional<Talk> talk_;
    std::vector<Said> asides_;
    // Likewise the one whose body it searches.
    std::optional<std::size_t> searched_;
    std::vector<Gain> gains_;
    std::optional<std::int32_t> shown_quest_;
};
