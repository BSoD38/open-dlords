#include "engine/data/model_table.h"

#include "engine/data/imported_file.h"
#include "engine/data/model_file.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'M'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 2;

void require_whole(const ModelTable& table) {
    if (table.models.size() > ModelTable::max_models) {
        throw FormatError("model table: too many models");
    }
    if (!std::all_of(table.models.begin(), table.models.end(), ModelTable::valid_model)) {
        throw FormatError("model table: a model that makes no sense");
    }
}

} // namespace

const Model& ModelTable::model(std::size_t number) const {
    if (number >= models.size()) {
        throw FormatError("model table: no such model");
    }
    return models[number];
}

// Nothing that leads out of the folder the file is looked up in.
bool ModelTable::valid_file(std::string_view name) {
    const bool plain = std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
    });
    return !name.empty() && name.size() <= max_file_length && plain && name.front() != '.' &&
           name.find("..") == std::string_view::npos;
}

std::string ModelTable::opened_file(std::string_view name) {
    constexpr std::string_view extension = ".gr2";
    std::string opened(name);
    const bool is_granny2 =
        name.size() >= extension.size() &&
        std::equal(extension.begin(), extension.end(), name.end() - static_cast<std::ptrdiff_t>(extension.size()),
                   [](char wanted, char c) { return wanted == (c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); });
    if (!is_granny2 && !opened.empty()) {
        opened.back() = '2';
    }
    return opened;
}

bool ModelTable::valid_model(const Model& model) {
    const bool exists = !model.file.empty();
    const bool has_parts = !model.animations.empty() || model.leaves || model.second_leaves;
    const auto factors = {model.light.diffuse, model.light.specular, model.light.ambient};
    return (exists ? valid_file(model.file) : !has_parts) && std::isfinite(model.scale) && model.scale > 0.0F &&
           std::all_of(factors.begin(), factors.end(),
                       [](float factor) { return std::isfinite(factor) && factor >= 0.0F; }) &&
           model.animations.size() <= 255 && (model.leaves || !model.second_leaves) &&
           std::all_of(model.animations.begin(), model.animations.end(),
                       [](const Model::Animation& animation) { return valid_file(animation.file); });
}

ModelTable ModelTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    ModelTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "model table");
    const auto count = reader.read<std::uint32_t>();
    if (count > max_models) {
        throw FormatError("model table: too many models");
    }
    table.models.resize(count);
    for (auto& model : table.models) {
        model = read_model(reader, "model table");
        model.light.diffuse = reader.read<float>();
        model.light.specular = reader.read<float>();
        model.light.ambient = reader.read<float>();
    }
    if (!reader.at_end()) {
        throw FormatError("model table: more data than the models take");
    }
    require_whole(table);
    return table;
}

std::vector<std::byte> ModelTable::serialize() const {
    require_whole(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, models.size(), 4);
    for (const auto& model : models) {
        append_model(file, model);
        for (const float factor : {model.light.diffuse, model.light.specular, model.light.ambient}) {
            append(file, std::bit_cast<std::uint32_t>(factor), 4);
        }
    }
    return file;
}

} // namespace odl::data
