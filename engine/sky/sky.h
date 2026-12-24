#pragma once

#include "engine/data/segment_table.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// docs/systems/sky-drawing.md
namespace odl::sky {

struct Rules {
    // Whether a place under the red sky counts as such in every segment, so on a level too, or
    // in the overworld's first segment alone (1.5C `0051a950`, `00401590` and `0051ac40`; Steam
    // `0053f310`, `00401ee0` and `0053e960`).
    bool red_sky_in_every_segment;
};

inline constexpr Rules collectors_rules{true};
inline constexpr Rules steam_rules{false};

inline constexpr std::size_t red_sky_segment = 0;

// Where the game draws neither moon nor stars and lights the clouds red.
bool under_red_sky(const Rules& rules, std::size_t segment, double x, double z);
bool clouds_of_the_red_sky(std::size_t segment, double x, double z);

// Whether a level of a segment, counted from 1, has a sky (1.5C `0043a630` and `00442b90`).
bool over_level(const data::SegmentTable& segments, std::size_t segment, std::size_t level);

// The game's random numbers (1.5C `009f9c70`).
class Random {
public:
    // A seed of 0 gives 0 for ever.
    explicit Random(std::uint32_t seed) : state_(seed) {}

    // `limit` is 65536 at the most.
    std::uint32_t below(std::uint32_t limit) {
        state_ *= 0x01DF5E0D;
        return ((state_ >> 16) * limit) >> 16;
    }

private:
    std::uint32_t state_;
};

struct Star {
    // From the eye, one unit long.
    formats::Vec3 direction;
    // Of 255.
    std::uint8_t brightness = 0;

    bool operator==(const Star&) const = default;
};

inline constexpr std::size_t star_count = 1024;

// 1.5C `0052d0f0`
std::vector<Star> stars(Random& random);

// From 0, at which no star is drawn (1.5C `00439460`).
float star_strength(float daylight);

// 1.5C `0052d180`
inline constexpr float star_twinkles_a_second = 20.0F;
inline constexpr std::uint32_t star_twinkle_chances = 8;
// What a chance, counted from 0, adds to a star's brightness.
int star_twinkle(std::uint32_t chance);

// Of 255, as `fog` is.
std::array<std::uint8_t, 3> star_colour(std::uint8_t brightness, int twinkle, const std::array<std::uint8_t, 3>& fog,
                                        float strength);

std::uint32_t scrambled(std::uint32_t value);
// The chance of a star at a time of the clock, which counts 256 to the time between two twinkles.
// sky_stars.vert works it out the same way.
std::uint32_t star_chance(std::uint32_t star, std::uint32_t clock);

// From the eye, one unit long, at an hour from 0 to 24 (1.5C `0052d360`).
formats::Vec3 moon_direction(float hour);

inline constexpr float moon_distance = 16384.0F;
// World units to a pixel of the moon's picture.
inline constexpr float moon_units_a_pixel = 12.0F;
// Which picture of the moon's file the game shows, counted from 0.
inline constexpr std::size_t moon_phase = 4;

// Where the four corners of the moon and of a cloud lie in their picture, across and down.
inline constexpr std::array<std::array<float, 2>, 4> picture_corners{
    {{1.0F, 0.0F}, {0.0F, 0.0F}, {0.0F, 1.0F}, {1.0F, 1.0F}}};

// From the eye, for a camera whose `right` and `up` are one unit long (1.5C `0051a950`).
std::array<formats::Vec3, 4> moon_corners(const formats::Vec3& direction, const formats::Vec3& right,
                                          const formats::Vec3& up, std::uint32_t picture_width,
                                          std::uint32_t picture_height);

// In pixels.
struct CloudPicture {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

struct Cloud {
    // Its corner of least x and z from the eye, in world units.
    float x = 0;
    float y = 0;
    float z = 0;
    float width = 0;
    float depth = 0;
    // 0 for the large picture, 1 for the small one.
    std::size_t picture = 0;

    bool operator==(const Cloud&) const = default;
};

struct CloudQuad {
    // From the eye.
    std::array<formats::Vec3, 4> corners;
    std::size_t picture = 0;
    // Of 255.
    std::uint8_t opacity = 0;

    bool operator==(const CloudQuad&) const = default;
};

// 1.5C `0051ae00`, `0051b080`, `0051af60` and `0051ad70`
class Clouds {
public:
    static constexpr std::size_t count = 24;
    // World units a second, towards greater z.
    static constexpr float drift = 16.0F;
    // How far from the eye a cloud comes and goes, along x and along z.
    static constexpr float field = 3072.0F;
    // Of 255.
    static constexpr std::uint8_t full_opacity = 48;
    // The longest frame the game counts, in seconds.
    static constexpr float longest_step = 0.1F;

    // `pictures` are the large one and the small one.
    Clouds(Random random, const std::array<CloudPicture, 2>& pictures);

    // In steps of `longest_step` at the most, so that clouds that have gone do not come anew
    // together.
    void advance(float seconds);

    std::span<const Cloud> all() const { return clouds_; }
    // Those that show, in the order the game draws them.
    std::vector<CloudQuad> quads() const;

private:
    void step(float seconds);
    void place_anew(Cloud& cloud);
    void size(Cloud& cloud) const;
    void sort();

    Random random_;
    std::array<CloudPicture, 2> pictures_;
    std::vector<Cloud> clouds_;
    std::vector<std::size_t> order_;
};

} // namespace odl::sky
