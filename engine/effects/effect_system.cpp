#include "engine/effects/effect_system.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>

namespace odl::effects {

namespace {

using formats::Vec3;

using Textures = std::array<std::optional<std::uint16_t>, data::EmitterKind::max_textures>;

struct Sprite {
    std::uint16_t texture = 0;
    float half_width = 0;
    float half_height = 0;
    Blend blend = Blend::Additive;
    float frames_per_second = 1.0F / 0.033F;
    // The frames to play in order; all frames of the texture when empty.
    std::span<const std::uint8_t> sequence{};
    // A burst plays its frames once, and its effect lasts as long as that takes.
    bool once = false;
    // Fades out along with its effect.
    bool fades = false;
};

// Drawn behind the sprite, with a random frame of its texture every time it is drawn.
struct Glow {
    std::uint16_t texture = 0;
    float half_width = 0;
    float half_height = 0;
    // Out of 255.
    float alpha = 0;
};

// Sprites in a line along a missile's flight direction, each with a random frame every time it is drawn.
struct Row {
    std::uint16_t texture = 0;
    float half_size = 0;
    float spacing = 0;
};

// A strip from the effect to where its beam ends, turned about the beam to face the camera.
struct Beam {
    // 0 for an untextured strip of one colour.
    std::uint16_t texture = 0;
    float half_width = 0;
    std::array<float, 3> colour{};
    Blend blend = Blend::Additive;
};

// A model from the effect table, placed at the effect and facing its flight direction.
struct Model {
    std::uint16_t number = 0;
    // Replaces the scale that the table has for the model.
    float scale = 1.0F;
    float height_above = 0;
    float nearer_the_camera = 0;
    // Drawn with the transform of the body socket that the effect is on, at the body's scale.
    bool on_a_socket = false;
    // Its scale is per unit of the radius of the creature it is on. It is animated like a prop: switched
    // on, and off once the effect fades out.
    bool grips = false;
};

struct LightningColours {
    std::array<float, 3> start{};
    std::array<float, 3> end{};
};

struct Trail {
    std::uint16_t texture = 0;
    Blend blend = Blend::Alpha;
    // The maximum rise speed of a puff, in world units a second.
    float rise = 0;
    float seconds = 0;
    float growth = 1.0F;
    float half_size = 0;
    // Seconds between two puffs.
    float interval = 0;
    float opacity = 1.0F;
};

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
    // A part loses a quarter of its speed a second.
    bool slows = false;
    // Its parts fly straight up.
    bool upwards = false;
    bool cloud = false;
    // Parts with the second texture do not animate.
    bool second_stays = false;
};

struct Follower {
    std::uint16_t kind = 0;
    Textures textures{};
    float scale = 1.0F;
};

// Where the emitters that follow an effect are aimed.
enum class Aim : std::uint8_t {
    // Backwards along the missile's flight direction or the beam.
    Behind,
    Ahead,
    // Horizontal and rotating; the second emitter points the opposite way.
    Round,
    Nowhere,
};

// What the game draws of a kind of effect (1.5C `00522600`, `00523100`, `00523580`, `00521cc0`,
// `00523b60`, `00521a90`, `005246c0`, `00524210`, `00521800`, `0051f030`), the emitters it makes
// for it (`00521e30`, `00522c20`, `00523c50`, `00522a50`, `00523990`, `00523a40`, `00523f90`,
// `00521c00`, `00524450`, `00520f50`, `005211c0`, `005231d0`, `00523640`), its stream (`00526410`,
// `00527480`, `00526dd0`, `00527a80`, `00525970`), its lightning (`00528000`, `005ab830`) and its
// model (`00524ad0`, `005205e0`, `00520d70`, `00520330`, `00520b30`).
struct Look {
    std::optional<Model> model;
    std::optional<Glow> glow;
    std::optional<Sprite> sprite;
    std::optional<Row> row;
    // The texture of flat rings, stacked one above another, that widen around the effect.
    std::uint16_t rings = 0;
    // The texture of flat rings that rise over a creature, a new one every second.
    std::uint16_t rising_rings = 0;
    // Bubbles that rise to the surface of the water.
    bool bubbles = false;
    std::optional<Beam> beam;
    std::optional<LightningColours> lightning;
    std::optional<Trail> trail;
    std::optional<Stream> stream;
    std::array<std::optional<Follower>, 2> in_flight;
    Aim aim = Aim::Behind;
    // The first `in_flight` emitter sprays back against the launch direction, and the effect ends once both
    // emitters are gone.
    bool sprays_back = false;
    // Delay after the effect starts before the `in_flight` emitters are created.
    float in_flight_after = 0;
    std::array<std::optional<Follower>, 2> where_it_ends;
    // The glow fades in over its first second up to this opacity (out of 255), and the sprite up to twice
    // that. 0 when the kind is drawn at full opacity from the start.
    float fades_in_to = 0;
    // How far behind the effect its glow and sprite are drawn.
    float behind = 0;
    // How far behind the effect its following emitters and its trail are.
    float tail = 0;
};

constexpr std::uint16_t burst_texture = 99;
constexpr std::uint16_t other_burst_texture = 100;
constexpr float turn = 1024.0F;
constexpr float turned_per_second = 1536.0F;
constexpr float swirl_radius = 1024.0F;
constexpr float swirl_height = 6144.0F;
constexpr int most_rise_shares = 100;
constexpr float whole = 255.0F;

constexpr int ring_count = 3;
constexpr float seconds_between_rings = 0.075F;
constexpr float ring_seconds = 3.0F;
constexpr float ring_fading_seconds = 2.0F;
constexpr float first_ring_radius = 512.0F;
constexpr float first_ring_speed = 32768.0F;
// A ring loses this share of its speed a second.
constexpr float ring_slowing = 3.0F;
constexpr float lowest_ring = -512.0F;
constexpr float between_rings = 256.0F;
constexpr float ring_nearer_the_camera = 320.0F;

constexpr std::array<std::uint16_t, 6> rising_ring_textures{1, 2, 16, 17, 18, 19};
constexpr int rising_ring_count = 3;
constexpr float rising_ring_half_size = 768.0F;
constexpr float over_the_feet = 128.0F;
// The height between two rising rings. They start a second apart, and a ring rises this far in a second.
constexpr float between_rising_rings = 256.0F;
constexpr float rising_rings_turned_per_second = 64.0F;
constexpr float seconds_per_rising_ring_frame = 0.0625F;
constexpr float ring_appearing_seconds = 0.25F;
// The transparency, out of 255, that a ring gains each second it rises.
constexpr float ring_fading_per_second = 85.0F;

constexpr std::uint16_t bubble_texture = 136;
constexpr float bubble_opacity = 80.0F / whole;
constexpr int first_bubbles = 3;
constexpr int most_bubbles = 32;
constexpr float bubbles_per_second = 32.0F;
constexpr float bubble_speed = 1024.0F;
constexpr int bubble_spread = 128;
constexpr float bubbles_start_under = 128.0F;
constexpr float least_water_over_a_bubble = 1.0F;
constexpr std::uint32_t party_members = 8;

constexpr float beam_opacity = 145.0F / whole;
// A beam is split into quads about this many half widths long.
constexpr float beam_quad_lengths = 128.0F;
constexpr std::uint16_t beam_texture = 101;

constexpr Vec3 over_its_start{0.0F, 32.0F, 0.0F};
constexpr float lightning_growing_seconds = 0.3F;
constexpr float lightning_fading_seconds = 0.1F;
// The fraction of its full length that a bolt covers when it first appears.
constexpr float lightning_first_reach = 0.2F;
// The tangents of a bolt change at this interval. Each is offset on every axis by up to this fraction of
// the bolt's length.
constexpr float seconds_between_tangents = 0.19F;
constexpr float tangent_spread = 0.2F;
constexpr float end_tangent_length = 0.9F;
constexpr float shortest_texture_length = 1.61217F;
constexpr float texture_length_per_unit = 0.43953F;
constexpr float scrolling = 49.2921F;
constexpr float scrolling_exponent = 0.5169F;

constexpr float stream_frames_per_second = 18.0F;
// The point a stream is aimed at sways from side to side of its target.
constexpr float sway_reach = 512.0F;
constexpr float sway_speed = 1024.0F;
constexpr float grown_at_share_of_the_way = 0.75F;
constexpr float lifted_past_share_of_reach = 0.75F;
constexpr float slowing = 0.25F;
// A cloud starts at the effect, moves to its target and stays there once it is within this distance.
constexpr float cloud_speed = 2048.0F;
constexpr float cloud_arrives_within = 1024.0F;
constexpr int cloud_radius = 3072;
constexpr int cloud_thickness = 200;
constexpr float cloud_appearing_seconds = 1.5F;

constexpr Trail smoke_trail{109, Blend::Alpha, 48.0F, 0.5F, 6.0F, 64.0F, 0.02F, 1.0F};
constexpr Trail fire_trail{110, Blend::Alpha, 0.0F, 0.35F, 1.0F, 256.0F, 0.02F, 1.0F};
constexpr Trail spark_trail{95, Blend::Alpha, 0.0F, 0.1F, 1.0F, 256.0F, 0.015F, 0.35F};
constexpr std::array<std::uint8_t, 6> wide_sprite_frames{0, 1, 0, 2, 3, 2};

Sprite burst_of(std::uint16_t texture) {
    return {texture, 1536.0F, 1536.0F, Blend::Alpha, 1.0F / seconds_per_burst_frame, {}, true};
}

// Spawns two emitters at the effect, which then ends at once.
Look puff_of(std::uint16_t texture) {
    Look look;
    look.where_it_ends = {Follower{43, {texture}, 0.75F}, Follower{45, {texture}, 0.75F}};
    return look;
}

// A wide glow and a sprite that fade in behind the missile, and one emitter that follows it.
Look faint_missile_of(std::uint16_t glow, std::uint16_t sprite, std::uint16_t particles) {
    Look look;
    look.glow = {glow, 3072.0F, 3072.0F, 0.0F};
    look.sprite = {sprite, 768.0F, 768.0F, Blend::Additive, 1.0F / 0.333F};
    look.in_flight = {Follower{71, {particles}, 1.0F}, std::nullopt};
    look.fades_in_to = 32.0F;
    look.behind = 1024.0F;
    return look;
}

std::array<float, 3> out_of_whole(const std::array<float, 3>& colour) {
    return {colour[0] / whole, colour[1] / whole, colour[2] / whole};
}

// A coloured beam for 2.4 seconds, with two emitters at its end.
Look beam_of(float half_width, std::array<float, 3> colour, std::uint16_t particles, std::uint16_t other) {
    Look look;
    look.beam = {beam_texture, half_width, out_of_whole(colour)};
    look.in_flight = {Follower{80, {particles, particles, other}, 0.5F},
                      Follower{81, {particles, particles, particles}, 1.25F}};
    return look;
}

// Lightning for as long as a beam, with two larger emitters at its end once the bolt has reached it.
Look lightning_of(std::array<float, 3> start, std::array<float, 3> end, std::uint16_t particles) {
    Look look;
    look.lightning = {out_of_whole(start), out_of_whole(end)};
    look.in_flight = {Follower{80, {particles, particles, particles}, 2.0F},
                      Follower{81, {particles, particles, particles}, 3.0F}};
    look.in_flight_after = 0.35F;
    return look;
}

// A stream of small sprites that grow, fast and with a long reach.
Look spray_of(std::uint16_t texture, Blend blend, float speed, float seconds, float reach) {
    Look look;
    look.stream = Stream{.textures = {texture},
                         .blend = blend,
                         .interval = 0.025F,
                         .first_half_size = 128.0F,
                         .last_half_size = 640.0F,
                         .speed = speed,
                         .seconds = seconds,
                         .reach = reach,
                         .fading_seconds = 0.5F};
    return look;
}

// A spray of three textures, with a separate part size for each.
Look mixed_spray_of(std::array<std::uint16_t, 3> textures, std::array<float, 3> scales, float speed,
                    float reach) {
    Look look = spray_of(textures[0], Blend::Alpha, speed, 2.5F, reach);
    look.stream->textures = textures;
    look.stream->scales = scales;
    return look;
}

// Large, half transparent sprites with a short reach that sink near its end.
Look mist_of(std::uint16_t texture, float seconds, float reach) {
    Look look;
    look.stream = Stream{.textures = {texture},
                         .interval = 0.05F,
                         .first_half_size = 96.0F,
                         .last_half_size = 1024.0F,
                         .speed = 2048.0F,
                         .opacity = 128.0F,
                         .seconds = seconds,
                         .lift = -128.0F,
                         .reach = reach,
                         .fading_seconds = 1.5F};
    return look;
}

Look cloud_of(std::uint16_t texture) {
    Look look;
    look.stream = Stream{.textures = {texture},
                         .interval = 0.035F,
                         .first_half_size = 96.0F,
                         .last_half_size = 1024.0F,
                         .speed = 2048.0F,
                         .opacity = 80.0F,
                         .seconds = 20.0F,
                         .fading_seconds = 1.5F,
                         .cloud = true};
    return look;
}

std::size_t texture_place(std::uint8_t variant) {
    return variant < 2 ? 0U : variant - 1U;
}

// Two emitters on a hurt creature, which follow it.
Look blood_of(std::uint16_t texture) {
    Look look;
    look.in_flight = {Follower{11, {texture}, 1.0F}, Follower{47, {texture}, 1.0F}};
    look.aim = Aim::Nowhere;
    look.sprays_back = true;
    return look;
}

// One emitter whose particles circle it.
Look swarm_of(std::array<std::uint16_t, 3> textures) {
    Look look;
    look.in_flight = {Follower{82, {textures[0], textures[1], textures[2]}, 2.0F}, std::nullopt};
    look.aim = Aim::Nowhere;
    return look;
}

Look row_missile_of(std::uint16_t texture) {
    Look look;
    look.row = {texture, 64.0F, 28.0F};
    look.where_it_ends = {Follower{32, {texture}, 1.0F}, std::nullopt};
    return look;
}

// A range of consecutive kinds that use consecutive models, starting at `first_model`.
struct ModelRun {
    std::uint8_t first_kind = 0;
    std::uint8_t last_kind = 0;
    Model first_model;
};

constexpr float over_a_creatures_feet = 180.0F;
constexpr float radiance_nearer_the_camera = 320.0F;
constexpr std::array<ModelRun, 10> model_runs{{{1, 9, {1, 20.0F}},
                                              {10, 18, {1, 5.0F}},
                                              {30, 30, {22, 0.01953125F, -64.0F, 0.0F, false, true}},
                                              {37, 40, {25, 7.5F, 0.0F, 0.0F, true}},
                                              {44, 44, {16, 8.0F, over_a_creatures_feet}},
                                              {45, 45, {17, 8.0F}},
                                              {46, 49, {18, 8.0F, over_a_creatures_feet}},
                                              {60, 65, {10, 4.0F, 0.0F, radiance_nearer_the_camera}},
                                              {70, 78, {1, 4.0F}},
                                              {106, 106, {0, 10.0F}}}};

std::optional<Model> model_of(EffectKind kind) {
    for (const auto& run : model_runs) {
        if (kind.number >= run.first_kind && kind.number <= run.last_kind) {
            Model model = run.first_model;
            model.number = static_cast<std::uint16_t>(model.number + kind.number - run.first_kind);
            return model;
        }
    }
    return std::nullopt;
}

Look look_of(EffectKind kind) {
    Look look;
    look.model = model_of(kind);
    switch (kind.number) {
    case 106:
        look.trail = smoke_trail;
        look.in_flight = {Follower{35, {98}, 1.0F}, std::nullopt};
        look.where_it_ends = {Follower{32, {98}, 1.0F}, std::nullopt};
        look.tail = 256.0F;
        break;
    case 102:
        look.sprite = burst_of(burst_texture);
        break;
    case 103:
        look.sprite = burst_of(other_burst_texture);
        break;
    case 111:
        look.glow = {110, 336.0F, 336.0F, 255.0F};
        look.sprite = {110, 256.0F, 256.0F, Blend::Additive};
        look.trail = fire_trail;
        look.in_flight = {Follower{41, {108}, 1.0F}, Follower{42, {110}, 1.0F}};
        look.where_it_ends = {Follower{43, {108}, 1.0F}, Follower{45, {110}, 1.0F}};
        break;
    case 115:
        look.glow = {118, 440.0F, 440.0F, 180.0F};
        look.sprite = {115, 256.0F, 256.0F, Blend::Additive};
        look.in_flight = {Follower{51, {115, 116, 117}, 1.0F}, Follower{42, {115}, 0.85F}};
        look.where_it_ends = {Follower{52, {115, 115, 116}, 1.0F}, Follower{53, {115, 115, 116}, 1.0F}};
        break;
    case 126:
        look.glow = {126, 440.0F, 440.0F, 180.0F};
        look.sprite = {126, 256.0F, 256.0F, Blend::Additive};
        look.in_flight = {Follower{51, {126, 126, 126}, 1.0F}, Follower{42, {128}, 0.85F}};
        look.where_it_ends = {Follower{52, {126, 126, 126}, 1.0F}, Follower{53, {128, 128, 128}, 1.0F}};
        break;
    case 117:
        look.glow = {118, 440.0F, 220.0F, 255.0F};
        look.sprite = {108, 256.0F, 64.0F, Blend::Additive};
        look.in_flight = {Follower{54, {108, 119, 120}, 1.0F}, Follower{54, {108, 119, 120}, 1.0F}};
        look.aim = Aim::Round;
        look.where_it_ends = {Follower{53, {115, 115, 121}, 0.65F}, std::nullopt};
        break;
    case 133:
        look.in_flight = {Follower{54, {108}, 1.0F}, std::nullopt};
        look.aim = Aim::Round;
        break;
    case 32:
        return swarm_of({13, 14, 15});
    case 42:
        return swarm_of({20, 21, 22});
    case 34:
        look.in_flight = {Follower{86, {124, 109}, 1.0F}, Follower{25, {124, 109}, 5.0F}};
        look.aim = Aim::Ahead;
        break;
    case 107:
        return blood_of(102);
    case 108:
        return blood_of(130);
    case 112:
        return blood_of(113);
    case 43:
        look.bubbles = true;
        break;
    case 50:
    case 51:
    case 52:
    case 53:
    case 54:
    case 55:
        look.rising_rings = rising_ring_textures[kind.number - 50U];
        break;
    case 121:
        look.in_flight = {Follower{36, {95}, 1.0F}, Follower{37, {95}, 1.0F}};
        look.where_it_ends = {Follower{62, {95, 95, 95}, 2.0F}, Follower{63, {95, 95, 95}, 3.0F}};
        break;
    case 23:
        look.glow = {10, 420.0F, 420.0F, 255.0F};
        look.sprite = {9, 256.0F, 256.0F, Blend::Alpha};
        look.in_flight = {Follower{75, {11, 10}, 1.0F}, Follower{76, {10}, 1.0F}};
        look.where_it_ends = {Follower{77, {11, 10}, 1.0F}, Follower{78, {9, 10}, 1.0F}};
        break;
    case 36:
        look.sprite = {30, 160.0F, 160.0F, Blend::Additive};
        look.in_flight = {Follower{51, {30, 30, 30}, 1.0F}, Follower{42, {30}, 0.65F}};
        look.where_it_ends = {Follower{52, {30, 30, 30}, 0.65F}, Follower{53, {30, 30, 30}, 0.65F}};
        break;
    case 98:
        look.sprite = {95, 256.0F, 256.0F, Blend::Additive};
        look.trail = spark_trail;
        break;
    case 99:
        look.sprite = {96, 256.0F, 256.0F, Blend::Additive};
        break;
    case 100:
        look.sprite = {97, 256.0F, 256.0F, Blend::Additive};
        break;
    case 128:
        return faint_missile_of(114, 128, 131);
    case 129:
        return faint_missile_of(118, 134, 108);
    case 130:
        return faint_missile_of(106, 133, 120);
    case 131:
        return faint_missile_of(135, 127, 132);
    case 26:
    case 27:
    case 28:
    case 29:
        look.rings = static_cast<std::uint16_t>(kind.number - 22);
        break;
    case 88:
        return beam_of(64.0F, {0.0F, 255.0F, 0.0F}, 116, 132);
    case 89:
        return beam_of(64.0F, {128.0F, 0.0F, 255.0F}, 92, 131);
    case 105:
        return beam_of(52.0F, {255.0F, 224.0F, 0.0F}, 115, 108);
    case 104:
        look.beam = {0, 16.0F, {1.0F, 64.0F / whole, 0.0F}, Blend::Alpha};
        break;
    case 92:
        return lightning_of({32.0F, 0.0F, 160.0F}, {16.0F, 0.0F, 96.0F}, 126);
    case 93:
        return lightning_of({160.0F, 120.0F, 0.0F}, {96.0F, 80.0F, 0.0F}, 115);
    case 137:
        return lightning_of({0.0F, 24.0F, 160.0F}, {0.0F, 24.0F, 96.0F}, 95);
    case 22:
        return cloud_of(128);
    case 33:
        return cloud_of(127);
    case 24:
        return mist_of(124, 2.1F, 4096.0F);
    case 67:
        return mist_of(127, 1.2F, 2048.0F);
    case 134:
        look = mist_of(127, 1.75F, 5120.0F);
        look.stream->last_half_size = 1280.0F;
        look.stream->speed = 2560.0F;
        look.stream->fading_seconds = 1.25F;
        look.stream->slows = true;
        break;
    case 135:
        look.stream = Stream{.textures = {110},
                             .blend = Blend::Additive,
                             .interval = 0.05F,
                             .first_half_size = 128.0F,
                             .last_half_size = 1024.0F,
                             .speed = 3072.0F,
                             .seconds = 1.0F,
                             .lift = -1024.0F,
                             .reach = 3072.0F,
                             .fading_seconds = 0.35F,
                             .speed_once_landed = 3072.0F,
                             .slows = true,
                             .upwards = true};
        break;
    case 25:
        return spray_of(110, Blend::Additive, 4096.0F, 3.0F, 3072.0F);
    case 35:
        return spray_of(128, Blend::Alpha, 4096.0F, 3.0F, 3072.0F);
    case 69:
        return spray_of(110, Blend::Additive, 4096.0F, 2.5F, 8192.0F);
    case 90:
        return spray_of(109, Blend::Alpha, 12840.0F, 2.5F, 12288.0F);
    case 94:
        return spray_of(128, Blend::Alpha, 4096.0F, 3.0F, 7168.0F);
    case 124:
        return spray_of(110, Blend::Additive, 4096.0F, 2.0F, 5120.0F);
    case 136:
        return spray_of(110, Blend::Additive, 4096.0F, 3.0F, 8192.0F);
    case 31:
        look = mixed_spray_of({11, 8, 10}, {0.2F, 0.35F, 1.0F}, 8192.0F, 8192.0F);
        look.stream->second_stays = true;
        break;
    case 91:
        look = mixed_spray_of({24, 23, 124}, {0.2F, 0.35F, 1.0F}, 8192.0F, 6144.0F);
        look.stream->second_stays = true;
        break;
    case 41:
        look = mixed_spray_of({31, 31, 31}, {0.6F, 0.5F, 0.4F}, 6048.0F, 6144.0F);
        look.stream->interval = 0.015F;
        break;
    case 97:
        return row_missile_of(94);
    case 101:
        return row_missile_of(98);
    case 120:
        look.sprite = {125, 1024.0F, 512.0F, Blend::Alpha, 1.0F / 0.0625F, wide_sprite_frames, false, true};
        break;
    case 123:
        look.in_flight = {Follower{66, {128}, 2.5F}, std::nullopt};
        break;
    case 21:
    case 114:
        return puff_of(95);
    case 95:
        return puff_of(30);
    case 96:
        return puff_of(115);
    case 118:
        return puff_of(116);
    case 122:
        return puff_of(110);
    case 125:
        return puff_of(126);
    case 68:
        look.where_it_ends = {Follower{77, {11, 10}, 0.75F}, Follower{78, {9, 10}, 0.75F}};
        break;
    case 109:
        look.where_it_ends = {Follower{39, {108}, 1.0F}, Follower{44, {109}, 1.0F}};
        break;
    case 110:
        look.where_it_ends = {Follower{40, {107}, 1.0F}, std::nullopt};
        break;
    case 113:
        look.where_it_ends = {Follower{49, {109}, 2.5F}, std::nullopt};
        break;
    case 132:
        look.where_it_ends = {Follower{72, {137}, 2.5F}, std::nullopt};
        break;
    default:
        break;
    }
    return look;
}

Vec3 along_the_ground(float turned) {
    const float angle = turned * (2.0F * std::numbers::pi_v<float> / turn);
    return {std::sin(angle), 0.0F, std::cos(angle)};
}

} // namespace

EffectSystem::EffectSystem(const data::EffectTable& table, std::vector<std::uint16_t> frames_of_texture,
                           std::uint32_t seed)
    : frames_of_texture_(std::move(frames_of_texture)),
      lives_(std::max<unsigned>(frames_of(burst_texture), 1), frames_of(other_burst_texture)),
      emitters_(table.emitters, frames_of_texture_, seed),
      random_(seed + 1) {}

std::uint16_t EffectSystem::frames_of(std::uint16_t texture) const {
    return texture < frames_of_texture_.size() ? frames_of_texture_[texture] : std::uint16_t{0};
}

std::optional<std::uint32_t> EffectSystem::launch(EffectKind kind, const Vec3& from, const Vec3& to,
                                                  const Bound& bound) {
    return lives_.launch(kind, from, to, bound);
}

void EffectSystem::clear() {
    lives_.clear();
    emitters_.clear();
    shown_.clear();
    seconds_owed_ = 0.0F;
}

void EffectSystem::advance(float seconds, const Obstacle& obstacle, const Vec3& camera,
                           const Surroundings& around) {
    while (seconds > 0.0F) {
        const float slice = std::min(seconds, Emitters::step_seconds);
        seconds -= slice;
        live(slice, obstacle, camera, around);
    }
}

void EffectSystem::stop_followers(const Shown& shown) {
    for (const auto& follower : shown.followers) {
        if (follower) {
            emitters_.stop(*follower);
        }
    }
}

void EffectSystem::live(float seconds, const Obstacle& obstacle, const Vec3& camera, const Surroundings& around) {
    const auto texture_frames_by = [](double at) {
        return static_cast<std::uint64_t>(at * double{Emitters::texture_frames_per_second});
    };
    const auto texture_frames =
        static_cast<unsigned>(texture_frames_by(seconds_ + double{seconds}) - texture_frames_by(seconds_));
    seconds_ += double{seconds};

    lives_.advance(seconds, obstacle, camera, around);
    for (const auto& ending : lives_.endings()) {
        const auto shown =
            std::find_if(shown_.begin(), shown_.end(), [&](const Shown& s) { return s.id == ending.id; });
        if (shown != shown_.end()) {
            stop_followers(*shown);
            shown->stopped = true;
        }
        for (const auto& left : look_of(ending.kind).where_it_ends) {
            if (left) {
                emitters_.make(left->kind, ending.at, {std::nullopt, left->textures, left->scale});
            }
        }
    }
    const auto& alive = lives_.alive();
    std::erase_if(shown_, [&](const Shown& shown) {
        const bool gone =
            std::none_of(alive.begin(), alive.end(), [&](const Effect& e) { return e.id == shown.id; });
        if (gone) {
            stop_followers(shown);
        }
        return gone;
    });
    for (const auto& effect : alive) {
        auto shown = std::find_if(shown_.begin(), shown_.end(), [&](const Shown& s) { return s.id == effect.id; });
        if (shown == shown_.end()) {
            Shown first;
            first.id = effect.id;
            first.kind = effect.kind;
            first.last_position = effect.position;
            const Look look = look_of(effect.kind);
            first.turned = look.aim == Aim::Round ? static_cast<float>(random_.below(1024)) : 0.0F;
            if (look.lightning) {
                first.seconds_turning = static_cast<float>(random_.below(1024)) / 1024.0F * seconds_between_tangents;
            }
            shown_.push_back(std::move(first));
            shown = shown_.end() - 1;
        }
        flow(*shown, effect, seconds, obstacle);
        follow(*shown, effect, seconds, texture_frames, around);
    }
    const auto emits = [&](const std::optional<Emitters::Id>& follower) {
        return follower && std::ranges::any_of(emitters_.alive(), [&](const Emitter& e) { return e.id == *follower; });
    };
    for (const auto& shown : shown_) {
        const Look look = look_of(shown.kind);
        const bool stream_over = look.stream && shown.parts.empty() && shown.seconds >= look.stream->seconds;
        const bool bubbles_over = look.bubbles && shown.bubbles.empty() && shown.bubbles_sent >= most_bubbles;
        const bool spray_over = look.sprays_back && std::ranges::none_of(shown.followers, emits);
        if (stream_over || bubbles_over || spray_over) {
            lives_.end(shown.id);
        }
    }

    seconds_owed_ += seconds;
    while (seconds_owed_ >= Emitters::step_seconds) {
        seconds_owed_ -= Emitters::step_seconds;
        emitters_.step(obstacle);
    }
}

void EffectSystem::flow(Shown& shown, const Effect& effect, float seconds, const Obstacle& obstacle) {
    const Look look = look_of(effect.kind);
    if (!look.stream) {
        return;
    }
    const Stream& stream = *look.stream;
    const float before = shown.seconds;
    const float after = shown.seconds + seconds;
    const auto frames_by = [](float at) { return static_cast<int>(at * stream_frames_per_second); };
    const auto parts_by = [&](float at) { return static_cast<int>(at / stream.interval); };
    const auto offset = [&](int range) { return static_cast<float>(random_.below(range) - range / 2); };
    const bool mixed = stream.textures[1] != 0;
    const Vec3 aim = effect.end - effect.position;
    const float away = length(aim);

    if (const int due = parts_by(after) - parts_by(before); due > 0 && before < stream.seconds) {
        // The game advances the cloud and the sway only in frames that emit a part. At 60 frames a second,
        // `moving` scales the time by the fraction of frames that do.
        const float moving = before * std::min(Emitters::step_seconds / stream.interval, 1.0F);
        Vec3 origin = effect.position;
        Vec3 heading{0.0F, 1.0F, 0.0F};
        float grown_at = 0.0F;
        if (stream.cloud) {
            const float gone = cloud_speed * moving;
            origin = away - gone < cloud_arrives_within ? effect.end : effect.position + aim * (gone / away);
        } else if (away > 0.0F) {
            const Vec3 ahead = aim * (1.0F / away);
            const Vec3 across =
                std::abs(ahead.y) < 0.96875F ? Vec3{ahead.z, 0.0F, -ahead.x} : Vec3{1.0F, 0.0F, 0.0F};
            const float swayed_by = std::fmod(sway_speed * moving + sway_reach, 4.0F * sway_reach);
            const float sway = sway_reach - std::abs(swayed_by - 2.0F * sway_reach);
            const Vec3 swayed = aim + across * sway;
            grown_at = length(swayed) * grown_at_share_of_the_way;
            if (!stream.upwards) {
                heading = swayed * (1.0F / length(swayed));
            }
        }
        for (int sent = 0; sent < due && (stream.cloud || away > 0.0F); ++sent) {
            StreamPart part;
            part.direction = heading;
            part.speed = stream.speed;
            part.grown_at = grown_at;
            // Parts emitted in the same time slice are spaced by the distance that one flies between two of
            // them.
            part.position = origin + heading * (static_cast<float>(sent) * stream.interval * stream.speed);
            if (stream.cloud) {
                const Vec3 out = along_the_ground(static_cast<float>(random_.below(1024)));
                part.position = part.position + out * static_cast<float>(random_.below(cloud_radius));
                part.position.y += static_cast<float>(cloud_thickness - random_.below(cloud_thickness));
            } else {
                const int jitter = mixed ? 320 : 128;
                part.position = part.position + Vec3{offset(jitter), offset(jitter), offset(jitter)};
            }
            part.variant = static_cast<std::uint8_t>(mixed ? random_.below(4) : 0);
            part.frame =
                static_cast<std::uint16_t>(random_.below(frames_of(stream.textures[texture_place(part.variant)])));
            shown.parts.push_back(part);
        }
    }

    const int frames_gone_by = frames_by(after) - frames_by(before);
    for (auto& part : shown.parts) {
        const auto frames = frames_of(stream.textures[texture_place(part.variant)]);
        if (frames != 0 && !stream.cloud && !(stream.second_stays && part.variant == 2)) {
            part.frame = static_cast<std::uint16_t>((part.frame + frames_gone_by) % frames);
        }
        if (part.fading) {
            part.seconds_fading += seconds;
            part.position = part.position + part.direction * (seconds * stream.speed_once_landed);
            continue;
        }
        if (stream.cloud) {
            part.flown += seconds;
            part.fading = part.flown >= cloud_appearing_seconds;
            continue;
        }
        const Vec3 from = part.position;
        const float step = seconds * part.speed;
        if (stream.slows) {
            part.speed -= step * slowing;
        }
        part.position = from + part.direction * step;
        if (stream.lift != 0.0F && part.flown > stream.reach * lifted_past_share_of_reach) {
            part.position.y += seconds * stream.lift;
        }
        part.flown += seconds * stream.speed;
        const auto stopped_at = obstacle ? obstacle(from, part.position) : std::nullopt;
        if (stopped_at || part.flown > stream.reach) {
            part.position = stopped_at.value_or(part.position);
            // It drifts back the way it came, scattered sideways and upwards.
            const Vec3 scattered =
                part.direction * -1.0F + Vec3{offset(1024), static_cast<float>(random_.below(512)), offset(1024)};
            const float size = length(scattered);
            part.direction = size > 0.0F ? scattered * (1.0F / size) : Vec3{0.0F, 1.0F, 0.0F};
            part.fading = true;
        }
    }
    std::erase_if(shown.parts, [&](const StreamPart& part) {
        return part.fading && part.seconds_fading >= stream.fading_seconds;
    });
}

// 1.5C `0051ede0` emits the bubbles and `0051eaa0` creates one.
void EffectSystem::bubble(Shown& shown, const Effect& effect, float seconds, const Surroundings& around) {
    for (auto& bubble : shown.bubbles) {
        bubble.position.y += bubble_speed * seconds;
        bubble.under -= bubble_speed * seconds;
    }
    std::erase_if(shown.bubbles, [](const Bubble& bubble) { return !(bubble.under > 0.0F); });
    // `shown.seconds` does not include this time slice yet.
    const int due = std::min(first_bubbles + static_cast<int>(bubbles_per_second * shown.seconds), most_bubbles);
    if (shown.bubbles_sent >= due) {
        return;
    }
    Vec3 origin = effect.position;
    const auto& from = effect.bound.source;
    if (const auto body = from && around.body_of ? around.body_of(*from) : std::nullopt) {
        const auto helm = *from < party_members && around.socket_of ? around.socket_of(*from, helm_socket)
                                                                    : std::nullopt;
        origin = helm ? position_of(*helm) : body->position + Vec3{0.0F, body->height, 0.0F};
    }
    origin.y -= bubbles_start_under;
    const auto spread = [&] { return static_cast<float>(random_.below(bubble_spread) - bubble_spread / 2); };
    for (; shown.bubbles_sent < due; ++shown.bubbles_sent) {
        Bubble bubble;
        bubble.position = origin + Vec3{spread(), spread(), spread()};
        bubble.half_size = 24.0F + std::trunc(static_cast<float>(random_.below(100) - 50) * 0.2F);
        const auto surface = around.water_over ? around.water_over(bubble.position) : std::nullopt;
        bubble.under = surface.value_or(bubble.position.y) - bubble.position.y;
        if (bubble.under > least_water_over_a_bubble) {
            shown.bubbles.push_back(bubble);
        }
    }
}

// For the emitter that sprays back, the game overwrites values in the emitter kind before it creates the
// emitter (1.5C `00523640`).
EmitterSetup EffectSystem::setup_of(std::size_t follower, const Effect& effect, const std::optional<Vec3>& aimed) {
    const Look look = look_of(effect.kind);
    const Follower& made = *look.in_flight[follower];
    EmitterSetup setup{aimed, made.textures, made.scale};
    if (look.sprays_back && follower == 0) {
        setup.speed = 768 + random_.below(768);
        setup.seconds = 0.2F + static_cast<float>(random_.below(30)) * 0.01F;
    }
    return setup;
}

void EffectSystem::follow(Shown& shown, const Effect& effect, float seconds, unsigned texture_frames,
                          const Surroundings& around) {
    const Look look = look_of(effect.kind);
    const Life life = lives_.life_of(effect.kind);
    if (look.bubbles) {
        bubble(shown, effect, seconds, around);
    }
    shown.position = effect.position;
    shown.direction = effect.direction;
    shown.end = effect.end;
    shown.heading = effect.heading;
    shown.seconds_turned = shown.held == (life.held && !effect.ending) ? shown.seconds_turned + seconds : seconds;
    shown.held = life.held && !effect.ending;
    shown.seconds_left = effect.seconds_left;
    if (look.model && (look.model->on_a_socket || look.model->grips) && effect.bound.target) {
        const auto creature = *effect.bound.target;
        const auto body = around.body_of ? around.body_of(creature) : std::nullopt;
        shown.radius = body ? body->radius : shown.radius;
        shown.socket = look.model->on_a_socket && effect.bound.socket && around.socket_of
                           ? around.socket_of(creature, *effect.bound.socket)
                           : std::nullopt;
    }
    shown.stopped = shown.stopped || effect.stopped;
    shown.seconds += seconds;
    shown.turned = std::fmod(shown.turned + turned_per_second * seconds, turn);

    if (look.sprite) {
        const Sprite& sprite = *look.sprite;
        if (const auto frames = frames_of(sprite.texture); frames != 0) {
            if (sprite.once) {
                const float shown_for = life.seconds.value_or(0.0F) - effect.seconds_left;
                shown.sprite_frame = static_cast<std::uint16_t>(
                    std::min(static_cast<int>(shown_for / seconds_per_burst_frame), frames - 1));
            } else if (!shown.stopped) {
                const auto step = static_cast<std::size_t>(shown.seconds * sprite.frames_per_second);
                shown.sprite_frame = static_cast<std::uint16_t>(
                    sprite.sequence.empty() ? step % frames
                                            : std::min<std::size_t>(sprite.sequence[step % sprite.sequence.size()],
                                                                    frames - 1U));
            }
        }
        if (sprite.fades) {
            shown.sprite_opacity =
                std::max(std::trunc(effect.brightness(lives_.burst_frames()) * whole), 1.0F) / whole;
        }
    }
    if (look.model) {
        shown.model_opacity = effect.brightness(lives_.burst_frames());
    }
    if (look.glow) {
        shown.glow_frame = static_cast<std::uint16_t>(random_.below(frames_of(look.glow->texture)));
    }
    if (look.row) {
        for (auto& frame : shown.row_frames) {
            frame = static_cast<std::uint16_t>(random_.below(frames_of(look.row->texture)));
        }
    }

    if (look.lightning) {
        shown.seconds_turning += seconds;
        if (shown.seconds_turning >= seconds_between_tangents) {
            shown.seconds_turning -= seconds_between_tangents;
            const Vec3 way = effect.end - (effect.position + over_its_start);
            const float farthest = length(way) * tangent_spread;
            const auto spread = [&] { return static_cast<float>(random_.below(2049) - 1024) / 1024.0F * farthest; };
            shown.start_tangents = {shown.start_tangents[1], way + Vec3{spread(), spread(), spread()}};
            shown.end_tangent = way * end_tangent_length + Vec3{spread(), spread(), spread()};
        }
    }

    const Vec3 tail = effect.position - effect.direction * look.tail;
    if (!shown.stopped && shown.seconds >= look.in_flight_after) {
        const Vec3 round = along_the_ground(shown.turned);
        for (std::size_t i = 0; i < look.in_flight.size(); ++i) {
            const auto& follower = look.in_flight[i];
            if (!follower) {
                continue;
            }
            Vec3 at = tail;
            std::optional<Vec3> aimed;
            if (effect.kind == LitKind::Swirl) {
                at = {at.x + round.x * swirl_radius, at.y + (i == 1 ? swirl_height : 0.0F),
                      at.z + round.z * swirl_radius};
            } else if (look.aim == Aim::Round) {
                aimed = i == 1 ? Vec3{-round.x, 0.0F, -round.z} : round;
            } else if (look.aim == Aim::Ahead) {
                aimed = effect.direction;
            } else if (look.aim == Aim::Behind && (life.speed > 0.0F || life.beam)) {
                aimed = Vec3{-effect.direction.x, -effect.direction.y, -effect.direction.z};
            }
            if (life.beam) {
                at = effect.end;
            }
            if (!shown.followers[i]) {
                shown.followers[i] = emitters_.make(follower->kind, at, setup_of(i, effect, aimed));
                if (look.sprays_back && i == 0 && shown.followers[i]) {
                    const Vec3 back = effect.direction * -1.0F;
                    const auto part = [&](int range) { return static_cast<float>(random_.below(range)) * 0.01F; };
                    emitters_.aim(*shown.followers[i],
                                  {back.x + part(200) - 1.0F, back.y * 0.1F + part(25) - 0.125F,
                                   back.z + part(200) - 1.0F});
                }
            }
            if (shown.followers[i]) {
                emitters_.move(*shown.followers[i], at);
                if (aimed) {
                    emitters_.aim(*shown.followers[i], *aimed);
                }
            }
        }
    }

    if (look.trail) {
        const Trail& trail = *look.trail;
        const auto frames = frames_of(trail.texture);
        for (auto& puff : shown.trail) {
            puff.position.y += puff.rise * seconds;
            puff.seconds_left -= seconds;
            if (frames != 0) {
                puff.frame = static_cast<std::uint16_t>((puff.frame + texture_frames) % frames);
            }
        }
        std::erase_if(shown.trail, [](const TrailPuff& puff) { return !(puff.seconds_left > 0.0F); });
        shown.seconds_since_a_puff += seconds;
        const auto due = static_cast<int>(std::floor(shown.seconds_since_a_puff / trail.interval));
        shown.seconds_since_a_puff -= static_cast<float>(due) * trail.interval;
        for (int n = 0; n < due; ++n) {
            const float back = static_cast<float>(n) / static_cast<float>(due);
            TrailPuff puff;
            puff.position = {std::lerp(tail.x, shown.last_position.x, back),
                             std::lerp(tail.y, shown.last_position.y, back),
                             std::lerp(tail.z, shown.last_position.z, back)};
            puff.rise = static_cast<float>(random_.below(most_rise_shares)) * trail.rise * 0.01F;
            puff.growth = (static_cast<float>(random_.below(20)) * 0.025F + 0.5F) * trail.growth;
            puff.seconds_left = trail.seconds;
            puff.frame = static_cast<std::uint16_t>(random_.below(frames));
            shown.trail.push_back(puff);
        }
    }
    shown.last_position = tail;
}

void EffectSystem::models(std::vector<EffectModel>& to, const Vec3& camera) const {
    constexpr float per_radian = turn / (2.0F * std::numbers::pi_v<float>);
    for (const auto& shown : shown_) {
        const auto model = look_of(shown.kind).model;
        if (!model) {
            continue;
        }
        const Vec3 at = shown.position + Vec3{0.0F, model->height_above, 0.0F};
        const Vec3& ahead = shown.direction;
        const float elevation = std::atan2(ahead.y, std::hypot(ahead.x, ahead.z)) * per_radian;
        to.push_back({.number = model->number,
                      .position = moved_towards(camera, at, model->nearer_the_camera),
                      .angles = {-elevation, std::atan2(ahead.x, ahead.z) * per_radian + shown.heading, 0.0F},
                      .scale = model->grips ? model->scale * shown.radius : model->scale,
                      .opacity = shown.model_opacity,
                      .transform = shown.socket,
                      .effect = shown.id,
                      .turned = model->grips ? std::optional(EffectModel::Turned{shown.held, shown.seconds_turned})
                                             : std::nullopt});
    }
}

void EffectSystem::lightning(std::vector<Lightning>& to) const {
    for (const auto& shown : shown_) {
        const auto colours = look_of(shown.kind).lightning;
        if (!colours || frames_of(lightning_texture) == 0) {
            continue;
        }
        const Vec3 start = shown.position + over_its_start;
        const float grown = std::min(shown.seconds / lightning_growing_seconds, 1.0F);
        const Vec3 way = (shown.end - start) * std::lerp(lightning_first_reach, 1.0F, grown * grown);
        // The start tangent only begins to change once the bolt is fully grown.
        const float turned_to = grown < 1.0F ? 0.0F : shown.seconds_turning / seconds_between_tangents;
        const auto& [tangent, next_tangent] = shown.start_tangents;
        const float texture_length = shortest_texture_length + length(way) * texture_length_per_unit;
        const float left = lives_.life_of(shown.kind).seconds.value_or(0.0F) - shown.seconds;
        to.push_back({.start = start,
                      .end = start + way,
                      .start_tangent = tangent + (next_tangent - tangent) * turned_to,
                      .end_tangent = shown.end_tangent,
                      .texture_length = texture_length,
                      .texture_start =
                          -scrolling * std::pow(length(way), scrolling_exponent) / texture_length * shown.seconds,
                      .opacity = std::clamp(left / lightning_fading_seconds, 0.0F, 1.0F),
                      .colour = colours->start,
                      .end_colour = colours->end});
    }
}

void EffectSystem::billboards(std::vector<Billboard>& to, const Vec3& camera, const LightingAt& lighting_at,
                              const InView& in_view) const {
    for (const auto& shown : shown_) {
        const Look look = look_of(shown.kind);
        const Vec3 at = shown.position - shown.direction * look.behind;
        float glow_alpha = look.glow ? look.glow->alpha : 0.0F;
        float sprite_alpha = whole * shown.sprite_opacity;
        if (look.fades_in_to > 0.0F) {
            glow_alpha = std::trunc(std::min(shown.seconds, 1.0F) * look.fades_in_to);
            sprite_alpha = glow_alpha * 2.0F;
        }
        // The game draws neither the glow nor the sprite until the glow's opacity reaches 1 out of 255.
        const bool faded_in = !(look.fades_in_to > 0.0F) || glow_alpha >= 1.0F;
        if (look.glow && faded_in && frames_of(look.glow->texture) != 0) {
            to.push_back({at, look.glow->half_width, look.glow->half_height, look.glow->texture, shown.glow_frame,
                          glow_alpha / whole, Blend::Alpha, false});
        }
        if (look.sprite && faded_in && frames_of(look.sprite->texture) != 0) {
            to.push_back({at, look.sprite->half_width, look.sprite->half_height, look.sprite->texture,
                          shown.sprite_frame, sprite_alpha / whole, look.sprite->blend, false});
        }
        if (look.row && frames_of(look.row->texture) != 0) {
            for (std::size_t place = 0; place < shown.row_frames.size(); ++place) {
                const float back = static_cast<float>(place) * look.row->spacing;
                to.push_back({shown.position - shown.direction * back, look.row->half_size, look.row->half_size,
                              look.row->texture, shown.row_frames[place], 1.0F, Blend::Additive, false});
            }
        }
        for (int ring = 0; look.rings != 0 && frames_of(look.rings) != 0 && ring < ring_count; ++ring) {
            const float age = shown.seconds - seconds_between_rings * static_cast<float>(ring);
            if (age < 0.0F || age > ring_seconds) {
                continue;
            }
            // The closed form of the game's per-frame steps: the speed decays exponentially.
            const float radius =
                first_ring_radius + first_ring_speed / ring_slowing * (1.0F - std::exp(-ring_slowing * age));
            const float fading = std::max(age - (ring_seconds - ring_fading_seconds), 0.0F);
            const float alpha = whole - std::trunc(fading * whole / ring_fading_seconds);
            const float height = lowest_ring + between_rings * static_cast<float>(ring);
            const Vec3 centre{shown.position.x, shown.position.y + height, shown.position.z};
            const Vec3 up = along_the_ground(static_cast<float>(ring) * turn / static_cast<float>(ring_count));
            to.push_back({moved_towards(camera, centre, ring_nearer_the_camera), radius, radius, look.rings, 0,
                          alpha / whole, Blend::Alpha, false, {1.0F, 1.0F, 1.0F}, {up.z, 0.0F, -up.x}, up});
        }
        // 1.5C `00521470` moves the rising rings and `00521800` draws them.
        const auto ring_frames = look.rising_rings != 0 ? frames_of(look.rising_rings) : std::uint16_t{0};
        const int rings_risen = static_cast<int>(shown.seconds);
        for (int ring = 0; ring_frames != 0 && ring <= std::min(rings_risen, rising_ring_count - 1); ++ring) {
            const float since_the_newest = shown.seconds - static_cast<float>(rings_risen);
            const float risen_for = static_cast<float>(ring) + since_the_newest;
            float transparency = ring_fading_per_second * risen_for;
            if (ring == 0) {
                transparency = since_the_newest < ring_appearing_seconds
                                   ? whole - whole / ring_appearing_seconds * since_the_newest
                                   : 106.25F * since_the_newest - 21.25F;
            }
            if (!shown.held) {
                transparency += whole - shown.seconds_left * 127.5F;
            }
            const float alpha = std::trunc(std::clamp(whole - transparency, 0.0F, whole));
            if (alpha < 1.0F) {
                continue;
            }
            const Vec3 centre{shown.position.x, shown.position.y + over_the_feet + between_rising_rings * risen_for,
                              shown.position.z};
            const Vec3 up = along_the_ground(rising_rings_turned_per_second * shown.seconds);
            const auto frame = static_cast<int>(shown.seconds / seconds_per_rising_ring_frame) + ring;
            to.push_back({centre, rising_ring_half_size, rising_ring_half_size, look.rising_rings,
                          static_cast<std::uint16_t>(frame % ring_frames), alpha / whole, Blend::Alpha, false,
                          {1.0F, 1.0F, 1.0F}, {up.z, 0.0F, -up.x}, up});
        }
        for (const auto& bubble : shown.bubbles) {
            if (frames_of(bubble_texture) != 0) {
                to.push_back({bubble.position, bubble.half_size, bubble.half_size, bubble_texture, 0, bubble_opacity,
                              Blend::Alpha, false});
            }
        }
        if (look.beam && (look.beam->texture == 0 || frames_of(look.beam->texture) != 0)) {
            const Beam& beam = *look.beam;
            const float reach = length(shown.end - shown.position);
            const Vec3 to_camera = camera - shown.position;
            const Vec3 beside = to_camera - shown.direction * dot(to_camera, shown.direction);
            // The game does not draw a beam that the camera looks straight along.
            if (reach > 0.0F && length(beside) > 0.0F) {
                const Vec3 across = cross(beside * (1.0F / length(beside)), shown.direction);
                const int quads = std::max(static_cast<int>(reach / (beam.half_width * beam_quad_lengths)), 1);
                const float half_length = reach / static_cast<float>(quads) * 0.5F;
                for (int quad = 0; quad < quads; ++quad) {
                    const float along = half_length * static_cast<float>(2 * quad + 1);
                    const Vec3 centre = shown.position + shown.direction * along;
                    to.push_back({centre, beam.half_width, half_length, beam.texture, 0, beam_opacity, beam.blend,
                                  false, beam.colour, across, shown.direction * -1.0F});
                }
            }
        }
        if (look.trail && frames_of(look.trail->texture) != 0) {
            const Trail& trail = *look.trail;
            for (const auto& puff : shown.trail) {
                const float left = puff.seconds_left / trail.seconds;
                const float alpha = std::trunc(std::trunc(left * whole) * trail.opacity);
                const float half_size = std::floor(trail.half_size * (puff.growth - (puff.growth - 1.0F) * left));
                to.push_back({puff.position, half_size, half_size, trail.texture, puff.frame, alpha / whole,
                              trail.blend, false});
            }
        }
    }
    // The game draws streams after all other parts of the effects.
    for (const auto& shown : shown_) {
        const Look look = look_of(shown.kind);
        if (!look.stream) {
            continue;
        }
        const Stream& stream = *look.stream;
        const auto first = static_cast<std::ptrdiff_t>(to.size());
        for (const auto& part : shown.parts) {
            const std::size_t place = texture_place(part.variant);
            const auto frames = frames_of(stream.textures[place]);
            float half_size = stream.last_half_size;
            float alpha = stream.opacity;
            if (part.fading) {
                const float faded = std::clamp(part.seconds_fading / stream.fading_seconds, 0.0F, 1.0F);
                alpha = std::trunc(stream.opacity - stream.opacity * faded);
                half_size -= (stream.cloud ? half_size - stream.first_half_size : half_size * 0.5F) * faded;
            } else {
                const float whole_at = stream.cloud ? cloud_appearing_seconds : part.grown_at;
                const float grown = whole_at > 0.0F ? std::min(part.flown / whole_at, 1.0F) : 1.0F;
                half_size = std::lerp(stream.first_half_size, stream.last_half_size, grown);
                alpha = stream.cloud ? std::trunc(stream.opacity * grown) : stream.opacity;
            }
            if (frames == 0 || alpha < 1.0F) {
                continue;
            }
            const auto frame = static_cast<std::uint16_t>(part.variant == 1 ? frames - 1 - part.frame : part.frame);
            to.push_back({part.position, half_size * stream.scales[place], half_size * stream.scales[place],
                          stream.textures[place], frame, alpha / whole, stream.blend, false});
        }
        if (stream.blend == Blend::Alpha) {
            const auto apart = [&](const Billboard& billboard) {
                const Vec3 away = billboard.centre - camera;
                return dot(away, away);
            };
            std::stable_sort(to.begin() + first, to.end(),
                             [&](const Billboard& a, const Billboard& b) { return apart(a) > apart(b); });
        }
    }
    emitters_.billboards(to, camera, seconds_owed_, lighting_at, in_view);
}

} // namespace odl::effects
