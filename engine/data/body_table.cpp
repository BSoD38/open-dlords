#include "engine/data/body_table.h"

#include "engine/data/imported_file.h"
#include "engine/data/model_file.h"

#include <algorithm>
#include <iterator>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'B'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;
constexpr std::uint8_t no_style = 0xFF;

bool in_order(const std::vector<Model::Animation>& animations) {
    return std::adjacent_find(animations.begin(), animations.end(), [](const Model::Animation& a, const Model::Animation& b) {
               return a.number >= b.number;
           }) == animations.end();
}

bool valid_style(const std::vector<Model::Animation>& animations) {
    return in_order(animations) && std::all_of(animations.begin(), animations.end(), [](const Model::Animation& animation) {
               return ModelTable::valid_file(animation.file);
           });
}

void require_whole(const BodyTable& table) {
    if (table.bodies.empty()) {
        throw FormatError("body table: no bodies");
    }
    if (table.bodies.size() > BodyTable::max_bodies) {
        throw FormatError("body table: too many bodies");
    }
    if (table.style_sets.size() > BodyTable::max_style_sets) {
        throw FormatError("body table: too many sets of styles");
    }
    const auto valid_body = [&](const Body& body) {
        return ModelTable::valid_model(body.model) && body.model.light == LightFactors{} &&
               in_order(body.model.animations) &&
               (!body.style || *body.style < BodyTable::style_count) && body.style_set < table.style_sets.size();
    };
    const auto valid_set = [](const BodyTable::StyleSet& set) { return std::all_of(set.begin(), set.end(), valid_style); };
    if (!std::all_of(table.bodies.begin(), table.bodies.end(), valid_body) ||
        !std::all_of(table.style_sets.begin(), table.style_sets.end(), valid_set)) {
        throw FormatError("body table: a body or a style that makes no sense");
    }
}

} // namespace

const Body& BodyTable::body(std::size_t number) const {
    if (bodies.empty()) {
        throw FormatError("body table: no bodies");
    }
    return bodies[number < bodies.size() ? number : 0];
}

std::vector<Model::Animation> BodyTable::animations(const Body& body, std::optional<std::uint8_t> style) const {
    if (!style) {
        return body.model.animations;
    }
    if (*style >= style_count || body.style_set >= style_sets.size()) {
        throw FormatError("body table: no such style");
    }
    const auto& added = style_sets[body.style_set][*style];
    std::vector<Model::Animation> merged;
    const auto by_number = [](const Model::Animation& a, const Model::Animation& b) { return a.number < b.number; };
    // Of two with the same number, set_union keeps the one of its first range.
    std::set_union(added.begin(), added.end(), body.model.animations.begin(), body.model.animations.end(),
                   std::back_inserter(merged), by_number);
    return merged;
}

BodyTable BodyTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    BodyTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "body table");
    const auto set_count = reader.read<std::uint32_t>();
    if (set_count > max_style_sets) {
        throw FormatError("body table: too many sets of styles");
    }
    table.style_sets.resize(set_count);
    for (auto& set : table.style_sets) {
        for (auto& style : set) {
            style = read_animations(reader);
        }
    }
    const auto count = reader.read<std::uint32_t>();
    if (count > max_bodies) {
        throw FormatError("body table: too many bodies");
    }
    table.bodies.resize(count);
    for (auto& body : table.bodies) {
        body.model = read_model(reader, "body table");
        if (const auto style = reader.read<std::uint8_t>(); style != no_style) {
            body.style = style;
        }
        body.style_set = reader.read<std::uint8_t>();
    }
    if (!reader.at_end()) {
        throw FormatError("body table: more data than the bodies take");
    }
    require_whole(table);
    return table;
}

std::vector<std::byte> BodyTable::serialize() const {
    require_whole(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, style_sets.size(), 4);
    for (const auto& set : style_sets) {
        for (const auto& style : set) {
            append_animations(file, style);
        }
    }
    append(file, bodies.size(), 4);
    for (const auto& body : bodies) {
        append_model(file, body.model);
        append(file, body.style.value_or(no_style), 1);
        append(file, body.style_set, 1);
    }
    return file;
}

} // namespace odl::data
