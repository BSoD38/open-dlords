#include "engine/data/action_table.h"

#include "engine/data/imported_file.h"

#include <algorithm>
#include <limits>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'C'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 1;
constexpr std::uint16_t standing = 0xFFFF;
constexpr float max_ease_seconds = 60.0F;

constexpr std::size_t max_byte = std::numeric_limits<std::uint8_t>::max();

bool valid(const ActionTable::Plays& plays) {
    return plays.size() <= max_byte && std::all_of(plays.begin(), plays.end(), [](const ActionTable::Play& play) {
               const auto valid_ease = [](float seconds) { return seconds >= 0.0F && seconds <= max_ease_seconds; };
               return play.mode <= ActionTable::PlaybackMode::OverlayLoop && valid_ease(play.ease) &&
                      valid_ease(play.next_ease);
           });
}

void require_valid(const ActionTable& table) {
    if (table.actions.size() > ActionTable::max_actions) {
        throw FormatError("actions: too many actions");
    }
    for (const auto& action : table.actions) {
        const auto valid_exception = [](const ActionTable::Action::Exception& exception) {
            return !exception.body_types.empty() && !exception.plays.empty() && valid(exception.plays);
        };
        if (!valid(action.plays) || (action.plays.empty() && !action.exceptions.empty()) ||
            action.exceptions.size() > max_byte ||
            !std::all_of(action.exceptions.begin(), action.exceptions.end(), valid_exception)) {
            throw FormatError("actions: an action that makes no sense");
        }
    }
}

std::optional<std::uint8_t> read_animation(ByteReader& reader) {
    const auto number = reader.read<std::uint16_t>();
    if (number == standing) {
        return std::nullopt;
    }
    if (number > max_byte) {
        throw FormatError("actions: an animation's number that is too large");
    }
    return static_cast<std::uint8_t>(number);
}

void append_animation(std::vector<std::byte>& file, std::optional<std::uint8_t> animation) {
    append(file, animation ? *animation : standing, 2);
}

ActionTable::Plays read_plays(ByteReader& reader) {
    ActionTable::Plays plays(reader.read<std::uint8_t>());
    for (auto& play : plays) {
        play.mode = static_cast<ActionTable::PlaybackMode>(reader.read<std::uint8_t>());
        play.animation = read_animation(reader);
        play.mirrored = read_animation(reader);
        play.next = read_animation(reader);
        play.ease = reader.read<float>();
        play.next_ease = reader.read<float>();
    }
    return plays;
}

void append_plays(std::vector<std::byte>& file, const ActionTable::Plays& plays) {
    append(file, plays.size(), 1);
    for (const auto& play : plays) {
        append(file, static_cast<std::uint8_t>(play.mode), 1);
        append_animation(file, play.animation);
        append_animation(file, play.mirrored);
        append_animation(file, play.next);
        append_float(file, play.ease);
        append_float(file, play.next_ease);
    }
}

} // namespace

const ActionTable::Plays& ActionTable::plays(std::size_t action, std::size_t body_type) const {
    static const Plays none;
    if (action >= actions.size()) {
        return none;
    }
    const auto& exceptions = actions[action].exceptions;
    const auto exception = std::find_if(exceptions.begin(), exceptions.end(), [&](const Action::Exception& candidate) {
        return std::find(candidate.body_types.begin(), candidate.body_types.end(), body_type) !=
               candidate.body_types.end();
    });
    return exception != exceptions.end() ? exception->plays : actions[action].plays;
}

ActionTable ActionTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    ActionTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "actions");
    const auto count = reader.read<std::uint32_t>();
    if (count > max_actions) {
        throw FormatError("actions: too many actions");
    }
    table.actions.resize(count);
    for (auto& action : table.actions) {
        action.plays = read_plays(reader);
        action.exceptions.resize(reader.read<std::uint8_t>());
        for (auto& exception : action.exceptions) {
            exception.body_types.resize(reader.read<std::uint16_t>());
            for (auto& body_type : exception.body_types) {
                body_type = reader.read<std::uint16_t>();
            }
            exception.plays = read_plays(reader);
        }
    }
    if (!reader.at_end()) {
        throw FormatError("actions: more data than the actions take");
    }
    require_valid(table);
    return table;
}

std::vector<std::byte> ActionTable::serialize() const {
    require_valid(*this);
    auto file = start_imported_file(magic, format_version, source);
    append(file, actions.size(), 4);
    for (const auto& action : actions) {
        append_plays(file, action.plays);
        append(file, action.exceptions.size(), 1);
        for (const auto& exception : action.exceptions) {
            append(file, exception.body_types.size(), 2);
            for (const auto body_type : exception.body_types) {
                append(file, body_type, 2);
            }
            append_plays(file, exception.plays);
        }
    }
    return file;
}

} // namespace odl::data
