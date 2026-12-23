#include "odl/data/prop_light_table.h"

#include "imported_file.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'P'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 2;

bool valid_bone(std::string_view name) {
    return name.size() <= PropLightTable::max_bone_length &&
           std::all_of(name.begin(), name.end(), [](char c) { return c > ' ' && c <= '~'; });
}

void require_whole(const PropLightTable& table) {
    if (table.lights.size() > PropLightTable::max_lights) {
        throw FormatError("prop lights: too many lights");
    }
    if (!std::all_of(table.lights.begin(), table.lights.end(), PropLightTable::valid_light)) {
        throw FormatError("prop lights: a light that makes no sense");
    }
    const auto by_kind = [](const PropLight& a, const PropLight& b) { return a.kind < b.kind; };
    if (!std::is_sorted(table.lights.begin(), table.lights.end(), by_kind)) {
        throw FormatError("prop lights: the lights are not in the order of their kinds");
    }
}

bool read_flag(ByteReader& reader) {
    const auto flag = reader.read<std::uint8_t>();
    if (flag > 1) {
        throw FormatError("prop lights: a light that makes no sense");
    }
    return flag == 1;
}

void append_number(std::vector<std::byte>& file, float number) {
    append(file, std::bit_cast<std::uint32_t>(number), 4);
}

} // namespace

std::vector<PropLight> PropLightTable::of(std::uint16_t kind, bool has_emitter) const {
    std::vector<PropLight> found;
    for (const auto& light : lights) {
        if (light.kind == kind && (has_emitter || !light.with_emitter)) {
            found.push_back(light);
        }
    }
    return found;
}

bool PropLightTable::valid_light(const PropLight& light) {
    const auto numbers = {light.of_bone, light.of_prop, light.offset.x, light.offset.y, light.offset.z,
                          light.rise_by_height, light.ahead, light.aside, light.range};
    return valid_bone(light.bone) && (!light.bone.empty() || light.of_bone == 0.0F) &&
           std::all_of(numbers.begin(), numbers.end(), [](float number) { return std::isfinite(number); }) &&
           light.range >= 0.0F;
}

PropLightTable PropLightTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    PropLightTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "prop lights");
    const auto count = reader.read<std::uint32_t>();
    if (count > max_lights) {
        throw FormatError("prop lights: too many lights");
    }
    table.lights.resize(count);
    for (auto& light : table.lights) {
        light.kind = reader.read<std::uint16_t>();
        light.with_emitter = read_flag(reader);
        light.bone = read_text(reader);
        light.of_bone = reader.read<float>();
        light.of_prop = reader.read<float>();
        light.offset.x = reader.read<float>();
        light.offset.y = reader.read<float>();
        light.offset.z = reader.read<float>();
        light.rise_by_height = reader.read<float>();
        light.ahead = reader.read<float>();
        light.aside = reader.read<float>();
        for (auto& channel : light.colour) {
            channel = reader.read<std::uint8_t>();
        }
        light.range = reader.read<float>();
        light.on_walls = read_flag(reader);
    }
    if (!reader.at_end()) {
        throw FormatError("prop lights: more data than the lights take");
    }
    require_whole(table);
    return table;
}

std::vector<std::byte> PropLightTable::serialize() const {
    require_whole(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, lights.size(), 4);
    for (const auto& light : lights) {
        append(file, light.kind, 2);
        append(file, light.with_emitter ? 1 : 0, 1);
        append_text(file, light.bone);
        append_number(file, light.of_bone);
        append_number(file, light.of_prop);
        append_number(file, light.offset.x);
        append_number(file, light.offset.y);
        append_number(file, light.offset.z);
        append_number(file, light.rise_by_height);
        append_number(file, light.ahead);
        append_number(file, light.aside);
        for (const auto channel : light.colour) {
            append(file, channel, 1);
        }
        append_number(file, light.range);
        append(file, light.on_walls ? 1 : 0, 1);
    }
    return file;
}

} // namespace odl::data
