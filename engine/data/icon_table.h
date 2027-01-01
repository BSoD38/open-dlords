#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// The files of the icons that the game's program names. The importer takes them from the game executable. All of them
// are empty for the Steam version, which draws its icons from atlases.
struct IconTable {
    static constexpr std::string_view file_name = "icons.odl";
    // Where the icons are, from the folder of the game.
    static constexpr std::string_view item_icon_folder = "interface/icons";
    static constexpr std::string_view class_icon_folder = "interface/ClassIcons";
    static constexpr std::string_view skill_icon_folder = "interface/skills";
    static constexpr std::string_view heraldry_icon_folder = "interface/heraldry";
    static constexpr std::string_view small_icon_folder = "interface/spellicons";
    // The icon that the Collector's Edition shows for an icon number that its table does not have.
    static constexpr std::size_t unknown_item_icon = 34;
    // The frame that the pages of the Collector's Edition put around an item that is worn.
    static constexpr std::size_t golden_frame_icon = 35;
    static constexpr std::size_t max_icons = 4096;
    static constexpr std::size_t max_file_length = 64;

    SourceId source;
    // The bitmap in `item_icon_folder` of each icon of an item, by the icon number of an item record.
    std::vector<std::string> item_icons;
    // The other names lack their `.bmp`. That of class 1 is the first, that of skill 0, and that of heraldry 0. The
    // last class icon and the last skill icon are no class and no skill, but an empty golden frame. Every other class
    // and skill has a grey icon too, with `_bw` after the name.
    std::vector<std::string> class_icons;
    std::vector<std::string> skill_icons;
    std::vector<std::string> heraldry_icons;
    // Those of the items on the quick keys, by the small icon number of an item record. The names of the grey ones do
    // not all follow from the others.
    std::vector<std::string> small_icons;
    std::vector<std::string> grey_small_icons;

    // The path of an icon from the folder of the game, for all but those of the items.
    static std::string bitmap_of(std::string_view folder, std::string_view name, bool grey = false);
    // Whether a name is one of a file in a folder, and cannot lead out of it.
    static bool valid_file(std::string_view name);

    static IconTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
