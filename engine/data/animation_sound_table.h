#pragma once

#include "engine/data/source_id.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

// The sounds and the puffs of dust at frames of the animations, by body type. The importer takes them from the game
// executable. A body type has 12 tracks of cues, and the action of a creature picks one:
// docs/formats/tables/animation-sounds.md.
struct AnimationSoundTable {
    static constexpr std::string_view file_name = "animation_sounds.odl";
    static constexpr std::size_t track_count = 12;
    static constexpr std::size_t max_cues = 8;
    static constexpr float frames_per_second = 30.0F;
    static constexpr std::uint8_t max_dust = 2;

    struct Cue {
        // The number of a record of MONSOUND.DAT.
        std::uint16_t sound = 0;
        std::uint16_t frame = 0;
        // 0 for none, 1 for a puff at the feet, 2 for a large one.
        std::uint8_t dust = 0;

        bool operator==(const Cue&) const = default;
    };
    using Track = std::vector<Cue>;
    using Tracks = std::array<Track, track_count>;

    struct BodyType {
        Tracks without_terrain;
        Tracks on_terrain;

        bool operator==(const BodyType&) const = default;
    };

    SourceId source;
    std::vector<BodyType> body_types;

    // `on_terrain`: whether the segment has terrain. Empty for a body type or a track that the table lacks.
    const Track& track(std::size_t body_type, std::size_t number, bool on_terrain) const;

    static AnimationSoundTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
