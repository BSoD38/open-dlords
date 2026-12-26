#include "engine/data/effect_table.h"

#include "engine/data/imported_file.h"
#include "engine/data/model_file.h"

#include <algorithm>
#include <cmath>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'E'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 2;
constexpr std::uint16_t none = 0xFFFF;

bool is_name_character(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

bool is_name(std::string_view text) {
    return !text.empty() && std::all_of(text.begin(), text.end(), is_name_character);
}

bool within_limits(const EmitterKind& kind) {
    const std::array numbers{kind.spread, kind.jitter, kind.speed, kind.speed_range, kind.size, kind.size_range};
    return kind.max_particles <= EmitterKind::most_particles && kind.interval >= EmitterKind::shortest_interval &&
           kind.interval <= EmitterKind::longest_interval &&
           std::all_of(numbers.begin(), numbers.end(), [](std::int32_t number) {
               return number >= -EmitterKind::largest_number && number <= EmitterKind::largest_number;
           });
}

void require_whole(const EffectTable& table) {
    if (table.textures.size() > EffectTable::max_textures || table.emitters.size() > EffectTable::max_emitters ||
        table.models.size() > EffectTable::max_models) {
        throw FormatError("effects: too many textures, kinds of emitter or models");
    }
    if (!std::all_of(table.models.begin(), table.models.end(), ModelTable::valid_model)) {
        throw FormatError("effects: a model that makes no sense");
    }
    for (const auto& path : table.textures) {
        if (!path.empty() && !EffectTable::valid_texture(path)) {
            throw FormatError("effects: a texture whose path makes no sense");
        }
    }
    for (const auto& kind : table.emitters) {
        const std::array numbers{kind.direction[0], kind.direction[1],     kind.direction[2],
                                 kind.seconds,      kind.gravity,          kind.interval,
                                 kind.phase_seconds[0], kind.phase_seconds[1], kind.phase_seconds[2]};
        if (!std::all_of(numbers.begin(), numbers.end(), [](float number) { return std::isfinite(number); })) {
            throw FormatError("effects: a kind of emitter with a number that is not finite");
        }
        if (!within_limits(kind)) {
            throw FormatError("effects: a kind of emitter with a number past the limits");
        }
        if (kind.textures.size() > EmitterKind::max_textures ||
            std::any_of(kind.textures.begin(), kind.textures.end(),
                        [&](std::uint16_t texture) { return texture >= table.textures.size(); }) ||
            (kind.next && *kind.next >= table.emitters.size())) {
            throw FormatError("effects: a kind of emitter with a texture or a next kind that the table lacks");
        }
    }
}

} // namespace

bool EffectTable::valid_texture(std::string_view path) {
    const auto slash = path.find('/');
    if (slash == std::string_view::npos || path.size() < slash + 6 || path.size() > max_path) {
        return false;
    }
    const auto extension = path.substr(path.size() - 4);
    return is_name(path.substr(0, slash)) && is_name(path.substr(slash + 1, path.size() - slash - 5)) &&
           (extension == ".al8" || extension == ".al4");
}

EffectTable EffectTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    EffectTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "effects");
    const auto textures = reader.read<std::uint32_t>();
    const auto emitters = reader.read<std::uint32_t>();
    const auto models = reader.read<std::uint32_t>();
    if (textures > max_textures || emitters > max_emitters || models > max_models) {
        throw FormatError("effects: too many textures, kinds of emitter or models");
    }
    table.textures.resize(textures);
    for (auto& path : table.textures) {
        path = read_text(reader);
    }
    table.emitters.resize(emitters);
    for (auto& kind : table.emitters) {
        kind.flags = reader.read<std::uint32_t>();
        kind.max_particles = reader.read<std::uint32_t>();
        for (auto& number : kind.direction) {
            number = reader.read<float>();
        }
        kind.spread = reader.read<std::int32_t>();
        kind.jitter = reader.read<std::int32_t>();
        kind.seconds = reader.read<float>();
        kind.gravity = reader.read<float>();
        kind.interval = reader.read<float>();
        for (auto& seconds : kind.phase_seconds) {
            seconds = reader.read<float>();
        }
        kind.speed = reader.read<std::int32_t>();
        kind.speed_range = reader.read<std::int32_t>();
        kind.size = reader.read<std::int32_t>();
        kind.size_range = reader.read<std::int32_t>();
        if (const auto next = reader.read<std::uint16_t>(); next != none) {
            kind.next = next;
        }
        const auto blend = reader.read<std::uint8_t>();
        if (blend > static_cast<std::uint8_t>(EmitterKind::Blend::Multiply)) {
            throw FormatError("effects: a kind of emitter that blends in a way the engine does not know");
        }
        kind.blend = static_cast<EmitterKind::Blend>(blend);
        const auto count = reader.read<std::uint8_t>();
        if (count > EmitterKind::max_textures) {
            throw FormatError("effects: a kind of emitter with too many textures");
        }
        kind.textures.resize(count);
        for (auto& texture : kind.textures) {
            texture = reader.read<std::uint16_t>();
        }
    }
    table.models.resize(models);
    for (auto& model : table.models) {
        model = read_model(reader, "effects");
    }
    if (!reader.at_end()) {
        throw FormatError("effects: more data than the table takes");
    }
    require_whole(table);
    return table;
}

std::vector<std::byte> EffectTable::serialize() const {
    require_whole(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, textures.size(), 4);
    append(file, emitters.size(), 4);
    append(file, models.size(), 4);
    for (const auto& path : textures) {
        append_text(file, path);
    }
    for (const auto& kind : emitters) {
        append(file, kind.flags, 4);
        append(file, kind.max_particles, 4);
        for (const auto number : kind.direction) {
            append_float(file, number);
        }
        append(file, static_cast<std::uint32_t>(kind.spread), 4);
        append(file, static_cast<std::uint32_t>(kind.jitter), 4);
        append_float(file, kind.seconds);
        append_float(file, kind.gravity);
        append_float(file, kind.interval);
        for (const auto seconds : kind.phase_seconds) {
            append_float(file, seconds);
        }
        append(file, static_cast<std::uint32_t>(kind.speed), 4);
        append(file, static_cast<std::uint32_t>(kind.speed_range), 4);
        append(file, static_cast<std::uint32_t>(kind.size), 4);
        append(file, static_cast<std::uint32_t>(kind.size_range), 4);
        append(file, kind.next.value_or(none), 2);
        append(file, static_cast<std::uint8_t>(kind.blend), 1);
        append(file, kind.textures.size(), 1);
        for (const auto texture : kind.textures) {
            append(file, texture, 2);
        }
    }
    for (const auto& model : models) {
        append_model(file, model);
    }
    return file;
}

} // namespace odl::data
