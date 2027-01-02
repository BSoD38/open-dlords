#pragma once

#include "engine/data/segment_table.h"
#include "engine/formats/image.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// docs/systems/sky-drawing.md
namespace odl::sky {

struct Rules {
    // True: the red sky area applies in every segment, so on levels too. False: it applies only in the overworld's
    // first segment (1.5C `0051a950`, `00401590` and `0051ac40`; Steam `0053f310`, `00401ee0` and `0053e960`).
    bool red_sky_in_every_segment;
};

inline constexpr Rules collectors_rules{true};
inline constexpr Rules steam_rules{false};

inline constexpr std::size_t red_sky_segment = 0;

// Under the red sky the game draws no moon or stars and lights the clouds red.
bool under_red_sky(const Rules& rules, std::size_t segment, double x, double z);
bool has_red_sky_clouds(std::size_t segment, double x, double z);

// Whether level `level` of a segment, counted from 1, has a sky (1.5C `0043a630` and `00442b90`).
bool over_level(const data::SegmentTable& segments, std::size_t segment, std::size_t level);

// The game's random number generator (1.5C `009f9c70`).
class Random {
public:
    // A seed of 0 gives 0 forever.
    explicit Random(std::uint32_t seed) : state_(seed) {}

    // `limit` is at most 65536.
    std::uint32_t below(std::uint32_t limit) {
        state_ *= 0x01DF5E0D;
        return ((state_ >> 16) * limit) >> 16;
    }

private:
    std::uint32_t state_;
};

struct Star {
    // Unit vector from the camera.
    formats::Vec3 direction;
    // 0 to 255.
    std::uint8_t brightness = 0;

    bool operator==(const Star&) const = default;
};

inline constexpr std::size_t star_count = 1024;

// 1.5C `0052d0f0`
std::vector<Star> stars(Random& random);

// 0 or more. No star is drawn at 0 (1.5C `00439460`).
float star_intensity(float daylight);

// 1.5C `0052d180`
inline constexpr float star_twinkles_per_second = 20.0F;
inline constexpr std::uint32_t star_twinkle_chances = 8;
// The change to a star's brightness for twinkle chance `chance`, counted from 0.
int star_twinkle(std::uint32_t chance);

// The components are 0 to 255, as in `fog`.
std::array<std::uint8_t, 3> star_colour(std::uint8_t brightness, int twinkle, const std::array<std::uint8_t, 3>& fog,
                                        float intensity);

std::uint32_t scrambled(std::uint32_t value);
// The twinkle chance of a star at clock time `clock`. The clock counts 256 per interval between two twinkles.
// sky_stars.vert computes the chance the same way.
std::uint32_t star_chance(std::uint32_t star, std::uint32_t clock);

// Unit vector from the camera to the moon at `hour`, 0 to 24 (1.5C `0052d360`).
formats::Vec3 moon_direction(float hour);

inline constexpr float moon_distance = 16384.0F;
// World units per texel of the moon's texture.
inline constexpr float moon_units_per_pixel = 12.0F;
// The index of the image of the moon's file that the game shows.
inline constexpr std::size_t moon_phase = 4;

// An image without pixels draws nothing.
struct Textures {
    formats::Image moon;
    // The large and the small cloud texture.
    std::array<formats::Image, 2> clouds;
    std::array<formats::Image, 2> red_sky_clouds;
};

// The texture coordinates (u across, v down) of the four corners of the moon's quad and of a cloud's.
inline constexpr std::array<std::array<float, 2>, 4> quad_texture_coordinates{
    {{1.0F, 0.0F}, {0.0F, 0.0F}, {0.0F, 1.0F}, {1.0F, 1.0F}}};

// The corners are camera-relative. `right` and `up` are the camera's unit vectors (1.5C `0051a950`).
std::array<formats::Vec3, 4> moon_corners(const formats::Vec3& direction, const formats::Vec3& right,
                                          const formats::Vec3& up, std::uint32_t texture_width,
                                          std::uint32_t texture_height);

// In pixels.
struct CloudTexture {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

struct Cloud {
    // The corner with the smallest x and z, camera-relative, in world units.
    float x = 0;
    float y = 0;
    float z = 0;
    float width = 0;
    float depth = 0;
    // 0 for the large texture, 1 for the small one.
    std::size_t texture = 0;

    bool operator==(const Cloud&) const = default;
};

struct CloudQuad {
    // Camera-relative.
    std::array<formats::Vec3, 4> corners;
    std::size_t texture = 0;
    // 0 to 255.
    std::uint8_t opacity = 0;

    bool operator==(const CloudQuad&) const = default;
};

// 1.5C `0051ae00`, `0051b080`, `0051af60` and `0051ad70`
class Clouds {
public:
    static constexpr std::size_t count = 24;
    // World units per second, towards +z.
    static constexpr float drift = 16.0F;
    // How far from the camera a cloud spawns and despawns, along x and along z.
    static constexpr float field = 3072.0F;
    // Out of 255.
    static constexpr std::uint8_t full_opacity = 48;
    // The longest time step the game takes, in seconds.
    static constexpr float max_time_step = 0.1F;

    // `textures` are the large and the small one.
    Clouds(Random random, const std::array<CloudTexture, 2>& textures);

    // In steps of at most `max_time_step`, so that clouds that have despawned do not respawn
    // together.
    void advance(float seconds);

    std::span<const Cloud> all() const { return clouds_; }
    // The clouds with non-zero opacity, in the game's draw order.
    std::vector<CloudQuad> quads() const;

private:
    void step(float seconds);
    void respawn(Cloud& cloud);
    void size(Cloud& cloud) const;
    void sort();

    Random random_;
    std::array<CloudTexture, 2> textures_;
    std::vector<Cloud> clouds_;
    std::vector<std::size_t> order_;
};

} // namespace odl::sky
