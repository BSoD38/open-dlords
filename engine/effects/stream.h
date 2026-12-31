#pragma once

#include "engine/effects/billboard.h"
#include "engine/effects/active_effects.h"
#include "engine/effects/light.h"
#include "engine/effects/random.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace odl::effects {

// Sprites emitted one after another from the effect towards its target. They grow as they fly, land where
// something stops them or at the end of their reach, then drift away and fade out. A cloud is different:
// sprites appear around a point and rise as they fade out.
struct Stream {
    // The second and third are 0 for a kind with one texture.
    std::array<std::uint16_t, 3> textures{};
    // Size multiplier for the parts of each texture.
    std::array<float, 3> scales{1.0F, 1.0F, 1.0F};
    Blend blend = Blend::Alpha;
    // Seconds between two parts.
    float interval = 0;
    float first_half_size = 0;
    float last_half_size = 0;
    // World units a second.
    float speed = 0;
    // Out of 255.
    float opacity = 255.0F;
    // It emits parts for this many seconds.
    float seconds = 0;
    // The vertical speed, in world units a second, added over the last quarter of a part's reach.
    float lift = 0;
    float reach = 0;
    float fading_seconds = 0;
    float speed_once_landed = 1024.0F;
    // How much wider than its body a creature is for a part that flies at it, in world units.
    float touches_within = 0;
    // A part loses a quarter of its speed a second.
    bool slows = false;
    // Its parts rise straight up, and touch a creature that they are inside of.
    bool upwards = false;
    bool cloud = false;
    // Parts with the second texture do not animate.
    bool second_stays = false;
};

// Empty for a kind that is no stream.
std::optional<Stream> stream_of(EffectKind kind);

inline constexpr float cloud_appearing_seconds = 1.5F;

// A sprite of a stream or a cloud, in world units.
struct StreamPart {
    formats::Vec3 position;
    // A unit vector.
    formats::Vec3 direction;
    // World units a second.
    float speed = 0;
    // The distance flown; for a sprite of a cloud, its age in seconds.
    float flown = 0;
    // The distance flown at which it reaches full size.
    float grown_at = 0;
    // Set once it has landed (a cloud sprite: once it has fully appeared). It is removed when it has faded
    // out.
    bool fading = false;
    float seconds_fading = 0;
    // Which of its kind's textures it uses: 0 and 1 use the first (1 plays the frames backwards), 2 the
    // second and 3 the third.
    std::uint8_t variant = 0;
    // The first frame that it shows, as a share of its texture's frames out of 65,536, and how many frames have
    // gone by since.
    std::uint16_t first_frame = 0;
    std::uint16_t frames_gone_by = 0;
    // The number of the creature that sent it: the one that made the stream, or one that sent it back.
    std::optional<std::uint32_t> source;
};

// Which of `Stream::textures` a part uses.
constexpr std::size_t texture_place(std::uint8_t variant) {
    return variant < 2 ? 0U : variant - 1U;
}

// A part of a stream that has landed on a creature.
struct StreamTouch {
    std::uint32_t creature = 0;
    std::optional<std::uint32_t> source;
    formats::Vec3 at;
};

// The parts of one stream or cloud, and their movement.
struct Flow {
    std::vector<StreamPart> parts;
    float seconds = 0;
    // Where a cloud is now. Nothing before its first `advance`, and for a stream.
    std::optional<formats::Vec3> cloud_at;
    // The cloud has reached its target, and stays.
    bool arrived = false;

    // `effect` says where the stream is and where it is aimed. Returns the creatures that its parts landed on.
    std::vector<StreamTouch> advance(const Stream& stream, const Effect& effect, float seconds_gone_by,
                                     Random& random, const Obstacle& obstacle, const Surroundings& around);
    bool is_over(const Stream& stream) const { return parts.empty() && seconds >= stream.seconds; }
};

// The state of the flight of a spell in the simulation, for the drawn effect to copy.
struct Flight {
    Effect effect;
    Flow flow{};
    bool over = false;
};

} // namespace odl::effects
