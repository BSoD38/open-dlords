#pragma once

#include "engine/formats/configuration.h"

#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// What the player has put right of the original, each by itself: docs/roadmap.md, Phase 4.
struct Fixes {
    // Forward and a sideways key together run at 45 degrees with the body turned that way, as in the
    // Steam release. Sidestepping and going back are as the Collector's Edition has them.
    bool run_diagonally = false;

    bool operator==(const Fixes&) const = default;
};

// The engine's own settings, kept as JSON beside the imported tables. The importer makes the file
// of the game's options and keys when there is none; after that it is the player's to change.
// docs/formats/configuration.md has its layout.
struct Settings {
    static constexpr std::string_view file_name = "settings.json";

    // What a key can be told to do.
    static std::span<const std::string_view> actions();

    formats::GameOptions options;
    Fixes fixes;
    // The keys of every action, by the names SDL has for where they are on the keyboard.
    std::map<std::string, std::vector<std::string>, std::less<>> keys;

    // With the keys of the Collector's Edition.
    Settings();

    // What the text leaves out keeps the value it has here.
    static Settings parse(std::span<const std::byte> json);
    std::string serialize() const;

    bool operator==(const Settings&) const = default;
};

// For showing the options of the game's own file.
std::string options_json(const formats::GameOptions& options);

} // namespace odl::data
