#include "engine/formats/saved_game.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/level_reading.h"
#include "engine/formats/rgb565.h"

#include <algorithm>
#include <utility>

namespace odl::formats {

namespace {

constexpr std::size_t party_size = 8;
constexpr std::size_t per_member = party_size * 4;
constexpr std::size_t encounter_places = 64;
constexpr std::size_t moved_creature = 0x12;
constexpr std::int32_t no_event = -1;
constexpr std::size_t event_queue = 128;
constexpr std::int32_t version_without_quick_slots = 200;

// Offsets in a member's sheet that differ between the two releases.
struct SheetLayout {
    std::size_t gold;
    std::size_t experience;
    std::size_t skill_points;
    std::size_t level;
    std::size_t skills;
    std::size_t relic_awards;
    std::size_t pack;
    std::size_t pack_places;
};

struct Layout {
    std::size_t bytes_per_pixel;
    std::int32_t first_level; // segments below this number are overworld segments
    std::size_t archive_header;
    std::size_t terrain_files;
    std::size_t terrain_offsets;
    std::size_t terrain_sizes;
    std::size_t sheet_size;
    SheetLayout sheet;
    std::size_t statuses;
    std::size_t creature_kind;
    std::size_t creature_body;
    std::size_t item_size;
};

constexpr Layout collectors{
    .bytes_per_pixel = 2,
    .first_level = 1,
    .archive_header = 0x50C,
    .terrain_files = 2,
    .terrain_offsets = 0x328,
    .terrain_sizes = 0x330,
    .sheet_size = 0x8094,
    .sheet = {.gold = 0xA9, .experience = 0xAD, .skill_points = 0xB1, .level = 0xB5, .skills = 0xEF, .relic_awards = 0x7C4, .pack = 0x844, .pack_places = 256},
    .statuses = 0x78,
    .creature_kind = 0xC8,
    .creature_body = 0x12C,
    .item_size = 0x14,
};

constexpr Layout steam{
    .bytes_per_pixel = 4,
    .first_level = 4,
    .archive_header = 0x554,
    .terrain_files = 4,
    .terrain_offsets = 0x340,
    .terrain_sizes = 0x360,
    .sheet_size = 0xBABE,
    .sheet = {.gold = 0xBB, .experience = 0xBF, .skill_points = 0xC7, .level = 0xCF, .skills = 0x109, .relic_awards = 0x7DE, .pack = 0x85E, .pack_places = 405},
    .statuses = 0x120,
    .creature_kind = 0x1E0,
    .creature_body = 0x160,
    .item_size = 0x30,
};

SavedGame::Release release_of(std::int32_t version) {
    switch (version) {
    case 150:
        return SavedGame::Release::Collectors;
    case 200:
    case 201:
        return SavedGame::Release::Steam;
    default:
        throw FormatError("saved game of an unknown version");
    }
}

std::size_t read_size(ByteReader& reader) {
    const auto value = reader.read<std::int32_t>();
    if (value < 0) {
        throw FormatError("saved game with a negative size");
    }
    return static_cast<std::size_t>(value);
}

template <typename T, std::size_t size>
std::array<T, size> read_array(ByteReader& reader) {
    std::array<T, size> values{};
    for (auto& value : values) {
        value = reader.read<T>();
    }
    return values;
}

template <typename T>
T read_at(ByteReader& reader, std::size_t offset) {
    reader.seek(offset);
    return reader.read<T>();
}

void require_position(const ByteReader& reader, std::int32_t offset) {
    if (!std::in_range<std::size_t>(offset) || static_cast<std::size_t>(offset) != reader.position()) {
        throw FormatError("part of a saved game is not where its header says");
    }
}

void require_all_read(const ByteReader& reader) {
    if (!reader.at_end()) {
        throw FormatError("saved game goes on after its last part");
    }
}

// Reads a record count, then that many records of `record` bytes, each preceded by its number. The count must equal
// the one in the header.
std::size_t read_table(ByteReader& reader, std::int32_t offset, std::int32_t count, std::size_t record) {
    require_position(reader, offset);
    const auto records = read_size(reader);
    if (std::cmp_not_equal(records, count)) {
        throw FormatError("saved segment counts a table in two ways");
    }
    for (std::size_t i = 0; i < records; ++i) {
        reader.read_bytes(4 + record);
    }
    return records;
}

std::size_t read_records(ByteReader& reader, std::int32_t offset, std::int32_t count, std::size_t record) {
    require_position(reader, offset);
    for (std::int32_t i = 0; i < count; ++i) {
        reader.read_bytes(record);
    }
    return static_cast<std::size_t>(std::max(count, 0));
}

void skip_objects(ByteReader& reader, std::size_t count) {
    reader.read_bytes(12 + 0x40 + 0x43C0);
    for (std::size_t i = 0; i < count; ++i) {
        reader.read_bytes(4 + 4 + 1 + 12 + 12 + 4 + 1 + 1 + 12 + 4 + 2);
        if (reader.read<std::int32_t>() != 0) {
            reader.read_bytes(0xA8);
        }
    }
    const auto carried = read_size(reader);
    for (std::size_t i = 0; i < carried; ++i) {
        reader.read_bytes(0x24);
    }
}

void skip_path(ByteReader& reader) {
    if (reader.read<std::int16_t>() != -1) {
        reader.read_bytes(moved_creature);
    }
}

void skip_creature(ByteReader& reader, const Layout& layout) {
    reader.read_bytes(4 + 2 + 2 + 1 + 12 + 12);
    reader.read_bytes(layout.creature_kind + layout.statuses);
    reader.read_bytes(8 + 8 + 4 + 0x18 + 4 + 2 + 4 + 1 + 12);
    reader.read_bytes(layout.creature_body);
    reader.read_bytes(12 + 4 + 7 * 4 + 1 + 2);
    skip_path(reader);
    reader.read_bytes(2 + 4 + 2 + 4 + 12 + 4 + 12 + 4 + 4 + 4);
}

void skip_script(ByteReader& reader, const Layout& layout) {
    reader.read_bytes(4 * 4);
    const auto items = reader.read<std::int16_t>();
    for (std::int16_t i = 0; i < items; ++i) {
        reader.read_bytes(layout.item_size + 4);
    }
    reader.read_bytes(0x10 + 3 + 0x40 + 0x100 + 0x10 + 3 * 8 + 0x20 + 4 * 4 + 2 + 4 + 0x40 + 0x20 + 4);
    reader.read_bytes(100 + 3 * 0x32 + 0x20 + 4 + 0xE0);
    const auto actions = read_size(reader);
    for (std::size_t i = 0; i < actions; ++i) {
        reader.read_bytes(5 * 2);
        reader.read_bytes(read_size(reader));
    }
    reader.read_bytes(4 + 0x120);
}

void skip_conversation(ByteReader& reader) {
    if (reader.read<std::int32_t>() == 0) {
        return;
    }
    reader.read_bytes(4 + 0x400 + 0x400);
    const auto questions = read_size(reader);
    for (std::size_t i = 0; i < questions; ++i) {
        reader.read_bytes(read_size(reader));
        reader.read_bytes(8 * 0x204);
    }
}

std::size_t read_event_queue(ByteReader& reader) {
    const auto first = reader.read<std::int32_t>();
    reader.read_bytes(4 + 0x100);
    const auto next = read_array<std::int16_t, event_queue>(reader);
    std::size_t queued = 0;
    for (std::int32_t event = first; event != no_event; event = next[static_cast<std::size_t>(event)]) {
        if (event < 0 || std::cmp_greater_equal(event, event_queue) || queued == event_queue ||
            reader.read<std::int32_t>() != event) {
            throw FormatError("saved segment with a broken queue of events");
        }
        reader.read_bytes(0x1C + 4);
        ++queued;
    }
    return queued;
}

SavedGame::Segment read_segment(std::span<const std::byte> file, std::int32_t number, const Layout& layout) {
    ByteReader reader(file);
    const auto header = read_array<std::int32_t, 27>(reader);
    const bool level = number >= layout.first_level;
    SavedGame::Segment segment{.number = number};

    require_position(reader, header[6]);
    if (level) {
        segment.objects = static_cast<std::size_t>(std::max(header[7], 0));
        skip_objects(reader, segment.objects);
        require_position(reader, header[8]);
        reader.read_bytes(4);
    }

    require_position(reader, header[12]);
    reader.read_bytes(4 + 0x80 + 0x80);
    if (level) {
        reader.read_bytes(4);
        segment.creatures = static_cast<std::size_t>(std::max(header[13], 0));
        for (std::size_t i = 0; i < segment.creatures; ++i) {
            skip_creature(reader, layout);
        }
    }

    require_position(reader, header[10]);
    if (level) {
        segment.scripts = read_size(reader);
        reader.read_bytes(0x200);
        for (std::size_t i = 0; i < segment.scripts; ++i) {
            if (std::cmp_not_equal(reader.read<std::int32_t>(), i)) {
                throw FormatError("saved segment with its scripts out of order");
            }
            skip_script(reader, layout);
        }
    }

    require_position(reader, header[26]);
    if (level) {
        skip_conversation(reader);
    }

    segment.doors = read_records(reader, header[4], header[5], 0x14);
    segment.used_switches = read_records(reader, header[0], header[1], 8);
    segment.used_traps = read_records(reader, header[2], header[3], 8);
    segment.triggers = read_table(reader, header[16], header[17], 2 + 3 + 0x80);
    segment.areas = read_table(reader, header[18], header[19], 2 + 3);
    segment.specials = read_table(reader, header[20], header[21], 2 + 3);
    segment.switches = read_table(reader, header[22], header[23], 2 + 3 + 2);
    segment.traps = read_table(reader, header[24], header[25], 4 + 4 + 2 + 2 + 2 + 6);

    require_position(reader, header[14]);
    if (reader.read<std::int32_t>() != number) {
        throw FormatError("saved segment has the number of another");
    }
    reader.read_bytes(5 * 4 + 0x40 + 4 + 0x400 + 0x20 + 0x900);
    if (level) {
        reader.read_bytes(4 + 0x400 + 0x400);
    }
    segment.queued_events = read_event_queue(reader);
    require_all_read(reader);
    return segment;
}

void read_archive(std::span<const std::byte> file, const Layout& layout, SavedGame& game) {
    ByteReader reader(file);
    ByteReader header(reader.read_bytes(layout.archive_header));
    if (release_of(header.read<std::int32_t>()) != game.release) {
        throw FormatError("saved game with the archive of another release");
    }
    header.read_bytes(2 * 4);
    const auto maps_offset = header.read<std::int32_t>();
    const auto roster_offset = header.read<std::int32_t>();
    const auto roster_size = header.read<std::int32_t>();
    const auto world_offset = header.read<std::int32_t>();
    const auto world_size = header.read<std::int32_t>();
    const auto segment_kept = read_array<std::int32_t, SavedGame::segments>(header);
    const auto segment_offsets = read_array<std::int32_t, SavedGame::segments>(header);
    const auto segment_sizes = read_array<std::int32_t, SavedGame::segments>(header);

    const auto part = [&](std::int32_t offset, std::int32_t size) {
        require_position(reader, offset);
        if (size < 0) {
            throw FormatError("saved game with a negative size");
        }
        return reader.read_bytes(static_cast<std::size_t>(size));
    };

    part(world_offset, world_size);
    for (std::size_t file_entry = 0; file_entry < layout.terrain_files * 4; file_entry += 4) {
        if (read_at<std::int32_t>(header, 0x320 + file_entry) != 0) {
            const auto offset = read_at<std::int32_t>(header, layout.terrain_offsets + file_entry);
            part(offset, read_at<std::int32_t>(header, layout.terrain_sizes + file_entry));
        }
    }
    for (std::size_t i = 0; i < SavedGame::segments; ++i) {
        if (segment_kept[i] != 0) {
            game.visited.push_back(
                read_segment(part(segment_offsets[i], segment_sizes[i]), static_cast<std::int32_t>(i), layout));
        }
    }

    require_position(reader, maps_offset);
    const auto maps = read_size(reader);
    for (std::size_t i = 0; i < maps; ++i) {
        game.fog_maps.push_back({.name = {}, .size = read_size(reader)});
    }
    for (auto& map : game.fog_maps) {
        map.name = c_string(reader.read_bytes(0x20));
        reader.read_bytes(map.size);
    }

    part(roster_offset, roster_size);
    require_all_read(reader);
}

Image read_screenshot(ByteReader& reader, std::size_t bytes_per_pixel) {
    Image image;
    image.width = reader.read<std::uint32_t>();
    image.height = reader.read<std::uint32_t>();
    if (image.width > Image::max_dimension || image.height > Image::max_dimension) {
        throw FormatError("saved game with a screenshot that is too large");
    }
    const auto pixels = std::size_t{image.width} * image.height;
    ByteReader source(reader.read_bytes(pixels * bytes_per_pixel));
    image.rgba.reserve(pixels * 4);
    for (std::size_t i = 0; i < pixels; ++i) {
        std::array<std::uint8_t, 3> colour{};
        if (bytes_per_pixel == 2) {
            colour = rgb565_to_rgb888(source.read<std::uint16_t>());
        } else {
            const auto value = source.read<std::uint32_t>();
            colour = {static_cast<std::uint8_t>(value >> 16), static_cast<std::uint8_t>(value >> 8),
                      static_cast<std::uint8_t>(value)};
        }
        for (const auto channel : colour) {
            image.rgba.push_back(std::byte{channel});
        }
        image.rgba.push_back(std::byte{255});
    }
    return image;
}

SavedGame::Member read_sheet(std::span<const std::byte> bytes, const Layout& layout, SavedGame::Release release) {
    ByteReader sheet(bytes);
    SavedGame::Member member;
    member.name = c_string(sheet.slice(0x08, 0x20));
    member.gender = read_at<std::int16_t>(sheet, 0x28);
    member.race = read_at<std::int16_t>(sheet, 0x2A);
    sheet.seek(0x2E);
    member.classes = read_array<std::int8_t, 5>(sheet);
    member.hand = read_at<std::uint8_t>(sheet, 0x3D);
    member.skin = sheet.read<std::uint8_t>();
    member.hair_style = sheet.read<std::uint8_t>();
    member.hair_colour = sheet.read<std::uint8_t>();
    member.condition = read_at<std::int16_t>(sheet, 0x41);
    for (auto& attribute : member.attributes) {
        attribute.in_use = sheet.read<std::int16_t>();
        attribute.without_gear = sheet.read<std::int16_t>();
    }
    member.hit_points = sheet.read<std::int16_t>();
    member.max_hit_points = sheet.read<std::int16_t>();
    if (release == SavedGame::Release::Steam) {
        member.mana = sheet.read<std::int16_t>();
        member.max_mana = sheet.read<std::int16_t>();
        member.banked_experience = read_at<std::int32_t>(sheet, 0xC3);
        member.attribute_points = read_at<std::int32_t>(sheet, 0xCB);
        sheet.seek(0x550E);
        for (auto& slot : member.quick_slots) {
            const bool is_filled = sheet.read<std::int32_t>() == 1;
            sheet.read_bytes(4);
            const auto item = sheet.read<std::int32_t>();
            slot = is_filled ? item : 0;
        }
    } else {
        sheet.seek(0x7C8);
        for (auto* fatigue : {&member.repair_fatigue, &member.identify_fatigue}) {
            fatigue->points = sheet.read<std::int32_t>();
            fatigue->clock_ms = sheet.read<std::int32_t>();
        }
    }
    member.gold = read_at<std::int32_t>(sheet, layout.sheet.gold);
    member.experience = read_at<std::int32_t>(sheet, layout.sheet.experience);
    member.skill_points = read_at<std::int32_t>(sheet, layout.sheet.skill_points);
    member.level = read_at<std::int16_t>(sheet, layout.sheet.level);
    member.relic_awards = read_at<std::int32_t>(sheet, layout.sheet.relic_awards);
    sheet.seek(layout.sheet.skills);
    for (auto& skill : member.skills) {
        skill.level = sheet.read<std::int32_t>();
        skill.skill_experience = sheet.read<std::int32_t>();
    }
    for (std::size_t place = 0; place < layout.sheet.pack_places; ++place) {
        const auto start = layout.sheet.pack + place * layout.item_size;
        SavedGame::Item item{.place = place, .number = read_at<std::int16_t>(sheet, start)};
        if (item.number == 0) {
            continue;
        }
        item.flags = sheet.read<std::uint16_t>();
        item.condition = sheet.read<std::int32_t>();
        item.count = sheet.read<std::int32_t>();
        item.clock = sheet.read<float>();
        if (release == SavedGame::Release::Steam) {
            item.cooldown_ms = read_at<std::int32_t>(sheet, start + 0x14);
            item.quality = read_at<std::int16_t>(sheet, start + 0x18);
            item.grade = sheet.read<std::int16_t>();
            for (auto& bonus : item.bonuses) {
                bonus.kind = sheet.read<std::int16_t>();
            }
            for (auto& bonus : item.bonuses) {
                bonus.amount = sheet.read<std::int16_t>();
            }
        }
        member.items.push_back(item);
    }
    return member;
}

SavedGame::Member read_member(ByteReader& reader, const Layout& layout, SavedGame::Release release) {
    auto member = read_sheet(reader.read_bytes(layout.sheet_size), layout, release);
    member.position = read_vec3(reader);
    member.heading = read_vec3(reader).y;
    reader.read_bytes(layout.statuses + 4 + 2 + 4 + 12 + 8 + 4 + 4);
    reader.read_bytes(layout.creature_body);
    reader.read_bytes(12 + 4 + 7 * 4 + 1 + 2);
    skip_path(reader);
    reader.read_bytes(2 + 2 + 4 + 12 + 4);
    return member;
}

} // namespace

SavedGame SavedGame::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    SavedGame game;
    game.version = reader.read<std::int32_t>();
    game.release = release_of(game.version);
    const auto& layout = game.release == Release::Collectors ? collectors : steam;

    reader.read_bytes(2 * 4);
    const auto listing_offset = reader.read<std::int32_t>();
    const auto state_offset = reader.read<std::int32_t>();
    reader.read_bytes(2 * 4);
    const auto archive_offset = reader.read<std::int32_t>();
    const auto archive_size = read_size(reader);
    const auto member_kept = read_array<std::int32_t, party_size>(reader);
    const auto member_offsets = read_array<std::int32_t, party_size>(reader);

    require_position(reader, listing_offset);
    game.title = c_string(reader.read_bytes(0x50));
    game.date = c_string(reader.read_bytes(0x40));
    game.network_game = reader.read<std::int32_t>() != 0;
    const auto listed = read_size(reader);
    for (std::size_t i = 0; i < listed; ++i) {
        Listed& member = game.listed.emplace_back();
        member.name = c_string(reader.read_bytes(0x20));
        member.slot = reader.read<std::int32_t>();
        member.level = reader.read<std::int32_t>();
        member.race = reader.read<std::int32_t>();
        member.gender = reader.read<std::int32_t>();
        member.condition = reader.read<std::int32_t>();
    }
    game.screenshot = read_screenshot(reader, layout.bytes_per_pixel);

    require_position(reader, archive_offset);
    read_archive(reader.read_bytes(archive_size), layout, game);

    require_position(reader, state_offset);
    game.segment = reader.read<std::int32_t>();
    game.position = read_vec3(reader);
    reader.read_bytes(4 + 8 * per_member);
    if (game.release == Release::Collectors) {
        for (auto& key : game.quick_keys) {
            key.place = reader.read<std::int16_t>();
            key.item = reader.read<std::int16_t>();
        }
    }
    reader.read_bytes(3 * per_member + 4);
    game.played = reader.read<std::int32_t>();
    reader.read_bytes(4 + party_size * 12 + 4 + 5 * per_member + party_size * 12 + 4);
    game.clock = reader.read<std::int32_t>();
    reader.read_bytes(4);
    game.character_conditions = read_array<std::int16_t, characters>(reader);
    game.character_bits = read_array<std::uint32_t, characters>(reader);
    const auto flags = reader.read_bytes(segments * flags_per_segment);
    game.flags.assign(flags.begin(), flags.end());
    game.timers_ms = read_array<std::int32_t, 32>(reader);
    game.global_flags = read_array<std::int32_t, 256>(reader);
    reader.read_bytes(encounter_places * 0x28 + 0x100 + 0x300 + per_member + party_size * 12);
    game.fountains = read_size(reader);
    for (std::size_t i = 0; i < game.fountains; ++i) {
        reader.read_bytes(0x20);
    }

    for (std::size_t slot = 0; slot < party_size; ++slot) {
        if (member_kept[slot] != 0) {
            require_position(reader, member_offsets[slot]);
            auto& member = game.members.emplace_back(read_member(reader, layout, game.release));
            member.slot = static_cast<std::int32_t>(slot);
            if (game.version == version_without_quick_slots) {
                member.banked_experience = 0;
                member.quick_slots = {};
            }
        }
    }
    require_all_read(reader);
    return game;
}

} // namespace odl::formats
