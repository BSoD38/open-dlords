#pragma once

#include "engine/data/model_table.h"
#include "engine/data/source_id.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// A kind of particle emitter, as the game's executable sets it up
// (docs/formats/effect-table.md).
struct EmitterKind {
    enum class Blend : std::uint8_t { Additive, Alpha, Multiply };

    static constexpr std::size_t max_textures = 3;
    // Wide enough for the game's kinds, and narrow enough to compute with without overflow.
    static constexpr std::uint32_t most_particles = 16384;
    static constexpr float shortest_interval = 0.0002F;
    static constexpr float longest_interval = 60.0F;
    static constexpr std::int32_t largest_number = 65536;

    std::uint32_t flags = 0;
    std::uint32_t max_particles = 0;
    // Of an emitter that the game gives none; three numbers of its orbit for one whose
    // particles circle.
    std::array<float, 3> direction{};
    std::int32_t spread = 0;
    std::int32_t jitter = 0;
    float seconds = 0;
    float gravity = 0;
    // Between two particles.
    float interval = 0;
    // A particle fades in, stays and fades out.
    std::array<float, 3> phase_seconds{};
    std::int32_t speed = 0;
    std::int32_t speed_range = 0;
    std::int32_t size = 0;
    std::int32_t size_range = 0;
    // The kind of emitter made where a particle ends.
    std::optional<std::uint16_t> next;
    // Numbers of effect textures, as many as the kind has.
    std::vector<std::uint16_t> textures;
    Blend blend = Blend::Additive;

    bool operator==(const EmitterKind&) const = default;
};

// What the importer takes from the game executable for the effects: the files of the effect
// textures by their number, the kinds of particle emitter, and the models by their number.
struct EffectTable {
    static constexpr std::string_view file_name = "effects.odl";
    static constexpr std::size_t max_textures = 1024;
    static constexpr std::size_t max_emitters = 1024;
    static constexpr std::size_t max_models = 1024;
    static constexpr std::size_t max_path = 255;

    SourceId source;
    // Paths below the game's folder, with forward slashes; empty for a number without a texture.
    std::vector<std::string> textures;
    std::vector<EmitterKind> emitters;
    // An effect draws its model at a scale of its own, not at the model's.
    std::vector<Model> models;

    // A folder and an `.al8` or `.al4` file in it.
    static bool valid_texture(std::string_view path);

    static EffectTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
