#include "odl/importer/import.h"

#include "odl/data/item_table.h"
#include "odl/formats/byte_reader.h"
#include "odl/formats/io.h"
#include "odl/importer/item_decoding.h"
#include "odl/importer/item_extraction.h"
#include "odl/importer/pe_image.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>

namespace fs = std::filesystem;

namespace odl::importer {

using formats::FormatError;

fs::path find_game_executable(const fs::path& game_dir) {
    for (const auto& entry : fs::directory_iterator(game_dir)) {
        auto name = entry.path().filename().string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (entry.is_regular_file() && (name == "dlords.exe" || name == "dlsteamedition.exe")) {
            return entry.path();
        }
    }
    throw FormatError("import: no game executable in " + game_dir.string());
}

void import_game(const fs::path& game_dir, const fs::path& output_dir) {
    auto executable = formats::read_file(find_game_executable(game_dir));
    const auto source = data::SourceId::of(executable);
    auto items = decode_item_table(extract_item_table(PeImage::parse(std::move(executable))));
    items.source = source;

    fs::create_directories(output_dir);
    formats::write_file(output_dir / data::ItemTable::file_name, items.serialize());
}

bool import_needed(const fs::path& game_dir, const fs::path& output_dir) {
    const auto items_path = output_dir / data::ItemTable::file_name;
    if (!fs::exists(items_path)) {
        return true;
    }
    const auto source = data::SourceId::of(formats::read_file(find_game_executable(game_dir)));
    try {
        return data::ItemTable::parse(formats::read_file(items_path)).source != source;
    } catch (const FormatError&) {
        return true;
    }
}

} // namespace odl::importer
