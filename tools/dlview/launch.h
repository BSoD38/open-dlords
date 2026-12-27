#pragma once

#include "engine/effects/effect_lives.h"
#include "engine/effects/light.h"
#include "engine/formats/vec3.h"
#include "engine/scene/effects.h"

#include <array>
#include <cstddef>
#include <optional>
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

// One of those names, or the game's number of a kind of effect that the code runs.
std::optional<odl::effects::EffectKind> launch_named(std::string_view name);

// Both take the camera's position in world units; `ahead` is a unit vector. What stays is put ahead
// of the camera, no farther than `obstacle` lets it.
void launch(odl::scene::Effects& effects, odl::effects::EffectKind kind, const odl::formats::Vec3& camera,
            const odl::formats::Vec3& ahead, const odl::effects::Obstacle& obstacle);
// An emitter of a kind.
void emit(odl::scene::Effects& effects, std::size_t kind, const odl::formats::Vec3& camera,
          const odl::formats::Vec3& ahead, const odl::effects::Obstacle& obstacle);
