#include "engine/data/prop_light_table.h"

#include "engine/data/imported_file.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'P'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 5;
constexpr std::uint16_t no_texture = 0xFFFF;

bool holds(const std::vector<std::uint16_t>& rising, std::uint16_t kind) {
    return std::binary_search(rising.begin(), rising.end(), kind);
}

bool valid_bone(std::string_view name) {
    return name.size() <= PropLightTable::max_bone_length &&
           std::all_of(name.begin(), name.end(), [](char c) { return c > ' ' && c <= '~'; });
}

bool valid_anchor(const PropAnchor& anchor) {
    const auto numbers = {anchor.of_bone, anchor.of_prop, anchor.offset.x, anchor.offset.y, anchor.offset.z,
                          anchor.rise_by_height, anchor.ahead, anchor.aside};
    return valid_bone(anchor.bone) && (!anchor.bone.empty() || anchor.of_bone == 0.0F) &&
           std::all_of(numbers.begin(), numbers.end(), [](float number) { return std::isfinite(number); });
}

bool valid_setup(const PropEmitterSetup& setup) {
    return setup.scale > 0.0F && setup.scale <= PropLightTable::max_emitter_scale &&
           std::none_of(setup.textures.begin(), setup.textures.end(),
                        [](const auto& texture) { return texture == no_texture; });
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
    if (!PropLightTable::valid_factors(table.usual)) {
        throw FormatError("prop lights: light factors that make no sense");
    }
    for (const auto* kinds : {&table.lit_by_their_models, &table.without_specular,
                              &table.outdoors_lit_by_their_models, &table.outdoors_without_highlight}) {
        if (kinds->size() > PropLightTable::max_kinds) {
            throw FormatError("prop lights: too many kinds");
        }
        if (std::adjacent_find(kinds->begin(), kinds->end(), std::greater_equal<>()) != kinds->end()) {
            throw FormatError("prop lights: the kinds are not in ascending order");
        }
    }
    const auto in_both = [](const std::vector<std::uint16_t>& some, const std::vector<std::uint16_t>& others) {
        return std::any_of(some.begin(), some.end(), [&](std::uint16_t kind) { return holds(others, kind); });
    };
    if (in_both(table.without_specular, table.lit_by_their_models) ||
        in_both(table.outdoors_without_highlight, table.outdoors_lit_by_their_models)) {
        throw FormatError("prop lights: a kind that is lit in two ways");
    }
    const auto& anchors = table.emitter_anchors;
    const auto not_after = [](const PropAnchor& a, const PropAnchor& b) { return a.kind >= b.kind; };
    if (anchors.size() > PropLightTable::max_kinds || !std::all_of(anchors.begin(), anchors.end(), valid_anchor) ||
        std::adjacent_find(anchors.begin(), anchors.end(), not_after) != anchors.end()) {
        throw FormatError("prop lights: the places of the emitters make no sense");
    }
    if (table.emitter_setups.size() > PropLightTable::max_emitter_setups ||
        !std::all_of(table.emitter_setups.begin(), table.emitter_setups.end(), valid_setup)) {
        throw FormatError("prop lights: an emitter that makes no sense");
    }
}

LightFactors factors_by(const PropLightTable& table, const std::vector<std::uint16_t>& by_their_models,
                        const std::vector<std::uint16_t>& unlit_highlight, std::uint16_t kind, const Model& model) {
    if (holds(by_their_models, kind)) {
        return model.light;
    }
    LightFactors factors = table.usual;
    if (holds(unlit_highlight, kind)) {
        factors.specular = 0.0F;
    }
    return factors;
}

std::vector<std::uint16_t> read_kinds(ByteReader& reader) {
    const auto count = reader.read<std::uint32_t>();
    if (count > PropLightTable::max_kinds) {
        throw FormatError("prop lights: too many kinds");
    }
    std::vector<std::uint16_t> kinds(count);
    for (auto& kind : kinds) {
        kind = reader.read<std::uint16_t>();
    }
    return kinds;
}

void append_kinds(std::vector<std::byte>& file, const std::vector<std::uint16_t>& kinds) {
    append(file, kinds.size(), 4);
    for (const auto kind : kinds) {
        append(file, kind, 2);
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

PropAnchor read_anchor(ByteReader& reader) {
    PropAnchor anchor;
    anchor.kind = reader.read<std::uint16_t>();
    anchor.bone = read_text(reader);
    anchor.of_bone = reader.read<float>();
    anchor.of_prop = reader.read<float>();
    anchor.offset.x = reader.read<float>();
    anchor.offset.y = reader.read<float>();
    anchor.offset.z = reader.read<float>();
    anchor.rise_by_height = reader.read<float>();
    anchor.ahead = reader.read<float>();
    anchor.aside = reader.read<float>();
    return anchor;
}

void append_anchor(std::vector<std::byte>& file, const PropAnchor& anchor) {
    append(file, anchor.kind, 2);
    append_text(file, anchor.bone);
    for (const float number : {anchor.of_bone, anchor.of_prop, anchor.offset.x, anchor.offset.y, anchor.offset.z,
                               anchor.rise_by_height, anchor.ahead, anchor.aside}) {
        append_number(file, number);
    }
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

LightFactors PropLightTable::factors_of(std::uint16_t kind, const Model& model) const {
    return factors_by(*this, lit_by_their_models, without_specular, kind, model);
}

LightFactors PropLightTable::outdoor_factors_of(std::uint16_t kind, const Model& model) const {
    return factors_by(*this, outdoors_lit_by_their_models, outdoors_without_highlight, kind, model);
}

PropAnchor PropLightTable::emitter_anchor(std::uint16_t kind) const {
    const auto found = std::find_if(emitter_anchors.begin(), emitter_anchors.end(),
                                    [&](const PropAnchor& anchor) { return anchor.kind == kind; });
    if (found != emitter_anchors.end()) {
        return *found;
    }
    PropAnchor at_the_prop;
    at_the_prop.kind = kind;
    at_the_prop.of_prop = 1.0F;
    return at_the_prop;
}

std::optional<PropEmitterSetup> PropLightTable::emitter_setup(int number) const {
    if (number < 1 || static_cast<std::size_t>(number) > emitter_setups.size()) {
        return std::nullopt;
    }
    return emitter_setups[static_cast<std::size_t>(number) - 1];
}

bool PropLightTable::valid_light(const PropLight& light) {
    return valid_anchor(light) && std::isfinite(light.range) && light.range >= 0.0F;
}

bool PropLightTable::valid_factors(const LightFactors& factors) {
    const auto numbers = {factors.diffuse, factors.specular, factors.ambient};
    return std::all_of(numbers.begin(), numbers.end(),
                       [](float number) { return std::isfinite(number) && number >= 0.0F; });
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
        static_cast<PropAnchor&>(light) = read_anchor(reader);
        light.with_emitter = read_flag(reader);
        for (auto& channel : light.colour) {
            channel = reader.read<std::uint8_t>();
        }
        light.range = reader.read<float>();
        light.on_walls = read_flag(reader);
    }
    table.usual.diffuse = reader.read<float>();
    table.usual.specular = reader.read<float>();
    table.usual.ambient = reader.read<float>();
    table.lit_by_their_models = read_kinds(reader);
    table.without_specular = read_kinds(reader);
    table.outdoors_lit_by_their_models = read_kinds(reader);
    table.outdoors_without_highlight = read_kinds(reader);
    const auto anchors = reader.read<std::uint32_t>();
    if (anchors > max_kinds) {
        throw FormatError("prop lights: the places of the emitters make no sense");
    }
    table.emitter_anchors.resize(anchors);
    for (auto& anchor : table.emitter_anchors) {
        anchor = read_anchor(reader);
    }
    const auto setups = reader.read<std::uint32_t>();
    if (setups > max_emitter_setups) {
        throw FormatError("prop lights: an emitter that makes no sense");
    }
    table.emitter_setups.resize(setups);
    for (auto& setup : table.emitter_setups) {
        setup.kind = reader.read<std::uint16_t>();
        setup.scale = reader.read<float>();
        for (auto& texture : setup.textures) {
            const auto number = reader.read<std::uint16_t>();
            texture = number == no_texture ? std::nullopt : std::optional(number);
        }
    }
    if (!reader.at_end()) {
        throw FormatError("prop lights: more data than the lights, the kinds and the emitters take");
    }
    require_whole(table);
    return table;
}

std::vector<std::byte> PropLightTable::serialize() const {
    require_whole(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, lights.size(), 4);
    for (const auto& light : lights) {
        append_anchor(file, light);
        append(file, light.with_emitter ? 1 : 0, 1);
        for (const auto channel : light.colour) {
            append(file, channel, 1);
        }
        append_number(file, light.range);
        append(file, light.on_walls ? 1 : 0, 1);
    }
    append_number(file, usual.diffuse);
    append_number(file, usual.specular);
    append_number(file, usual.ambient);
    append_kinds(file, lit_by_their_models);
    append_kinds(file, without_specular);
    append_kinds(file, outdoors_lit_by_their_models);
    append_kinds(file, outdoors_without_highlight);
    append(file, emitter_anchors.size(), 4);
    for (const auto& anchor : emitter_anchors) {
        append_anchor(file, anchor);
    }
    append(file, emitter_setups.size(), 4);
    for (const auto& setup : emitter_setups) {
        append(file, setup.kind, 2);
        append_number(file, setup.scale);
        for (const auto& texture : setup.textures) {
            append(file, texture.value_or(no_texture), 2);
        }
    }
    return file;
}

} // namespace odl::data
