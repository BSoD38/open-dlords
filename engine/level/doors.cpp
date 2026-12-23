#include "engine/level/doors.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace odl::level {

namespace {

using formats::FormatError;
using formats::LevelBsp;
using formats::Vec3;

// The game keeps the door of an id in a table this long (`00408e70`).
constexpr std::uint32_t id_count = 0x800;

template <typename Number>
std::optional<Number> number_from(std::string_view text) {
    Number number{};
    const auto* end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, number);
    if (error != std::errc{} || stop != end) {
        return std::nullopt;
    }
    return number;
}

template <typename Number>
Number number_of(const LevelBsp::Entity& entity, std::string_view key) {
    const auto text = entity.find(key);
    if (!text) {
        throw FormatError("level doors: a door without " + std::string(key));
    }
    const auto number = number_from<Number>(*text);
    if (!number) {
        throw FormatError("level doors: " + std::string(key) + " is not a number: " + std::string(*text));
    }
    return *number;
}

float length_of(const LevelBsp::Entity& entity, std::string_view key) {
    const auto length = entity.find(key) ? number_of<float>(entity, key) : 0.0F;
    if (!std::isfinite(length)) {
        throw FormatError("level doors: " + std::string(key) + " is not a length");
    }
    return length;
}

std::uint32_t model_of(const LevelBsp::Entity& entity, std::size_t model_count) {
    const auto name = *entity.find("model");
    const auto number = name.starts_with('*') ? number_from<std::uint32_t>(name.substr(1)) : std::nullopt;
    if (!number || *number == 0 || *number >= model_count) {
        throw FormatError("level doors: a door of a model the level does not have: " + std::string(name));
    }
    return *number;
}

float& along(Vec3& vector, std::uint8_t axis) {
    return axis == 0 ? vector.x : axis == 1 ? vector.y : vector.z;
}

Vec3 times(const std::array<float, 9>& rows, const Vec3& v) {
    return {rows[0] * v.x + rows[1] * v.y + rows[2] * v.z, rows[3] * v.x + rows[4] * v.y + rows[5] * v.z,
            rows[6] * v.x + rows[7] * v.y + rows[8] * v.z};
}

} // namespace

Vec3 ModelPlacement::placed(const Vec3& in_the_file) const {
    const auto turned = times(turn, in_the_file);
    return {turned.x + shift.x, turned.y + shift.y, turned.z + shift.z};
}

Vec3 ModelPlacement::in_the_file(const Vec3& placed) const {
    const Vec3 unshifted{placed.x - shift.x, placed.y - shift.y, placed.z - shift.z};
    return times({turn[0], turn[3], turn[6], turn[1], turn[4], turn[7], turn[2], turn[5], turn[8]}, unshifted);
}

bool Door::turns_without_end() const {
    return kind == Kind::Turning && std::abs(open_at) == door_places_per_turn;
}

float Door::nearer_open(float place, float amount) const {
    if (turns_without_end()) {
        const float turned = std::fmod(place + std::copysign(amount, open_at), door_places_per_turn);
        return turned < 0.0F ? turned + door_places_per_turn : turned;
    }
    return open_at < 0.0F ? std::max(place - amount, open_at) : std::min(place + amount, open_at);
}

float Door::nearer_shut(float place, float amount) const {
    if (turns_without_end()) {
        return nearer_open(place, amount);
    }
    return open_at < 0.0F ? std::min(place + amount, 0.0F) : std::max(place - amount, 0.0F);
}

ModelPlacement Door::placement(float place) const {
    ModelPlacement placement;
    if (kind == Kind::Sliding) {
        along(placement.shift, axis) = place;
        return placement;
    }
    // The game's own turns (`0053e6a0`, `0053e6f0`, `0053e740`), which it applies to a point
    // written as a row.
    const float angle = place / door_places_per_turn * 2.0F * std::numbers::pi_v<float>;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    switch (axis) {
    case 0:
        placement.turn = {1, 0, 0, 0, c, -s, 0, s, c};
        break;
    case 1:
        placement.turn = {c, 0, s, 0, 1, 0, -s, 0, c};
        break;
    default:
        placement.turn = {c, -s, 0, s, c, 0, 0, 0, 1};
        break;
    }
    const auto turned = times(placement.turn, hinge);
    placement.shift = {hinge.x - turned.x, hinge.y - turned.y, hinge.z - turned.z};
    return placement;
}

std::vector<Door> doors_of(const LevelBsp& bsp) {
    std::vector<Door> doors;
    std::vector<bool> taken(bsp.models.size(), false);
    for (const auto& entity : bsp.entities) {
        if (!entity.find("model")) {
            continue;
        }
        Door door;
        door.model = model_of(entity, bsp.models.size());
        if (taken[door.model]) {
            throw FormatError("level doors: two doors of model " + std::to_string(door.model));
        }
        taken[door.model] = true;
        const auto kind = number_of<std::uint32_t>(entity, "d6type");
        if (kind != 1 && kind != 2) {
            throw FormatError("level doors: a door of an unknown kind, " + std::to_string(kind));
        }
        door.kind = static_cast<Door::Kind>(kind);
        const auto axis = number_of<std::uint32_t>(entity, "d6axis");
        if (axis > 2) {
            throw FormatError("level doors: a door along an axis that is none, " + std::to_string(axis));
        }
        door.axis = static_cast<std::uint8_t>(axis);
        door.id = number_of<std::uint32_t>(entity, "d6entid");
        if (door.id >= id_count) {
            throw FormatError("level doors: a door with too high an id, " + std::to_string(door.id));
        }
        if (!entity.find("d6maxmove")) {
            throw FormatError("level doors: a door without d6maxmove");
        }
        door.open_at = length_of(entity, "d6maxmove");
        door.hinge = {length_of(entity, "d6rotx"), length_of(entity, "d6roty"), length_of(entity, "d6rotz")};
        doors.push_back(door);
    }
    return doors;
}

std::vector<ModelPlacement> placements(const LevelBsp& bsp, std::span<const Door> doors,
                                       std::span<const float> places) {
    if (doors.size() != places.size()) {
        throw std::invalid_argument("level doors: as many places as doors are needed");
    }
    std::vector<ModelPlacement> made(bsp.models.size());
    for (std::size_t i = 0; i < doors.size(); ++i) {
        made.at(doors[i].model) = doors[i].placement(places[i]);
    }
    return made;
}

} // namespace odl::level
