#pragma once

#include "engine/data/attachment_table.h"
#include "engine/effects/effect_lives.h"
#include "engine/effects/light.h"
#include "engine/formats/vec3.h"
#include "engine/scene/effects.h"
#include "engine/simulation/actor.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

// The lit effects that the viewer launches from the camera, by the names the command line takes
// and in the order of the keys 1 to 5.
struct Launch {
    std::string_view name;
    odl::effects::LitKind kind;
};

inline constexpr std::array<Launch, 5> launches{{{"fire", odl::effects::LitKind::FireMissile},
                                                 {"bolt", odl::effects::LitKind::Bolt},
                                                 {"shadow", odl::effects::LitKind::ShadowMissile},
                                                 {"orb", odl::effects::LitKind::Orb},
                                                 {"swirl", odl::effects::LitKind::Swirl}}};

// Parses one of those names, or the game's id of an effect kind that the code implements.
std::optional<odl::effects::EffectKind> launch_named(std::string_view name);

// A creature to put an effect on: its id, its centre in world units, and the socket where its body carries a shield.
struct LaunchedOn {
    std::uint32_t creature = 0;
    odl::formats::Vec3 middle;
    std::optional<std::uint8_t> shield;
};

// The creature that the camera looks at, or else the nearest visible one.
std::optional<LaunchedOn> creature_ahead(std::span<odl::simulation::Actor> actors, const odl::formats::Vec3& eye,
                                         const odl::formats::Vec3& ahead,
                                         const odl::data::AttachmentTable& attachments);

// Both functions take the camera's position in world units; `ahead` is a unit vector. A stationary effect is placed
// ahead of the camera, no farther than `obstacle` allows. A kind that sits on a creature or homes in on one is
// launched on `on`, at the game's socket for that kind if it has one.
void launch(odl::scene::Effects& effects, odl::effects::EffectKind kind, const odl::formats::Vec3& camera,
            const odl::formats::Vec3& ahead, const odl::effects::Obstacle& obstacle,
            const std::optional<LaunchedOn>& on = std::nullopt);
// Creates a particle emitter of kind `kind`.
void emit(odl::scene::Effects& effects, std::size_t kind, const odl::formats::Vec3& camera,
          const odl::formats::Vec3& ahead, const odl::effects::Obstacle& obstacle);
