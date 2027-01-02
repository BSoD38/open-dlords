#include "engine/importer/scene_rules_extraction.h"

#include "engine/data/segment_table.h"
#include "engine/formats/byte_reader.h"
#include "engine/importer/table_search.h"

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
using data::ForceArea;
using data::Hazard;
using data::Ladder;
using data::MoonBridge;
using data::Passage;
using data::SceneRules;
using data::Spinner;
using formats::ByteReader;
using formats::FormatError;
using formats::Vec3;

namespace {

// The layouts that the importer knows, the same in both releases.
constexpr std::size_t hazard_rows = 32;
constexpr std::uint32_t min_interval = 100;
constexpr std::uint32_t max_interval = 60'000;
constexpr std::uint32_t max_damage = 1000;
constexpr std::uint32_t end_of_rows = 0xFFFFFFFF;
constexpr std::uint32_t outside_every_level = 0xFFFFFFFF;
constexpr std::size_t props_per_ladder = 4;
// The number of door rows, after the silent first row, that have both sounds.
constexpr std::size_t rows_with_both_sounds = 5;
constexpr std::uint32_t first_passage_string = 3500;
// In place of a segment. The number of such a row is that of another string, from 1, and not of a prop.
constexpr std::uint32_t another_string = 99;

// Each of these reads a table, or returns nothing if the data is not such a table.

std::optional<std::vector<Hazard>> read_hazards(ByteReader& reader, std::uint8_t kinds) {
    std::vector<Hazard> hazards;
    bool ended = false;
    for (std::size_t row = 0; row < hazard_rows; ++row) {
        Hazard hazard;
        hazard.damage.count = reader.read<std::uint32_t>();
        hazard.damage.sides = reader.read<std::uint32_t>();
        hazard.damage.base = reader.read<std::uint32_t>();
        const auto kind = reader.read<std::uint16_t>();
        const auto level = reader.read<std::uint16_t>();
        hazard.interval = reader.read<std::uint32_t>();
        if (hazard == Hazard{} && kind == 0 && level == 0) {
            ended = true;
            continue;
        }
        if (ended || kind >= kinds || level > 0xFF || hazard.interval < min_interval ||
            hazard.interval > max_interval ||
            std::max({hazard.damage.count, hazard.damage.sides, hazard.damage.base}) > max_damage) {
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

std::optional<Hazards> read_hazard_data(ByteReader& reader) {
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
        const bool is_lock = &set == &sets.front();
        const auto wanted = is_lock ? 0 : static_cast<int>(SceneRules::symbols_per_effect);
        if (set >= 1U << SceneRules::symbols || std::popcount(set) != wanted) {
            return std::nullopt;
        }
    }
    return sets;
}

std::optional<std::vector<BeamKind>> read_beams(ByteReader& reader) {
    std::vector<BeamKind> beams;
    const auto is_whole = [](float number, float max) {
        return number >= 0 && number <= max && number == std::floor(number);
    };
    while (beams.size() < SceneRules::max_rows) {
        const auto first = reader.read<std::uint32_t>();
        if (first == end_of_rows) {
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
    // The table has no end marker: what follows it is not a row, or is an empty row.
    while (rows.size() < SceneRules::max_rows && reader.remaining() >= 6) {
        DoorSounds sounds;
        sounds.moving = reader.read<std::uint16_t>();
        const auto middle = reader.read<std::uint16_t>();
        sounds.arrival = reader.read<std::uint16_t>();
        if (middle != 0 || sounds.moving > SceneRules::last_sound || sounds.arrival > SceneRules::last_sound) {
            break;
        }
        const bool silent = sounds.moving == 0 && sounds.arrival == 0;
        const bool has_both = sounds.moving != 0 && sounds.arrival != 0;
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

Vec3 read_place(ByteReader& reader) {
    Vec3 place;
    place.x = reader.read<float>();
    place.y = reader.read<float>();
    place.z = reader.read<float>();
    return place;
}

std::optional<ChessPuzzle> read_chess(ByteReader& reader) {
    const auto next_place = [&] { return read_place(reader); };
    ChessPuzzle chess;
    std::generate(chess.men_start.begin(), chess.men_start.end(), next_place);
    std::generate(chess.party_start.begin(), chess.party_start.end(), next_place);
    for (auto& row : chess.squares) {
        std::generate(row.begin(), row.end(), next_place);
    }
    // The chess pieces stand in rows along z that lie side by side along x.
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

std::optional<std::vector<Ladder>> read_ladders(ByteReader& reader) {
    std::vector<Ladder> ladders;
    while (ladders.size() < SceneRules::max_rows) {
        const auto segment = reader.read<std::uint32_t>();
        if (segment == end_of_rows) {
            return ladders.empty() ? std::nullopt : std::optional(ladders);
        }
        const auto level = reader.read<std::uint32_t>();
        const bool outdoors = level == outside_every_level;
        if (segment >= data::SegmentTable::segment_count || outdoors != (segment == 0)) {
            return std::nullopt;
        }
        Ladder ladder;
        ladder.segment = static_cast<std::uint8_t>(segment);
        for (std::size_t i = 0; i < props_per_ladder; ++i) {
            const formats::SceneObjectId prop{reader.read<std::uint32_t>()};
            if (prop.value == 0) {
                continue;
            }
            if (prop.level() != (outdoors ? 0 : level)) {
                return std::nullopt;
            }
            ladder.props.push_back(prop);
        }
        ladder.bottom = read_place(reader);
        ladder.top = read_place(reader);
        ladder.top_exit = read_place(reader);
        if (!ladder.is_plausible()) {
            return std::nullopt;
        }
        ladders.push_back(std::move(ladder));
    }
    return std::nullopt;
}

struct Passages {
    std::vector<Passage> rows;
    decltype(SceneRules::other_strings_of_passages) other_strings{};
};

std::optional<Passages> read_passages(ByteReader& reader) {
    Passages passages;
    while (passages.rows.size() < SceneRules::max_rows) {
        const auto segment = reader.read<std::uint32_t>();
        if (segment == end_of_rows) {
            const bool complete = !passages.rows.empty() && std::ranges::count(passages.other_strings, 0) == 0;
            return complete ? std::optional(std::move(passages)) : std::nullopt;
        }
        const auto number = reader.read<std::uint32_t>();
        const auto offset = reader.read<std::uint32_t>();
        if (offset >= SceneRules::max_rows) {
            return std::nullopt;
        }
        const auto string = static_cast<std::uint16_t>(first_passage_string + offset);
        if (segment == another_string) {
            if (number < 1 || number > passages.other_strings.size() || passages.other_strings[number - 1] != 0) {
                return std::nullopt;
            }
            passages.other_strings[number - 1] = string;
            continue;
        }
        if (segment >= data::SegmentTable::segment_count) {
            return std::nullopt;
        }
        const Passage passage{static_cast<std::uint8_t>(segment),
                              formats::SceneObjectId::in_segment(static_cast<std::int32_t>(segment), number), string};
        if (!passage.is_plausible()) {
            return std::nullopt;
        }
        passages.rows.push_back(passage);
    }
    return std::nullopt;
}

// 1.5C `00612030`, Steam `007564e0`.
std::optional<std::vector<Spinner>> read_spinners(ByteReader& reader) {
    constexpr std::uint32_t max_time = 600'000;
    constexpr std::uint32_t max_socket = 63;
    std::vector<Spinner> spinners;
    while (spinners.size() < SceneRules::max_rows) {
        const auto segment = reader.read<std::uint32_t>();
        if (segment == end_of_rows) {
            return spinners.empty() ? std::nullopt : std::optional(spinners);
        }
        Spinner spinner;
        spinner.prop.value = reader.read<std::uint32_t>();
        const auto flag = reader.read<std::uint32_t>();
        const auto effect = reader.read<std::uint32_t>();
        const auto sound = reader.read<std::uint32_t>();
        const auto spell = reader.read<std::uint32_t>();
        spinner.spin_time = reader.read<std::uint32_t>();
        spinner.extra_spin_time = reader.read<std::uint32_t>();
        spinner.open_time = reader.read<std::uint32_t>();
        spinner.top_speed = reader.read<float>();
        bool fits = segment > 0 && segment < data::SegmentTable::segment_count && spinner.prop.level() > 0 &&
                    spinner.prop.level() <= static_cast<std::uint32_t>(formats::scene_max_level) && flag <= 0xFF &&
                    effect > 0 && effect <= 0xFF && sound <= SceneRules::last_sound && spell <= 0xFFFF &&
                    std::max({spinner.spin_time, spinner.extra_spin_time, spinner.open_time}) <= max_time;
        for (auto& socket : spinner.sockets) {
            const auto number = reader.read<std::uint32_t>();
            fits = fits && number <= max_socket;
            socket = static_cast<std::uint8_t>(number);
        }
        if (!fits || !spinner.is_plausible() || spinner.top_speed != std::trunc(spinner.top_speed) ||
            spinner.top_speed > 65536.0F) {
            return std::nullopt;
        }
        spinner.segment = static_cast<std::uint8_t>(segment);
        spinner.flag = static_cast<std::uint8_t>(flag);
        spinner.effect = static_cast<std::uint8_t>(effect);
        spinner.sound = static_cast<std::uint16_t>(sound);
        spinner.spell = static_cast<std::uint16_t>(spell);
        spinners.push_back(spinner);
    }
    return std::nullopt;
}

// 1.5C `00611948`, Steam `00755df8`.
std::optional<std::vector<ForceArea>> read_force_areas(ByteReader& reader) {
    using Kind = ForceArea::Kind;
    std::vector<ForceArea> areas;
    while (areas.size() < SceneRules::max_rows) {
        const auto segment = reader.read<std::uint32_t>();
        if (segment == end_of_rows) {
            return areas.empty() ? std::nullopt : std::optional(areas);
        }
        const auto level = reader.read<std::uint32_t>();
        const auto kind = reader.read<std::uint32_t>();
        ForceArea area;
        area.min = read_place(reader);
        area.max = read_place(reader);
        // What each of these eight numbers is depends on the kind.
        const auto first = reader.read<std::uint32_t>();
        const auto second = reader.read<std::uint32_t>();
        const auto third = reader.read<std::uint32_t>();
        reader.read<std::uint32_t>();
        const auto fifth = reader.read<float>();
        const auto sixth = reader.read<float>();
        const auto seventh = reader.read<float>();
        const auto eighth = reader.read<float>();
        const bool outdoors = level == outside_every_level;
        if (segment >= data::SegmentTable::segment_count ||
            (!outdoors && level > static_cast<std::uint32_t>(formats::scene_max_level)) || kind < 1 || kind > 6) {
            return std::nullopt;
        }
        area.segment = static_cast<std::uint8_t>(segment);
        area.level = outdoors ? formats::SceneBounds::terrain : static_cast<std::int16_t>(level);
        area.kind = static_cast<Kind>(kind);
        switch (area.kind) {
        case Kind::Carry:
        case Kind::Throw:
            if (first > 0xFFFF || second > SceneRules::last_sound) {
                return std::nullopt;
            }
            area.waypoint = static_cast<std::uint16_t>(first);
            area.sound = static_cast<std::uint16_t>(second);
            area.speed = fifth;
            break;
        case Kind::Downdraft: break;
        case Kind::Whirl:
            area.radius = fifth;
            area.speed = sixth;
            break;
        case Kind::Pull:
            area.point = {fifth, -seventh, sixth};
            area.speed = eighth;
            break;
        case Kind::Repel:
            area.radius = static_cast<float>(first);
            area.speed = static_cast<float>(third);
            area.point = {fifth, sixth, seventh};
            break;
        }
        if (!area.is_plausible()) {
            return std::nullopt;
        }
        areas.push_back(area);
    }
    return std::nullopt;
}

// 1.5C `00658f90`, whose rows have a name of 32 bytes, and Steam `007899c0`, whose rows have none.
std::optional<std::vector<MoonBridge>> read_moon_bridges(ByteReader& reader, std::size_t name_size) {
    constexpr std::size_t rows = 6;
    // The table has the place in units of 1024.
    constexpr float place_unit = 1024.0F;
    std::vector<MoonBridge> bridges(rows);
    for (auto& bridge : bridges) {
        const auto segment = reader.read<std::uint32_t>();
        const auto level = reader.read<std::uint32_t>();
        const auto flag = reader.read<std::uint32_t>();
        bridge.prop.value = reader.read<std::uint32_t>();
        reader.read_bytes(name_size);
        bool fits = segment < data::SegmentTable::segment_count && flag < formats::scene_state_count &&
                    (level == outside_every_level || level <= static_cast<std::uint32_t>(formats::scene_max_level));
        for (auto& rune : bridge.runes) {
            const auto number = reader.read<std::uint16_t>();
            fits = fits && number < MoonBridge::rune_count;
            rune = static_cast<std::uint8_t>(number);
        }
        bridge.teaching_item = reader.read<std::uint16_t>();
        const auto place = read_place(reader);
        bridge.arrival = {place.x * place_unit, place.y * place_unit, place.z * place_unit};
        if (!fits) {
            return std::nullopt;
        }
        bridge.segment = static_cast<std::uint8_t>(segment);
        bridge.level = level == outside_every_level ? formats::SceneBounds::terrain : static_cast<std::int16_t>(level);
        bridge.blocking_flag = static_cast<std::uint8_t>(flag);
        if (!bridge.is_plausible()) {
            return std::nullopt;
        }
    }
    return bridges;
}

} // namespace

SceneRules extract_scene_rules(const PeImage& image) {
    SceneRules rules;
    auto hazards = find_table(image, "scene rules", "the pools and the fires", read_hazard_data);
    rules.pools = std::move(hazards.pools);
    rules.fires = std::move(hazards.fires);
    rules.trap_symbols = find_table(image, "scene rules", "the symbols of the traps", read_symbols);
    rules.beams = find_table(image, "scene rules", "the kinds of beam", read_beams);
    rules.door_sounds = find_table(image, "scene rules", "the sounds of the doors", read_door_sounds);
    rules.chess = find_table(image, "scene rules", "the places of the chessmen", read_chess);
    rules.ladders = find_table(image, "scene rules", "the ladders", read_ladders);
    auto passages = find_table(image, "scene rules", "the passages", read_passages);
    rules.passages = std::move(passages.rows);
    rules.other_strings_of_passages = passages.other_strings;
    rules.spinners = find_table(image, "scene rules", "the props that spin", read_spinners);
    rules.force_areas = find_table(image, "scene rules", "the force areas", read_force_areas);
    const auto read_bridges = [](std::size_t name_size) {
        return [name_size](ByteReader& reader) { return read_moon_bridges(reader, name_size); };
    };
    auto bridges = search_table(image, "scene rules", "the Moon Bridges", read_bridges(32));
    rules.moon_bridges =
        bridges ? std::move(*bridges) : find_table(image, "scene rules", "the Moon Bridges", read_bridges(0));
    rules.require_sense();
    return rules;
}

} // namespace odl::importer
