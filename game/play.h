#pragma once

#include "controls.h"

#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/camera/follow.h"
#include "engine/render/device.h"
#include "engine/render/targets.h"
#include "engine/scene/level_scene.h"
#include "engine/scene/overworld_scene.h"
#include "engine/simulation/party_member.h"

#include <filesystem>
#include <optional>
#include <string>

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
    // The name of a level; without one, the overworld.
    std::optional<std::string> level;
    // From 0 to 24.
    float hour = 12.0F;
    // See `odl::level::MovingDoors::blocked_try_again`.
    bool blocked_doors_try_again = true;
};

// The game as it is played: the leader of the party in a level or on the overworld, and the camera
// that follows. `game` has to outlive it.
class Play {
public:
    Play(const odl::render::Device& device, VkRenderPass render_pass, const Game& game, const Start& start);

    void advance(float seconds, const Controls::Input& input);
    // Has the leader use the nearest prop in front of it, or speak to the nearest character there.
    void use_what_is_ahead();
    // Opens or shuts every door of the level.
    void move_doors();
    // To be called inside the render pass, once per frame.
    void draw(VkCommandBuffer commands, VkExtent2D extent);
    odl::render::Colour clear_colour() const;

    const odl::simulation::PartyMember& leader() const { return *simulation().leader(); }
    const odl::camera::FollowCamera& camera() const { return camera_; }
    const odl::simulation::Simulation& simulation() const {
        return level_ ? level_->simulation() : *overworld_->simulation();
    }

private:
    odl::simulation::Simulation& simulation() { return level_ ? level_->simulation() : *overworld_->simulation(); }
    void follow(float seconds, bool holds_the_swing);
    // How far in front of the leader a thing is that is within its reach, in world units.
    std::optional<float> in_reach(const odl::formats::Vec3& centre, float radius) const;
    // In the units of the scene that is on show, from world units.
    float scene_units() const;
    glm::dvec3 camera_position() const;

    const bool steam_release_;
    // One of the two.
    std::optional<odl::scene::LevelScene> level_;
    std::optional<odl::scene::OverworldScene> overworld_;
    odl::camera::FollowCamera camera_;
};
