#include "engine/data/sky_model_table.h"

#include "engine/data/imported_file.h"
#include "engine/data/model_table.h"

#include <algorithm>
#include <cstdint>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'Y'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;

void require_valid(const SkyModelTable& table) {
    if (table.files.size() % SkyModelTable::weathers != 0 || table.skies() > SkyModelTable::max_skies) {
        throw FormatError("sky models: not a model for each weather under a number of skies");
    }
    if (!std::all_of(table.files.begin(), table.files.end(), ModelTable::valid_file)) {
        throw FormatError("sky models: a file name that makes no sense");
    }
}

} // namespace

const std::string& SkyModelTable::file(std::size_t sky, std::size_t weather) const {
    if (sky >= skies() || weather >= weathers) {
        throw FormatError("sky models: no such sky or weather");
    }
    return files[sky * weathers + weather];
}

SkyModelTable SkyModelTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    SkyModelTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "sky models");
    const auto skies = reader.read<std::uint32_t>();
    if (skies > max_skies) {
        throw FormatError("sky models: too many skies");
    }
    table.files.resize(skies * weathers);
    for (auto& name : table.files) {
        name = read_text(reader);
    }
    if (!reader.at_end()) {
        throw FormatError("sky models: more data than the names take");
    }
    require_valid(table);
    return table;
}

std::vector<std::byte> SkyModelTable::serialize() const {
    require_valid(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, skies(), 4);
    for (const auto& name : files) {
        append_text(file, name);
    }
    return file;
}

} // namespace odl::data
