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

void require_valid(const BodyTable& table) {
    if (table.body_types.empty()) {
        throw FormatError("body table: no body types");
    }
    if (table.body_types.size() > BodyTable::max_body_types) {
        throw FormatError("body table: too many body types");
    }
    if (table.style_sets.size() > BodyTable::max_style_sets) {
        throw FormatError("body table: too many sets of styles");
    }
    const auto valid_body_type = [&](const BodyType& body_type) {
        return ModelTable::valid_model(body_type.model) && body_type.model.light == LightFactors{} &&
               in_order(body_type.model.animations) &&
               (!body_type.style || *body_type.style < BodyTable::style_count) &&
               body_type.style_set < table.style_sets.size();
    };
    const auto valid_set = [](const BodyTable::StyleSet& set) { return std::all_of(set.begin(), set.end(), valid_style); };
    if (!std::all_of(table.body_types.begin(), table.body_types.end(), valid_body_type) ||
        !std::all_of(table.style_sets.begin(), table.style_sets.end(), valid_set)) {
        throw FormatError("body table: a body type or a style that makes no sense");
    }
}

} // namespace

const BodyType& BodyTable::body_type(std::size_t number) const {
    if (body_types.empty()) {
        throw FormatError("body table: no body types");
    }
    return body_types[number < body_types.size() ? number : 0];
}

std::vector<Model::Animation> BodyTable::animations(const BodyType& body_type,
                                                    std::optional<std::uint8_t> style) const {
    if (!style) {
        return body_type.model.animations;
    }
    if (*style >= style_count || body_type.style_set >= style_sets.size()) {
        throw FormatError("body table: no such style");
    }
    const auto& added = style_sets[body_type.style_set][*style];
    std::vector<Model::Animation> merged;
    const auto by_number = [](const Model::Animation& a, const Model::Animation& b) { return a.number < b.number; };
    // Of two with the same number, set_union keeps the one of its first range.
    std::set_union(added.begin(), added.end(), body_type.model.animations.begin(), body_type.model.animations.end(),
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
    if (count > max_body_types) {
        throw FormatError("body table: too many body types");
    }
    table.body_types.resize(count);
    for (auto& body_type : table.body_types) {
        body_type.model = read_model(reader, "body table");
        if (const auto style = reader.read<std::uint8_t>(); style != no_style) {
            body_type.style = style;
        }
        body_type.style_set = reader.read<std::uint8_t>();
    }
    if (!reader.at_end()) {
        throw FormatError("body table: more data than the body types take");
    }
    require_valid(table);
    return table;
}

std::vector<std::byte> BodyTable::serialize() const {
    require_valid(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, style_sets.size(), 4);
    for (const auto& set : style_sets) {
        for (const auto& style : set) {
            append_animations(file, style);
        }
    }
    append(file, body_types.size(), 4);
    for (const auto& body_type : body_types) {
        append_model(file, body_type.model);
        append(file, body_type.style.value_or(no_style), 1);
        append(file, body_type.style_set, 1);
    }
    return file;
}

} // namespace odl::data
