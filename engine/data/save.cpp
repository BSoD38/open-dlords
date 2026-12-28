#include "engine/data/save.h"

#include "engine/formats/byte_reader.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace odl::formats {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Vec3, x, y, z)

} // namespace odl::formats

namespace odl::data {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Save::Member, position, heading)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Save::Flag, segment, number, value)

namespace {

using Json = nlohmann::ordered_json;

constexpr std::int32_t seconds_per_hour = 3600;
constexpr std::int32_t hours_per_day = 24;
// Beyond any place of the game's world, and small enough for every sum that is made with it.
constexpr float farthest_place = 16'777'216.0F;

const char* release_name(bool steam) { return steam ? "steam" : "collectors"; }

bool is_a_place(const Save::Member& member) {
    const auto near_enough = [](float value) { return std::abs(value) <= farthest_place; };
    return near_enough(member.position.x) && near_enough(member.position.y) && near_enough(member.position.z) &&
           near_enough(member.heading);
}

} // namespace

Save Save::parse(std::span<const std::byte> json) {
    try {
        const auto file = Json::parse(std::string_view(reinterpret_cast<const char*>(json.data()), json.size()));
        if (const auto of_the_file = file.at("version").get<std::int32_t>(); of_the_file != version) {
            throw formats::FormatError("saved game: version " + std::to_string(of_the_file) +
                                       ", and this program reads version " + std::to_string(version));
        }
        Save save;
        const auto release = file.at("release").get<std::string>();
        save.steam_release = release == release_name(true);
        if (release != release_name(save.steam_release)) {
            throw formats::FormatError("saved game: no release is called " + release);
        }
        save.segment = file.at("segment").get<std::size_t>();
        save.level = file.at("level").get<std::size_t>();
        save.hour = file.at("hour").get<float>();
        save.members = file.at("members").get<std::vector<Member>>();
        save.flags = file.at("flags").get<std::vector<Flag>>();
        if (save.members.empty() || !std::ranges::all_of(save.members, is_a_place)) {
            throw formats::FormatError("saved game: its members are nowhere");
        }
        if (!(save.hour >= 0.0F && save.hour <= static_cast<float>(hours_per_day))) {
            throw formats::FormatError("saved game: an hour that no day has");
        }
        return save;
    } catch (const Json::exception& error) {
        throw formats::FormatError(std::string("saved game: ") + error.what());
    }
}

Save Save::from_original(const formats::SavedGame& game, const SegmentTable& segments) {
    const auto member = std::ranges::find(game.members, game.played, &formats::SavedGame::Member::slot);
    if (member == game.members.end()) {
        throw formats::FormatError("saved game: the member that is played is not in it");
    }
    Save save;
    save.steam_release = game.release == formats::SavedGame::Release::Steam;
    save.segment = static_cast<std::size_t>(game.segment);
    auto position = member->position;
    if (save.segment != 0) {
        const auto& levels = segments.segment(save.segment).levels;
        const auto on = std::ranges::find_if(levels, [&](const SegmentLevel& level) {
            const auto holds = [](float at, std::int32_t origin, std::int32_t low, std::int32_t size) {
                const float cell = at / SegmentLevel::cell_size - static_cast<float>(origin + low);
                return cell >= 0.0F && cell < static_cast<float>(size);
            };
            return holds(position.x, level.x, level.min_x, level.width) &&
                   holds(position.z, level.z, level.min_z, level.depth);
        });
        if (on == levels.end()) {
            throw formats::FormatError("saved game: no level of segment " + std::to_string(game.segment) +
                                       " is where the party is");
        }
        save.level = static_cast<std::size_t>(on - levels.begin()) + 1;
        position.x -= static_cast<float>(on->x) * SegmentLevel::cell_size;
        position.z -= static_cast<float>(on->z) * SegmentLevel::cell_size;
    }
    save.members = {{position, std::fmod(member->heading, float{SegmentArrival::heading_units_per_turn})}};
    if (!is_a_place(save.members.front())) {
        throw formats::FormatError("saved game: its members are nowhere");
    }
    constexpr auto day = seconds_per_hour * hours_per_day;
    save.hour = static_cast<float>((game.clock % day + day) % day) / static_cast<float>(seconds_per_hour);
    for (std::size_t i = 0; i < game.flags.size(); ++i) {
        if (const auto value = static_cast<std::int8_t>(game.flags[i]); value != 0) {
            save.flags.push_back({static_cast<std::int32_t>(i / formats::SavedGame::flags_per_segment),
                                  static_cast<std::int32_t>(i % formats::SavedGame::flags_per_segment), value});
        }
    }
    return save;
}

Save Save::read(std::span<const std::byte> file, const SegmentTable& segments) {
    return !file.empty() && file.front() == std::byte{'{'} ? parse(file)
                                                           : from_original(formats::SavedGame::parse(file), segments);
}

std::string Save::serialize() const {
    Json file;
    file["version"] = version;
    file["release"] = release_name(steam_release);
    file["segment"] = segment;
    file["level"] = level;
    file["hour"] = hour;
    file["members"] = members;
    file["flags"] = flags;
    return file.dump(2) + '\n';
}

} // namespace odl::data
