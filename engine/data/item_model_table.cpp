#include "engine/data/item_model_table.h"

#include "engine/data/imported_file.h"
#include "engine/data/model_table.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'W'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

void require_whole(const ItemModelTable& table) {
    if (table.models.size() > ItemModelTable::max_models) {
        throw FormatError("item model table: too many models");
    }
    if (!std::all_of(table.models.begin(), table.models.end(), ItemModelTable::valid_model)) {
        throw FormatError("item model table: a model that makes no sense");
    }
}

} // namespace

const ItemModel* ItemModelTable::find(std::size_t number) const {
    return number != 0 && number < models.size() && !models[number].file.empty() ? &models[number] : nullptr;
}

bool ItemModelTable::valid_model(const ItemModel& model) {
    return std::isfinite(model.scale) &&
           (model.file.empty() ? model.scale >= 0.0F : ModelTable::valid_file(model.file) && model.scale > 0.0F);
}

ItemModelTable ItemModelTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    ItemModelTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "item model table");
    const auto count = reader.read<std::uint32_t>();
    if (count > max_models) {
        throw FormatError("item model table: too many models");
    }
    table.models.resize(count);
    for (auto& model : table.models) {
        model.file = read_text(reader);
        model.scale = reader.read<float>();
    }
    if (!reader.at_end()) {
        throw FormatError("item model table: more data than the models take");
    }
    require_whole(table);
    return table;
}

std::vector<std::byte> ItemModelTable::serialize() const {
    require_whole(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, models.size(), 4);
    for (const auto& model : models) {
        append_text(file, model.file);
        append(file, std::bit_cast<std::uint32_t>(model.scale), 4);
    }
    return file;
}

} // namespace odl::data
