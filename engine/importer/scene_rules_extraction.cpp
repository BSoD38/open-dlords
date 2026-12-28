#include "engine/importer/scene_rules_extraction.h"

#include "engine/formats/byte_reader.h"
#include "engine/importer/code_search.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

namespace odl::importer {

using data::BeamKind;
using data::ChessPuzzle;
using data::DoorSounds;
using data::Hazard;
using data::SceneRules;
using formats::ByteReader;
using formats::FormatError;
using formats::Vec3;

namespace {

// The layouts that the importer knows, the same in both releases.
constexpr std::size_t hazard_rows = 32;
constexpr std::uint32_t shortest_interval = 100;
constexpr std::uint32_t longest_interval = 60'000;
constexpr std::uint32_t most_harm = 1000;
constexpr std::uint32_t end_of_beams = 0xFFFFFFFF;
// Of the doors, after the silent row.
constexpr std::size_t rows_with_both_sounds = 5;

// Each of these reads a table, or answers nothing where there is none.

std::optional<std::vector<Hazard>> read_hazards(ByteReader& reader, std::uint8_t kinds) {
    std::vector<Hazard> hazards;
    bool ended = false;
    for (std::size_t row = 0; row < hazard_rows; ++row) {
        Hazard hazard;
        hazard.harm.count = reader.read<std::uint32_t>();
        hazard.harm.sides = reader.read<std::uint32_t>();
        hazard.harm.base = reader.read<std::uint32_t>();
        const auto kind = reader.read<std::uint16_t>();
        const auto level = reader.read<std::uint16_t>();
        hazard.interval = reader.read<std::uint32_t>();
        if (hazard == Hazard{} && kind == 0 && level == 0) {
            ended = true;
            continue;
        }
        if (ended || kind >= kinds || level > 0xFF || hazard.interval < shortest_interval ||
            hazard.interval > longest_interval ||
            std::max({hazard.harm.count, hazard.harm.sides, hazard.harm.base}) > most_harm) {
            return std::nullopt;
        }
        hazard.kind = static_cast<std::uint8_t>(kind);
        hazard.level = static_cast<std::uint8_t>(level);
        hazards.push_back(hazard);
    }
    return hazards.empty() ? std::nullopt : std::optional(hazards);
}

struct Hazards {
    std::vector<Hazard> pools;
    std::vector<Hazard> fires;
};

std::optional<Hazards> read_pools_and_fires(ByteReader& reader) {
    auto pools = read_hazards(reader, data::pool_kinds);
    if (!pools) {
        return std::nullopt;
    }
    auto fires = read_hazards(reader, data::fire_kinds);
    if (!fires) {
        return std::nullopt;
    }
    return Hazards{std::move(*pools), std::move(*fires)};
}

std::optional<decltype(SceneRules::trap_symbols)> read_symbols(ByteReader& reader) {
    decltype(SceneRules::trap_symbols) sets{};
    for (auto& set : sets) {
        set = reader.read<std::uint16_t>();
        const bool is_the_lock = &set == &sets.front();
        const auto wanted = is_the_lock ? 0 : static_cast<int>(SceneRules::symbols_per_effect);
        if (set >= 1U << SceneRules::symbols || std::popcount(set) != wanted) {
            return std::nullopt;
        }
    }
    return sets;
}

std::optional<std::vector<BeamKind>> read_beams(ByteReader& reader) {
    std::vector<BeamKind> beams;
    const auto is_whole = [](float number, float most) {
        return number >= 0 && number <= most && number == std::floor(number);
    };
    while (beams.size() < SceneRules::max_rows) {
        const auto first = reader.read<std::uint32_t>();
        if (first == end_of_beams) {
            return beams.empty() ? std::nullopt : std::optional(beams);
        }
        BeamKind beam;
        beam.half_width = std::bit_cast<float>(first);
        if (!is_whole(beam.half_width, 1024.0F) || beam.half_width == 0) {
            return std::nullopt;
        }
        for (auto& channel : beam.colour) {
            const auto number = reader.read<float>();
            if (!is_whole(number, 255.0F)) {
                return std::nullopt;
            }
            channel = static_cast<std::uint8_t>(number);
        }
        const auto opacity = reader.read<std::uint32_t>();
        if (opacity == 0 || opacity > 0xFF) {
            return std::nullopt;
        }
        beam.opacity = static_cast<std::uint8_t>(opacity);
        beams.push_back(beam);
    }
    return std::nullopt;
}

std::optional<std::vector<DoorSounds>> read_door_sounds(ByteReader& reader) {
    std::vector<DoorSounds> rows;
    // Nothing marks the end: what follows is no row, or empty.
    while (rows.size() < SceneRules::max_rows && reader.remaining() >= 6) {
        DoorSounds sounds;
        sounds.way = reader.read<std::uint16_t>();
        const auto middle = reader.read<std::uint16_t>();
        sounds.arrival = reader.read<std::uint16_t>();
        if (middle != 0 || sounds.way > SceneRules::last_sound || sounds.arrival > SceneRules::last_sound) {
            break;
        }
        const bool silent = sounds.way == 0 && sounds.arrival == 0;
        const bool has_both = sounds.way != 0 && sounds.arrival != 0;
        if (rows.empty() ? !silent : rows.size() <= rows_with_both_sounds && !has_both) {
            return std::nullopt;
        }
        rows.push_back(sounds);
    }
    while (!rows.empty() && rows.back() == DoorSounds{}) {
        rows.pop_back();
    }
    return rows.size() <= rows_with_both_sounds ? std::nullopt : std::optional(rows);
}

std::optional<ChessPuzzle> read_chess(ByteReader& reader) {
    const auto read_place = [&] {
        Vec3 place;
        place.x = reader.read<float>();
        place.y = reader.read<float>();
        place.z = reader.read<float>();
        return place;
    };
    ChessPuzzle chess;
    std::generate(chess.men_start.begin(), chess.men_start.end(), read_place);
    std::generate(chess.party_start.begin(), chess.party_start.end(), read_place);
    for (auto& row : chess.squares) {
        std::generate(row.begin(), row.end(), read_place);
    }
    // The men stand in rows along z that lie side by side along x.
    const auto& corner = chess.squares[0][0];
    const float across = chess.squares[1][0].x - corner.x;
    const float along = chess.squares[0][1].z - corner.z;
    if (!(std::abs(across) >= 1.0F) || !(std::abs(along) >= 1.0F)) {
        return std::nullopt;
    }
    for (std::size_t man = 0; man < ChessPuzzle::men; ++man) {
        for (std::size_t square = 0; square < ChessPuzzle::squares_per_man; ++square) {
            const Vec3 expected{corner.x + static_cast<float>(man) * across, corner.y,
                                corner.z + static_cast<float>(square) * along};
            if (chess.squares[man][square] != expected) {
                return std::nullopt;
            }
        }
    }
    return chess;
}

template <typename Read>
auto find_table(const PeImage& image, const std::string& what, Read read) {
    decltype(read(std::declval<ByteReader&>())) found;
    for (const auto& section : image.sections()) {
        if (section.executable) {
            continue;
        }
        const auto data = image.file_data(section);
        for (std::size_t at = 0; at < data.size(); at += 2) {
            ByteReader reader(data.subspan(at));
            decltype(found) table;
            try {
                table = read(reader);
            } catch (const FormatError&) {
                continue;
            }
            if (!table || !code_mentions(image, section.address + static_cast<std::uint32_t>(at))) {
                continue;
            }
            if (found) {
                throw FormatError("scene rules: more than one place in the executable looks like " + what);
            }
            found = std::move(table);
        }
    }
    if (!found) {
        throw FormatError("scene rules: nothing in the executable looks like " + what);
    }
    return std::move(*found);
}

} // namespace

SceneRules extract_scene_rules(const PeImage& image) {
    SceneRules rules;
    auto hazards = find_table(image, "the pools and the fires", read_pools_and_fires);
    rules.pools = std::move(hazards.pools);
    rules.fires = std::move(hazards.fires);
    rules.trap_symbols = find_table(image, "the symbols of the traps", read_symbols);
    rules.beams = find_table(image, "the kinds of beam", read_beams);
    rules.door_sounds = find_table(image, "the sounds of the doors", read_door_sounds);
    rules.chess = find_table(image, "the places of the chessmen", read_chess);
    rules.require_sense();
    return rules;
}

} // namespace odl::importer
