#pragma once

#include "engine/data/model_table.h"
#include "engine/data/segment_table.h"
#include "engine/model/drawable.h"
#include "engine/sky/sky.h"
#include "engine/terrain/day.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

// docs/systems/sky-drawing.md#the-steam-releases-sky-of-models
namespace odl::sky {

// The skies of data::SkyModelTable that the game shows (Steam `00533680`).
inline constexpr std::size_t day_sky = 0;
inline constexpr std::size_t dusk_sky = 1;
inline constexpr std::size_t night_sky = 2;
inline constexpr std::size_t red_sky = 4;

inline constexpr std::size_t fair_weather = 0;
inline constexpr std::size_t overcast = 3;
inline constexpr std::size_t weather_count = 4;

// `hour` goes from 0 to 24.
std::size_t sky_at(float hour, bool under_red_sky);

// The weather once the hour has changed: now and then the game draws it anew.
std::size_t weather_after_an_hour(Random& random, std::size_t weather);

// The colour of the fog by rule `number` of a segment table's. Under an overcast sky the first
// two rules give a grey of their blue (Steam `004455c0`). A number without a rule gives black.
data::FogColour::Rgb fog_colour(std::span<const data::FogColour> rules, std::size_t number, float daylight,
                                std::size_t weather);

// Which models of the table are in the sky: the one in place and, while the sky changes, the one
// that fades in over it.
class SkyModels {
public:
    struct Model {
        std::size_t sky = day_sky;
        std::size_t weather = fair_weather;

        bool operator==(const Model&) const = default;
    };

    static constexpr float fade_seconds = 5.0F;

    // A segment starts under the fair sky of the day, whatever the hour.
    SkyModels() = default;
    explicit SkyModels(const Model& shown) : shown_(shown) {}

    // A frame, `seconds` after the one before, under the sky and the weather of now.
    void advance(float seconds, std::size_t sky, std::size_t weather);

    const Model& shown() const { return shown_; }
    const std::optional<Model>& incoming() const { return incoming_; }
    // Of the incoming model, from 0 to 1.
    float opacity() const { return incoming_ ? fade_ : 0.0F; }

private:
    Model shown_;
    std::optional<Model> incoming_;
    float fade_ = 0;
};

// A model of the sky as the game places it: around the viewer, in world axes and units.
struct Dome {
    // A range of the indices drawn with one texture of the model's file.
    struct Part {
        std::uint32_t first_index = 0;
        std::uint32_t index_count = 0;
        std::optional<std::size_t> texture;

        bool operator==(const Part&) const = default;
    };

    static constexpr float scale = 1024.0F;
    // How far below the viewer the model's origin lies.
    static constexpr float depth = 32768.0F;

    std::vector<model::Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Part> parts;
    // Of the sphere around its bounding box.
    float radius = 0;
};

Dome dome_of(const model::Drawable& drawable);

// The one light on a model of the sky, at the viewer: `position` is left at the origin. `day` is
// what the game lights the ground by, out of 255 (Steam `004a4800`).
terrain::Sunlight dome_light(const Dome& dome, const std::array<float, 3>& day, std::size_t weather,
                             const data::LightFactors& factors);
// The same while the camera is under water, whatever the hour and the weather: `fog` is the colour
// of the fog there.
terrain::Sunlight dome_light_under_water(const Dome& dome, const data::FogColour::Rgb& fog,
                                         const data::LightFactors& factors);

} // namespace odl::sky
