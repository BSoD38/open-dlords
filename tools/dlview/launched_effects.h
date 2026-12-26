#pragma once

#include "engine/effects/light.h"
#include "engine/effects/lit_effects.h"
#include "engine/formats/vec3.h"

#include <array>
#include <optional>
#include <random>
#include <string_view>
#include <vector>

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

std::optional<odl::effects::LitKind> launch_named(std::string_view name);

// The effects launched and what they have left, with the light of each for a frame. Positions
// are in world units.
class LaunchedEffects {
public:
    struct Lit {
        odl::formats::Vec3 position;
        odl::effects::Light light;
    };

    // `ahead` is a unit vector. A kind that flies starts at the camera; one that stays is put
    // ahead of it, no farther than `obstacle` lets it.
    void launch(odl::effects::LitKind kind, const odl::formats::Vec3& camera, const odl::formats::Vec3& ahead,
                const odl::effects::Obstacle& obstacle);
    void advance(float seconds, const odl::effects::Obstacle& obstacle, const odl::formats::Vec3& camera);
    void clear();

    const std::vector<Lit>& lights() const { return lights_; }
    std::size_t alive() const { return effects_.alive().size(); }

private:
    // The game's texture of a burst has this many frames. The viewer does not read it.
    static constexpr unsigned burst_frames = 18;

    void light_the_frame(bool flicker_anew);

    odl::effects::LitEffects effects_{burst_frames};
    std::minstd_rand flickering_;
    std::vector<odl::effects::Flicker> flickers_;
    std::vector<Lit> lights_;
    double seconds_ = 0.0;
};
