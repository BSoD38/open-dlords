#include "engine/data/attachment_table.h"

#include "engine/data/imported_file.h"

#include <algorithm>

namespace odl::data {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr FileMagic magic{std::byte{'O'}, std::byte{'D'}, std::byte{'L'}, std::byte{'A'}};
// Raise whenever the layout or the meaning of a field changes.
constexpr std::uint32_t format_version = 4;
constexpr std::uint8_t no_socket = 0xFF;

bool within(const AttachmentTable& table, const AttachmentTable::BodyRules& rules) {
    const auto count = table.sockets.size();
    return rules.shield.value_or(0) < count && rules.left_shoulder < count && rules.right_shoulder < count;
}

void require_whole(const AttachmentTable& table) {
    if (table.sockets.empty()) {
        throw FormatError("attachment table: no sockets");
    }
    if (table.sockets.size() > AttachmentTable::max_sockets || table.bodies.size() > AttachmentTable::max_bodies ||
        table.replacements.size() > AttachmentTable::max_replacements ||
        table.shoulder_pairs.size() > AttachmentTable::max_replacements ||
        table.picked_hair.size() > AttachmentTable::max_bodies ||
        table.members_helms.size() > AttachmentTable::max_replacements ||
        table.members_right_shoulders.size() > AttachmentTable::max_replacements ||
        table.members_left_shoulders.size() > AttachmentTable::max_replacements) {
        throw FormatError("attachment table: more than the table takes");
    }
    if (!std::all_of(table.sockets.begin(), table.sockets.end(), AttachmentTable::valid_socket)) {
        throw FormatError("attachment table: a socket without a bone's name");
    }
    const auto fits = [&table](const AttachmentTable::BodyRules& rules) { return within(table, rules); };
    if (!fits(table.other_bodies) || !std::all_of(table.bodies.begin(), table.bodies.end(), fits)) {
        throw FormatError("attachment table: a body with a socket that the table does not have");
    }
}

void append_rules(std::vector<std::byte>& file, const AttachmentTable::BodyRules& rules) {
    append(file, rules.mirrored_when_odd ? 1 : 0, 1);
    append(file, rules.shield.value_or(no_socket), 1);
    append(file, rules.left_shoulder, 1);
    append(file, rules.right_shoulder, 1);
    for (const auto item : rules.hair) {
        append(file, item, 2);
    }
}

AttachmentTable::BodyRules read_rules(ByteReader& reader) {
    AttachmentTable::BodyRules rules;
    const auto mirrored = reader.read<std::uint8_t>();
    if (mirrored > 1) {
        throw FormatError("attachment table: a body that is neither mirrored nor not");
    }
    rules.mirrored_when_odd = mirrored == 1;
    if (const auto shield = reader.read<std::uint8_t>(); shield != no_socket) {
        rules.shield = shield;
    }
    rules.left_shoulder = reader.read<std::uint8_t>();
    rules.right_shoulder = reader.read<std::uint8_t>();
    for (auto& item : rules.hair) {
        item = reader.read<std::uint16_t>();
    }
    return rules;
}

std::uint32_t read_count(ByteReader& reader, std::size_t most) {
    const auto count = reader.read<std::uint32_t>();
    if (count > most) {
        throw FormatError("attachment table: more than the table takes");
    }
    return count;
}

void append_members_models(std::vector<std::byte>& file, const std::vector<AttachmentTable::MembersModel>& models) {
    append(file, models.size(), 4);
    for (const auto& of_a_model : models) {
        append(file, static_cast<std::uint32_t>(of_a_model.model), 4);
        for (const auto& of_a_people : of_a_model.shown_as) {
            for (const auto shown : of_a_people) {
                append(file, static_cast<std::uint32_t>(shown), 4);
            }
        }
    }
}

std::vector<AttachmentTable::MembersModel> read_members_models(ByteReader& reader) {
    std::vector<AttachmentTable::MembersModel> models(read_count(reader, AttachmentTable::max_replacements));
    for (auto& of_a_model : models) {
        of_a_model.model = reader.read<std::int32_t>();
        for (auto& of_a_people : of_a_model.shown_as) {
            for (auto& shown : of_a_people) {
                shown = reader.read<std::int32_t>();
            }
        }
    }
    return models;
}

} // namespace

const AttachmentTable::BodyRules& AttachmentTable::rules(std::int32_t body) const {
    return body >= 0 && static_cast<std::size_t>(body) < bodies.size() ? bodies[static_cast<std::size_t>(body)]
                                                                         : other_bodies;
}

std::int32_t AttachmentTable::shown_as(std::int32_t body, std::int32_t model) const {
    const auto found = std::find_if(replacements.begin(), replacements.end(), [&](const Replacement& replacement) {
        return replacement.body == body && replacement.model == model;
    });
    return found != replacements.end() ? found->shown_as : model;
}

const AttachmentTable::Hair& AttachmentTable::hair(std::int32_t body, Look look) const {
    const auto found = std::find_if(picked_hair.begin(), picked_hair.end(),
                                    [body](const PickedHair& picked) { return picked.body == body; });
    return found != picked_hair.end() && look.valid() ? found->of_a_look[look.number()] : rules(body).hair;
}

const AttachmentTable::ShoulderPair* AttachmentTable::shoulder_pair(std::int32_t body, std::int32_t model) const {
    const auto found = std::find_if(shoulder_pairs.begin(), shoulder_pairs.end(),
                                    [&](const ShoulderPair& pair) { return pair.body == body && pair.model == model; });
    return found != shoulder_pairs.end() ? &*found : nullptr;
}

std::int32_t AttachmentTable::shown_on_a_member(std::span<const MembersModel> models, std::int32_t model,
                                                std::size_t people, bool woman) {
    const auto found = std::find_if(models.begin(), models.end(),
                                    [model](const MembersModel& of_a_model) { return of_a_model.model == model; });
    return found != models.end() && people < peoples ? found->shown_as[people][woman ? 1 : 0] : model;
}

bool AttachmentTable::valid_socket(std::string_view name) {
    return !name.empty() && name.size() <= max_socket_name &&
           std::all_of(name.begin(), name.end(), [](char c) { return c >= ' ' && c <= '~'; });
}

AttachmentTable AttachmentTable::parse(std::span<const std::byte> file) {
    ByteReader reader(file);
    AttachmentTable table;
    table.source = read_imported_file_start(reader, magic, format_version, "attachment table");
    table.sockets.resize(read_count(reader, max_sockets));
    for (auto& socket : table.sockets) {
        socket = read_text(reader);
    }
    table.other_bodies = read_rules(reader);
    table.bodies.resize(read_count(reader, max_bodies));
    for (auto& rules : table.bodies) {
        rules = read_rules(reader);
    }
    table.replacements.resize(read_count(reader, max_replacements));
    for (auto& replacement : table.replacements) {
        replacement.body = reader.read<std::int32_t>();
        replacement.model = reader.read<std::int32_t>();
        replacement.shown_as = reader.read<std::int32_t>();
    }
    table.shoulder_pairs.resize(read_count(reader, max_replacements));
    for (auto& pair : table.shoulder_pairs) {
        pair.body = reader.read<std::int32_t>();
        pair.model = reader.read<std::int32_t>();
        pair.right = reader.read<std::int32_t>();
        pair.left = reader.read<std::int32_t>();
    }
    table.picked_hair.resize(read_count(reader, max_bodies));
    for (auto& picked : table.picked_hair) {
        picked.body = reader.read<std::int32_t>();
        for (auto& hair : picked.of_a_look) {
            for (auto& item : hair) {
                item = reader.read<std::uint16_t>();
            }
        }
    }
    table.members_helms = read_members_models(reader);
    table.members_right_shoulders = read_members_models(reader);
    table.members_left_shoulders = read_members_models(reader);
    if (!reader.at_end()) {
        throw FormatError("attachment table: more data than the table takes");
    }
    require_whole(table);
    return table;
}

std::vector<std::byte> AttachmentTable::serialize() const {
    require_whole(*this);
    const auto number = [](std::int32_t value) { return static_cast<std::uint32_t>(value); };
    auto file = start_imported_file(magic, format_version, source);
    append(file, sockets.size(), 4);
    for (const auto& socket : sockets) {
        append_text(file, socket);
    }
    append_rules(file, other_bodies);
    append(file, bodies.size(), 4);
    for (const auto& rules : bodies) {
        append_rules(file, rules);
    }
    append(file, replacements.size(), 4);
    for (const auto& replacement : replacements) {
        append(file, number(replacement.body), 4);
        append(file, number(replacement.model), 4);
        append(file, number(replacement.shown_as), 4);
    }
    append(file, shoulder_pairs.size(), 4);
    for (const auto& pair : shoulder_pairs) {
        append(file, number(pair.body), 4);
        append(file, number(pair.model), 4);
        append(file, number(pair.right), 4);
        append(file, number(pair.left), 4);
    }
    append(file, picked_hair.size(), 4);
    for (const auto& picked : picked_hair) {
        append(file, number(picked.body), 4);
        for (const auto& hair : picked.of_a_look) {
            for (const auto item : hair) {
                append(file, item, 2);
            }
        }
    }
    append_members_models(file, members_helms);
    append_members_models(file, members_right_shoulders);
    append_members_models(file, members_left_shoulders);
    return file;
}

} // namespace odl::data
