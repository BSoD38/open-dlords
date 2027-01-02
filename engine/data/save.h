#pragma once

#include "engine/data/character.h"
#include "engine/data/item_table.h"
#include "engine/data/segment_state.h"
#include "engine/data/segment_table.h"
#include "engine/data/shared_script_state.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/saved_game.h"
#include "engine/formats/vec3.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::data {

// A saved game of another version of this program, or of the other version of the game.
class SaveVersionError : public formats::FormatError {
public:
    using FormatError::FormatError;
};

// A game saved by this engine, as JSON (docs/formats/engine-saves.md). It stores only what differs from the game's
// files, and the original game cannot read it.
struct Save {
    static constexpr std::int32_t version = 3;

    struct Player {
        // In world units from the origin of the level, or on the overworld from its corner.
        formats::Vec3 position;
        float heading = 0; // 1024 to a full turn
        // Empty in a version 1 file: the loader then creates a character.
        std::optional<Character> character;

        bool operator==(const Player&) const = default;
    };

    // A state flag that is not 0.
    struct Flag {
        std::int32_t segment = 0;
        std::int32_t number = 0;
        std::int32_t value = 0;

        bool operator==(const Flag&) const = default;
    };

    bool steam_version = false;
    std::string name; // in UTF-8, as the player typed it
    std::chrono::sys_seconds saved_at; // the start of 1970 when unknown, as in an older file
    std::size_t segment = 0;
    std::size_t level = 0; // from 1, and 0 on the overworld
    std::int32_t day = 1; // since the game began, from 1
    float hour = 12.0F;
    // The first character is the player. Never empty.
    std::vector<Player> players{1};
    std::vector<Flag> flags;
    SharedScriptState script_state;
    // The segments that the player has been in. All others are as in the game's files.
    std::vector<SegmentState> segments;

    // An older file has the charges of a crystal in place of its amount, which `items` tells apart.
    static Save parse(std::span<const std::byte> json, const ItemTable* items = nullptr);
    // Takes only the parts of the original's save that this engine uses so far and that `formats::SavedGame`
    // provides. An item that `items` does not have is a stack of its count, without charges.
    static Save from_original(const formats::SavedGame& game, const SegmentTable& segments, const ItemTable& items);
    // Reads either format, detected from the file.
    static Save read(std::span<const std::byte> file, const SegmentTable& segments, const ItemTable& items);
    std::string serialize() const;

    bool operator==(const Save&) const = default;
};

} // namespace odl::data
