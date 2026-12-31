#include "engine/data/scene_rules.h"

#include "engine/data/imported_file.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace odl::data {

using formats::ByteReader;
using formats::Dice;
using formats::FormatError;
using formats::Vec3;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'R'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

template <typename Puzzle, typename Use>
void for_each_place(Puzzle& chess, Use use) {
    std::for_each(chess.men_start.begin(), chess.men_start.end(), use);
    std::for_each(chess.party_start.begin(), chess.party_start.end(), use);
    for (auto& row : chess.squares) {
        std::for_each(row.begin(), row.end(), use);
    }
}

bool makes_sense(const std::vector<Hazard>& hazards, std::uint8_t kinds) {
    return std::all_of(hazards.begin(), hazards.end(), [&](const Hazard& hazard) {
        return hazard.kind < kinds && hazard.interval > 0 && hazard.damage.count <= Dice::max_value &&
               hazard.damage.sides <= Dice::max_value && hazard.damage.base <= Dice::max_value;
    });
}

template <typename Row>
std::vector<Row> read_count(ByteReader& reader) {
    const auto count = reader.read<std::uint16_t>();
    if (count > SceneRules::max_rows) {
        throw FormatError("scene rules: a table with too many rows");
    }
    return std::vector<Row>(count);
}

std::vector<Hazard> read_hazards(ByteReader& reader) {
    auto hazards = read_count<Hazard>(reader);
    for (auto& hazard : hazards) {
        hazard.kind = reader.read<std::uint8_t>();
        hazard.level = reader.read<std::uint8_t>();
        hazard.interval = reader.read<std::uint32_t>();
        hazard.damage.count = reader.read<std::uint32_t>();
        hazard.damage.sides = reader.read<std::uint32_t>();
        hazard.damage.base = reader.read<std::uint32_t>();
    }
    return hazards;
}

void append_hazards(std::vector<std::byte>& file, const std::vector<Hazard>& hazards) {
    append(file, hazards.size(), 2);
    for (const auto& hazard : hazards) {
        append(file, hazard.kind, 1);
        append(file, hazard.level, 1);
        append(file, hazard.interval, 4);
        append(file, hazard.damage.count, 4);
        append(file, hazard.damage.sides, 4);
        append(file, hazard.damage.base, 4);
    }
}

} // namespace

void SceneRules::require_sense() const {
    if (std::max({pools.size(), fires.size(), beams.size(), door_sounds.size()}) > max_rows) {
        throw FormatError("scene rules: a table with too many rows");
    }
    if (!makes_sense(pools, pool_kinds) || !makes_sense(fires, fire_kinds)) {
        throw FormatError("scene rules: a pool or a fire that makes no sense");
    }
    if (trap_symbols[0] != 0 || !std::all_of(trap_symbols.begin() + 1, trap_symbols.end(), [](std::uint16_t set) {
            return set < 1U << symbols && std::popcount(set) == static_cast<int>(symbols_per_effect);
        })) {
        throw FormatError("scene rules: a trap without five symbols");
    }
    if (!std::all_of(beams.begin(), beams.end(),
                     [](const BeamKind& beam) { return std::isfinite(beam.half_width) && beam.half_width > 0; })) {
        throw FormatError("scene rules: a beam without a width");
    }
    if (door_sounds.empty() || door_sounds[0] != DoorSounds{} ||
        !std::all_of(door_sounds.begin(), door_sounds.end(), [](const DoorSounds& sounds) {
            return sounds.moving <= last_sound && sounds.arrival <= last_sound;
        })) {
        throw FormatError("scene rules: sounds of doors that make no sense");
    }
    for_each_place(chess, [](const Vec3& place) {
        if (!std::isfinite(place.x) || !std::isfinite(place.y) || !std::isfinite(place.z)) {
            throw FormatError("scene rules: a place of the chessmen that makes no sense");
        }
    });
}

SceneRules SceneRules::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    SceneRules rules;
    rules.source = read_imported_file_start(reader, magic, format_version, "scene rules");
    rules.pools = read_hazards(reader);
    rules.fires = read_hazards(reader);
    for (auto& set : rules.trap_symbols) {
        set = reader.read<std::uint16_t>();
    }
    rules.beams = read_count<BeamKind>(reader);
    for (auto& beam : rules.beams) {
        beam.half_width = reader.read<float>();
        for (auto& channel : beam.colour) {
            channel = reader.read<std::uint8_t>();
        }
        beam.opacity = reader.read<std::uint8_t>();
    }
    rules.door_sounds = read_count<DoorSounds>(reader);
    for (auto& sounds : rules.door_sounds) {
        sounds.moving = reader.read<std::uint16_t>();
        sounds.arrival = reader.read<std::uint16_t>();
    }
    for_each_place(rules.chess, [&](Vec3& place) {
        place.x = reader.read<float>();
        place.y = reader.read<float>();
        place.z = reader.read<float>();
    });
    if (!reader.at_end()) {
        throw FormatError("scene rules: more data than the tables take");
    }
    rules.require_sense();
    return rules;
}

std::vector<std::byte> SceneRules::serialize() const {
    require_sense();
    auto file = start_imported_file(magic, format_version, source);
    append_hazards(file, pools);
    append_hazards(file, fires);
    for (const auto set : trap_symbols) {
        append(file, set, 2);
    }
    append(file, beams.size(), 2);
    for (const auto& beam : beams) {
        append_float(file, beam.half_width);
        for (const auto channel : beam.colour) {
            append(file, channel, 1);
        }
        append(file, beam.opacity, 1);
    }
    append(file, door_sounds.size(), 2);
    for (const auto& sounds : door_sounds) {
        append(file, sounds.moving, 2);
        append(file, sounds.arrival, 2);
    }
    for_each_place(chess, [&](const Vec3& place) {
        append_float(file, place.x);
        append_float(file, place.y);
        append_float(file, place.z);
    });
    return file;
}

} // namespace odl::data
