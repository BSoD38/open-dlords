#include "odl/importer/import.h"

#include "odl/data/item_table.h"
#include "odl/data/segment_table.h"
#include "odl/data/sprite_kind_table.h"
#include "odl/formats/byte_reader.h"
#include "odl/formats/io.h"
#include "odl/importer/item_decoding.h"
#include "odl/importer/item_extraction.h"
#include "odl/importer/pe_image.h"
#include "odl/importer/segment_extraction.h"
#include "odl/importer/sprite_extraction.h"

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
    const auto image = PeImage::parse(std::move(executable));
    auto items = decode_item_table(extract_item_table(image));
    items.source = source;
    auto segments = extract_segment_table(image);
    segments.source = source;
    auto sprites = extract_sprite_kinds(image);
    sprites.source = source;

    fs::create_directories(output_dir);
    formats::write_file(output_dir / data::ItemTable::file_name, items.serialize());
    formats::write_file(output_dir / data::SegmentTable::file_name, segments.serialize());
    formats::write_file(output_dir / data::SpriteKindTable::file_name, sprites.serialize());
}

bool import_needed(const fs::path& game_dir, const fs::path& output_dir) {
    const auto items_path = output_dir / data::ItemTable::file_name;
    const auto segments_path = output_dir / data::SegmentTable::file_name;
    const auto sprites_path = output_dir / data::SpriteKindTable::file_name;
    if (!fs::exists(items_path) || !fs::exists(segments_path) || !fs::exists(sprites_path)) {
        return true;
    }
    const auto source = data::SourceId::of(formats::read_file(find_game_executable(game_dir)));
    try {
        return data::ItemTable::parse(formats::read_file(items_path)).source != source ||
               data::SegmentTable::parse(formats::read_file(segments_path)).source != source ||
               data::SpriteKindTable::parse(formats::read_file(sprites_path)).source != source;
    } catch (const FormatError&) {
        return true;
    }
}

} // namespace odl::importer
