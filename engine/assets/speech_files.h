#pragma once

#include "engine/assets/install.h"
#include "engine/simulation/spoken_lines.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>

namespace odl::assets {

// The recordings of what the NPCs say: docs/systems/audio.md, "Speech".
class SpeechFiles {
public:
    using Recording = simulation::SpokenLines::Recording;

    // `install` has to outlive this object.
    explicit SpeechFiles(const Install& install) : install_(install) {}

    // The file of a message, by its number in the script, relative to the game's folder.
    static std::string name_of(std::int32_t script, std::int32_t message);
    // Empty when nobody has recorded the message. A file that cannot be read is reported once.
    // shortcut: a file is opened on the calling thread, some 25 ms on a cold hard disk; read those of the NPCs near the
    // player ahead when that is felt.
    std::optional<Recording> find(std::int32_t script, std::int32_t message);

private:
    const Install& install_;
    std::map<std::pair<std::int32_t, std::int32_t>, std::optional<Recording>> found_;
};

} // namespace odl::assets
