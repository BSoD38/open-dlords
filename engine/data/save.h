#pragma once

#include "engine/data/character.h"
#include "engine/data/segment_state.h"
#include "engine/data/segment_table.h"
#include "engine/formats/saved_game.h"
#include "engine/formats/vec3.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// A game saved by this engine, as JSON (docs/formats/engine-saves.md). It has what differs from the
// files of the game, and the original cannot read it.
struct Save {
    static constexpr std::int32_t version = 2;

    struct Member {
        // In world units from the origin of the level, or on the overworld from its corner.
        formats::Vec3 position;
        float heading = 0; // 1024 to a full turn
        // None in a file of version 1: who loads it makes one.
        std::optional<Character> character;

        bool operator==(const Member&) const = default;
    };

    // A state flag that is not 0.
    struct Flag {
        std::int32_t segment = 0;
        std::int32_t number = 0;
        std::int32_t value = 0;

        bool operator==(const Flag&) const = default;
    };

    bool steam_release = false;
    std::size_t segment = 0;
    std::size_t level = 0; // from 1, and 0 on the overworld
    float hour = 12.0F;
    // The first one is played. Never empty.
    std::vector<Member> members{1};
    std::vector<Flag> flags;
    // Those that the party has been in. Any other is as the files of the game have it.
    std::vector<SegmentState> segments;

    static Save parse(std::span<const std::byte> json);
    // Of the original's, only what this engine has a use for so far and its reader gives.
    static Save from_original(const formats::SavedGame& game, const SegmentTable& segments);
    // Reads either, whichever the file is.
    static Save read(std::span<const std::byte> file, const SegmentTable& segments);
    std::string serialize() const;

    bool operator==(const Save&) const = default;
};

} // namespace odl::data
