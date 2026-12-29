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

// Indices into data::SkyModelTable of the skies that the game shows (Steam `00533680`).
inline constexpr std::size_t day_sky = 0;
inline constexpr std::size_t dusk_sky = 1;
inline constexpr std::size_t night_sky = 2;
inline constexpr std::size_t red_sky = 4;

inline constexpr std::size_t fair_weather = 0;
inline constexpr std::size_t overcast = 3;
inline constexpr std::size_t weather_count = 4;

// `hour` goes from 0 to 24.
std::size_t sky_at(float hour, bool under_red_sky);

// The weather after the hour changes: now and then the game picks a new one.
std::size_t weather_after_an_hour(Random& random, std::size_t weather);

// The fog colour from rule `number` of a segment table. Under an overcast sky the first two rules give a grey derived
// from their blue component (Steam `004455c0`). A number without a rule gives black.
data::FogColour::Rgb fog_colour(std::span<const data::FogColour> rules, std::size_t number, float daylight,
                                std::size_t weather);

// The sky models that are shown: the current one and, during a change, the one that fades in over it.
class SkyModels {
public:
    struct Model {
        std::size_t sky = day_sky;
        std::size_t weather = fair_weather;

        bool operator==(const Model&) const = default;
    };

    static constexpr float fade_seconds = 5.0F;

    // A segment starts with the fair day sky, whatever the hour.
    SkyModels() = default;
    explicit SkyModels(const Model& shown) : shown_(shown) {}

    // Advances by one frame, `seconds` after the previous one, with the current sky and weather.
    void advance(float seconds, std::size_t sky, std::size_t weather);

    const Model& shown() const { return shown_; }
    const std::optional<Model>& incoming() const { return incoming_; }
    // Opacity of the incoming model, 0 to 1.
    float opacity() const { return incoming_ ? fade_ : 0.0F; }

private:
    Model shown_;
    std::optional<Model> incoming_;
    float fade_ = 0;
};

// A sky model as the game places it: around the viewer, in world axes and units.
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
    // Radius of the sphere around its bounding box.
    float radius = 0;
};

Dome dome_of(const model::Drawable& drawable);

// The only light on a sky model, placed at the viewer: `position` stays at the origin. `day` is the colour the game
// lights the ground with, 0 to 255 (Steam `004a4800`).
terrain::Sunlight dome_light(const Dome& dome, const std::array<float, 3>& day, std::size_t weather,
                             const data::LightFactors& factors);
// The same for a camera under water, whatever the hour and the weather. `fog` is the fog colour there.
terrain::Sunlight dome_light_under_water(const Dome& dome, const data::FogColour::Rgb& fog,
                                         const data::LightFactors& factors);

} // namespace odl::sky
