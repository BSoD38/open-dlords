#pragma once

#include "engine/formats/configuration.h"

#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// Optional fixes of the original game's behaviour, each switched on its own: docs/roadmap.md, Phase 4.
struct Fixes {
    // Forward and a sideways key together run at 45 degrees with the body turned that way, as in the
    // Steam release. Sidestepping and going back are as the Collector's Edition has them.
    bool run_diagonally = false;

    bool operator==(const Fixes&) const = default;
};

// The engine's own settings, kept as JSON beside the imported tables. If the file is missing, the importer creates it
// from the game's options and keys; after that the player edits it. docs/formats/configuration.md has its layout.
struct Settings {
    static constexpr std::string_view file_name = "settings.json";

    // The actions that a key can be bound to.
    static std::span<const std::string_view> actions();

    formats::GameOptions options;
    Fixes fixes;
    // The keys bound to each action, as SDL scancode names (physical key positions).
    std::map<std::string, std::vector<std::string>, std::less<>> keys;

    // Uses the keys of the Collector's Edition.
    Settings();

    // Values that the text leaves out keep their defaults.
    static Settings parse(std::span<const std::byte> json);
    std::string serialize() const;

    bool operator==(const Settings&) const = default;
};

// Used to show the options of the original's options file.
std::string options_json(const formats::GameOptions& options);

} // namespace odl::data
