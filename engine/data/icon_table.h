#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// The files of the icons that the game's program names. The importer takes them from the game executable.
struct IconTable {
    static constexpr std::string_view file_name = "icons.odl";
    // Where the icons of the items are, from the folder of the game.
    static constexpr std::string_view item_icon_folder = "interface/icons";
    // The icon that the Collector's Edition shows for an icon number that its table does not have.
    static constexpr std::size_t unknown_item_icon = 34;
    static constexpr std::size_t max_item_icons = 4096;
    static constexpr std::size_t max_file_length = 64;

    SourceId source;
    // The bitmap in `item_icon_folder` of each icon of an item, by the icon number of an item record. Empty for
    // the Steam version, which draws the icons of its items from atlases.
    std::vector<std::string> item_icons;

    // Whether a name is one of a file in a folder, and cannot lead out of it.
    static bool valid_file(std::string_view name);

    static IconTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
