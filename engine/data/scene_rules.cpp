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
constexpr std::uint32_t format_version = 5;

template <typename Puzzle, typename Use>
void for_each_place(Puzzle& chess, Use use) {
    std::for_each(chess.men_start.begin(), chess.men_start.end(), use);
    std::for_each(chess.party_start.begin(), chess.party_start.end(), use);
    for (auto& row : chess.squares) {
        std::for_each(row.begin(), row.end(), use);
    }
}

bool is_finite(const Vec3& place) {
    return std::isfinite(place.x) && std::isfinite(place.y) && std::isfinite(place.z);
}

void read_place(ByteReader& reader, Vec3& place) {
    place.x = reader.read<float>();
    place.y = reader.read<float>();
    place.z = reader.read<float>();
}

void append_place(std::vector<std::byte>& file, const Vec3& place) {
    append_float(file, place.x);
    append_float(file, place.y);
    append_float(file, place.z);
}

bool is_plausible(const std::vector<Hazard>& hazards, std::uint8_t kinds) {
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

bool Ladder::is_plausible() const {
    return !props.empty() && is_finite(bottom) && is_finite(top) && is_finite(top_exit) && bottom.x == top.x &&
           bottom.z == top.z && bottom.y < top.y;
}

bool Passage::is_plausible() const {
    return string != 0 && prop.record() != 0 && (prop.level() == 0) == (segment == 0) &&
           prop.level() <= static_cast<std::uint32_t>(formats::scene_max_level);
}

bool Spinner::is_plausible() const {
    return prop.record() != 0 && sound <= SceneRules::last_sound && spin_time > 0 && open_time > 0 &&
           std::isfinite(top_speed) && top_speed > 0;
}

bool ForceArea::is_plausible() const {
    const bool is_on_terrain = level == formats::SceneBounds::terrain;
    if (!is_finite(min) || !is_finite(max) || !is_finite(point) || min.x > max.x || min.y > max.y || min.z > max.z ||
        is_on_terrain != (segment == 0) || (!is_on_terrain && (level < 1 || level > formats::scene_max_level)) ||
        sound > SceneRules::last_sound || !std::isfinite(speed) || !std::isfinite(radius)) {
        return false;
    }
    switch (kind) {
    case Kind::Carry:
    case Kind::Throw: return !is_on_terrain && waypoint != 0 && speed > 0.0F;
    case Kind::Downdraft: return true;
    case Kind::Whirl:
    case Kind::Repel: return radius > 0.0F && speed > 0.0F;
    case Kind::Pull: return speed > 0.0F;
    }
    return false;
}

bool MoonBridge::is_plausible() const {
    const bool is_on_terrain = level == formats::SceneBounds::terrain;
    return is_on_terrain == (segment == 0) && (is_on_terrain || (level >= 1 && level <= formats::scene_max_level)) &&
           prop.record() != 0 && prop.level() == (is_on_terrain ? 0U : static_cast<std::uint32_t>(level)) &&
           std::ranges::all_of(runes, [](std::uint8_t rune) { return rune < rune_count; }) && is_finite(arrival);
}

void SceneRules::require_sense() const {
    if (std::max({pools.size(), fires.size(), beams.size(), door_sounds.size(), ladders.size(), passages.size(),
                  spinners.size(), force_areas.size()}) > max_rows) {
        throw FormatError("scene rules: a table with too many rows");
    }
    if (!is_plausible(pools, pool_kinds) || !is_plausible(fires, fire_kinds)) {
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
        if (!is_finite(place)) {
            throw FormatError("scene rules: a place of the chessmen that makes no sense");
        }
    });
    if (!std::all_of(ladders.begin(), ladders.end(), [](const Ladder& ladder) { return ladder.is_plausible(); })) {
        throw FormatError("scene rules: a ladder that makes no sense");
    }
    if (!std::all_of(passages.begin(), passages.end(), [](const Passage& passage) { return passage.is_plausible(); }) ||
        std::ranges::count(other_strings_of_passages, 0) != 0) {
        throw FormatError("scene rules: a passage that makes no sense");
    }
    if (!std::all_of(spinners.begin(), spinners.end(), [](const Spinner& spinner) { return spinner.is_plausible(); })) {
        throw FormatError("scene rules: a prop that spins and makes no sense");
    }
    if (!std::ranges::all_of(force_areas, &ForceArea::is_plausible)) {
        throw FormatError("scene rules: a force area that makes no sense");
    }
    if (moon_bridges.size() > max_moon_bridges || !std::ranges::all_of(moon_bridges, &MoonBridge::is_plausible)) {
        throw FormatError("scene rules: a Moon Bridge that makes no sense");
    }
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
    for_each_place(rules.chess, [&](Vec3& place) { read_place(reader, place); });
    rules.ladders = read_count<Ladder>(reader);
    for (auto& ladder : rules.ladders) {
        ladder.segment = reader.read<std::uint8_t>();
        ladder.props.resize(reader.read<std::uint8_t>());
        for (auto& prop : ladder.props) {
            prop.value = reader.read<std::uint32_t>();
        }
        for (auto* place : {&ladder.bottom, &ladder.top, &ladder.top_exit}) {
            read_place(reader, *place);
        }
    }
    rules.passages = read_count<Passage>(reader);
    for (auto& passage : rules.passages) {
        passage.segment = reader.read<std::uint8_t>();
        passage.prop.value = reader.read<std::uint32_t>();
        passage.string = reader.read<std::uint16_t>();
    }
    for (auto& string : rules.other_strings_of_passages) {
        string = reader.read<std::uint16_t>();
    }
    rules.spinners = read_count<Spinner>(reader);
    for (auto& spinner : rules.spinners) {
        spinner.segment = reader.read<std::uint8_t>();
        spinner.prop.value = reader.read<std::uint32_t>();
        spinner.flag = reader.read<std::uint8_t>();
        spinner.effect = reader.read<std::uint8_t>();
        spinner.sound = reader.read<std::uint16_t>();
        spinner.spell = reader.read<std::uint16_t>();
        spinner.spin_time = reader.read<std::uint32_t>();
        spinner.extra_spin_time = reader.read<std::uint32_t>();
        spinner.open_time = reader.read<std::uint32_t>();
        spinner.top_speed = reader.read<float>();
        for (auto& socket : spinner.sockets) {
            socket = reader.read<std::uint8_t>();
        }
    }
    rules.force_areas = read_count<ForceArea>(reader);
    for (auto& area : rules.force_areas) {
        area.segment = reader.read<std::uint8_t>();
        area.level = reader.read<std::int16_t>();
        area.kind = static_cast<ForceArea::Kind>(reader.read<std::uint8_t>());
        read_place(reader, area.min);
        read_place(reader, area.max);
        area.waypoint = reader.read<std::uint16_t>();
        area.sound = reader.read<std::uint16_t>();
        area.speed = reader.read<float>();
        area.radius = reader.read<float>();
        read_place(reader, area.point);
    }
    rules.moon_bridges.resize(reader.read<std::uint8_t>());
    for (auto& bridge : rules.moon_bridges) {
        bridge.segment = reader.read<std::uint8_t>();
        bridge.level = reader.read<std::int16_t>();
        bridge.blocking_flag = reader.read<std::uint8_t>();
        bridge.prop.value = reader.read<std::uint32_t>();
        for (auto& rune : bridge.runes) {
            rune = reader.read<std::uint8_t>();
        }
        bridge.teaching_item = reader.read<std::uint16_t>();
        read_place(reader, bridge.arrival);
    }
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
    for_each_place(chess, [&](const Vec3& place) { append_place(file, place); });
    append(file, ladders.size(), 2);
    for (const auto& ladder : ladders) {
        append(file, ladder.segment, 1);
        append(file, ladder.props.size(), 1);
        for (const auto prop : ladder.props) {
            append(file, prop.value, 4);
        }
        for (const auto& place : {ladder.bottom, ladder.top, ladder.top_exit}) {
            append_place(file, place);
        }
    }
    append(file, passages.size(), 2);
    for (const auto& passage : passages) {
        append(file, passage.segment, 1);
        append(file, passage.prop.value, 4);
        append(file, passage.string, 2);
    }
    for (const auto string : other_strings_of_passages) {
        append(file, string, 2);
    }
    append(file, spinners.size(), 2);
    for (const auto& spinner : spinners) {
        append(file, spinner.segment, 1);
        append(file, spinner.prop.value, 4);
        append(file, spinner.flag, 1);
        append(file, spinner.effect, 1);
        append(file, spinner.sound, 2);
        append(file, spinner.spell, 2);
        append(file, spinner.spin_time, 4);
        append(file, spinner.extra_spin_time, 4);
        append(file, spinner.open_time, 4);
        append_float(file, spinner.top_speed);
        for (const auto socket : spinner.sockets) {
            append(file, socket, 1);
        }
    }
    append(file, force_areas.size(), 2);
    for (const auto& area : force_areas) {
        append(file, area.segment, 1);
        append(file, static_cast<std::uint16_t>(area.level), 2);
        append(file, static_cast<std::uint8_t>(area.kind), 1);
        append_place(file, area.min);
        append_place(file, area.max);
        append(file, area.waypoint, 2);
        append(file, area.sound, 2);
        append_float(file, area.speed);
        append_float(file, area.radius);
        append_place(file, area.point);
    }
    append(file, moon_bridges.size(), 1);
    for (const auto& bridge : moon_bridges) {
        append(file, bridge.segment, 1);
        append(file, static_cast<std::uint16_t>(bridge.level), 2);
        append(file, bridge.blocking_flag, 1);
        append(file, bridge.prop.value, 4);
        for (const auto rune : bridge.runes) {
            append(file, rune, 1);
        }
        append(file, bridge.teaching_item, 2);
        append_place(file, bridge.arrival);
    }
    return file;
}

} // namespace odl::data
