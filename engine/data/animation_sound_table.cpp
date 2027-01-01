#include "engine/data/animation_sound_table.h"

#include "engine/data/imported_file.h"

#include <algorithm>
#include <limits>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'J'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

void require_valid(const AnimationSoundTable& table) {
    if (table.body_types.size() > std::numeric_limits<std::uint16_t>::max()) {
        throw FormatError("animation sounds: too many body types");
    }
    const auto is_valid = [](const AnimationSoundTable::Track& track) {
        return track.size() <= AnimationSoundTable::max_cues &&
               std::ranges::all_of(track, [](const AnimationSoundTable::Cue& cue) {
                   return cue.sound != 0 && cue.dust <= AnimationSoundTable::max_dust;
               });
    };
    for (const auto& body_type : table.body_types) {
        if (!std::ranges::all_of(body_type.without_terrain, is_valid) ||
            !std::ranges::all_of(body_type.on_terrain, is_valid)) {
            throw FormatError("animation sounds: a track that makes no sense");
        }
    }
}

} // namespace

const AnimationSoundTable::Track& AnimationSoundTable::track(std::size_t body_type, std::size_t number,
                                                             bool on_terrain) const {
    static const Track none;
    if (body_type >= body_types.size() || number >= track_count) {
        return none;
    }
    const auto& cues = body_types[body_type];
    return (on_terrain ? cues.on_terrain : cues.without_terrain)[number];
}

AnimationSoundTable AnimationSoundTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    AnimationSoundTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "animation sounds");
    table.body_types.resize(reader.read<std::uint16_t>());
    for (auto& body_type : table.body_types) {
        for (auto* tracks : {&body_type.without_terrain, &body_type.on_terrain}) {
            for (auto& track : *tracks) {
                track.resize(reader.read<std::uint8_t>());
                for (auto& cue : track) {
                    cue.sound = reader.read<std::uint16_t>();
                    cue.frame = reader.read<std::uint16_t>();
                    cue.dust = reader.read<std::uint8_t>();
                }
            }
        }
    }
    if (!reader.at_end()) {
        throw FormatError("animation sounds: more data than the tracks take");
    }
    require_valid(table);
    return table;
}

std::vector<std::byte> AnimationSoundTable::serialize() const {
    require_valid(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, body_types.size(), 2);
    for (const auto& body_type : body_types) {
        for (const auto* tracks : {&body_type.without_terrain, &body_type.on_terrain}) {
            for (const auto& track : *tracks) {
                append(file, track.size(), 1);
                for (const auto& cue : track) {
                    append(file, cue.sound, 2);
                    append(file, cue.frame, 2);
                    append(file, cue.dust, 1);
                }
            }
        }
    }
    return file;
}

} // namespace odl::data
