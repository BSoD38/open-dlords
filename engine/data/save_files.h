#pragma once

#include "engine/data/save.h"
#include "engine/formats/image.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// Where a character has a saved game. Its files are named by this alone, and never by a name that the player types.
struct SaveSlot {
    enum class Kind : std::uint8_t { Quick, Autosave, Numbered };

    std::string character_id;
    Kind kind = Kind::Quick;
    std::uint32_t number = 0; // 0 unless `Numbered`

    bool operator==(const SaveSlot&) const = default;
};

// What the menus show of a saved game.
struct SaveSummary {
    struct Player {
        std::string name;
        std::int32_t level = 1;

        bool operator==(const Player&) const = default;
    };

    SaveSlot slot;
    std::string name;
    std::chrono::sys_seconds saved_at;
    std::int32_t day = 1;
    float hour = 0;
    std::size_t segment = 0;
    std::vector<Player> players;

    bool operator==(const SaveSummary&) const = default;
};

using ReportDamagedSave = std::function<void(const std::string& message)>;

// In all of these, `folder` has a folder for each character that has saved, named by the character's id. A slot whose
// `character_id` is no id is refused.
std::filesystem::path save_file(const std::filesystem::path& folder, const SaveSlot& slot);
// The newest first. A file that cannot be read is reported and left out.
std::vector<SaveSummary> saves_in(const std::filesystem::path& folder, const ReportDamagedSave& report);
std::vector<SaveSummary> saves_of(const std::filesystem::path& folder, std::string_view character_id,
                                  const ReportDamagedSave& report);
// Whether the slot has a file. It may be one that cannot be read, which no list has.
bool has_save(const std::filesystem::path& folder, const SaveSlot& slot);
// A slot of the character for a new game of the Steam version: its number is above that of every numbered game of all
// characters, readable or not. It has no file, and its folder need not be there.
SaveSlot next_slot(const std::filesystem::path& folder, std::string_view character_id);
// Empty when there is none that can be read.
std::optional<formats::Image> screenshot_of(const std::filesystem::path& folder, const SaveSlot& slot);

// Sets `saved_at`. When the game cannot be written, throws, and what was in the slot stays. A screenshot that cannot
// be written is left out.
void write_save(const std::filesystem::path& folder, const SaveSlot& slot, Save save,
                const std::optional<formats::Image>& screenshot);
void delete_save(const std::filesystem::path& folder, const SaveSlot& slot);

} // namespace odl::data
