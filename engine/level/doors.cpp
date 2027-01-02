#include "engine/level/doors.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/text.h"

#include <algorithm>
#include <cmath>
#include <limits>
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

// The size of the game's table of doors indexed by id (`00408e70`).
constexpr std::uint32_t id_count = 0x800;

template <typename Number>
Number number_of(const LevelBsp::Entity& entity, std::string_view key) {
    const auto text = entity.find(key);
    if (!text) {
        throw FormatError("level doors: a door without " + std::string(key));
    }
    const auto number = formats::number_from<Number>(*text);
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
    const auto number = name.starts_with('*') ? formats::number_from<std::uint32_t>(name.substr(1)) : std::nullopt;
    if (!number || *number == 0 || *number >= model_count) {
        throw FormatError("level doors: a door of a model the level does not have: " + std::string(name));
    }
    return *number;
}

float& along(Vec3& vector, std::uint8_t axis) {
    return axis == 0 ? vector.x : axis == 1 ? vector.y : vector.z;
}

Vec3 multiply(const std::array<float, 9>& rows, const Vec3& v) {
    return {rows[0] * v.x + rows[1] * v.y + rows[2] * v.z, rows[3] * v.x + rows[4] * v.y + rows[5] * v.z,
            rows[6] * v.x + rows[7] * v.y + rows[8] * v.z};
}

} // namespace

Vec3 ModelPlacement::to_world(const Vec3& in_model_space) const {
    const auto rotated = multiply(rotation, in_model_space);
    return {rotated.x + translation.x, rotated.y + translation.y, rotated.z + translation.z};
}

Vec3 ModelPlacement::to_model(const Vec3& in_world_space) const {
    const Vec3 untranslated{in_world_space.x - translation.x, in_world_space.y - translation.y,
                            in_world_space.z - translation.z};
    const std::array<float, 9> transposed{rotation[0], rotation[3], rotation[6], rotation[1], rotation[4],
                                          rotation[7], rotation[2], rotation[5], rotation[8]};
    return multiply(transposed, untranslated);
}

bool Door::rotates_endlessly() const {
    return kind == Kind::Rotating && std::abs(open_at) == door_units_per_turn;
}

float Door::nearer_open(float position, float amount) const {
    if (rotates_endlessly()) {
        const float turned = std::fmod(position + std::copysign(amount, open_at), door_units_per_turn);
        return turned < 0.0F ? turned + door_units_per_turn : turned;
    }
    return open_at < 0.0F ? std::max(position - amount, open_at) : std::min(position + amount, open_at);
}

float Door::nearer_shut(float position, float amount) const {
    if (rotates_endlessly()) {
        return nearer_open(position, amount);
    }
    return open_at < 0.0F ? std::min(position + amount, 0.0F) : std::max(position - amount, 0.0F);
}

ModelPlacement Door::placement(float position) const {
    ModelPlacement placement;
    if (kind == Kind::Sliding) {
        along(placement.translation, axis) = position;
        return placement;
    }
    // The game's own rotation matrices (`0053e6a0`, `0053e6f0`, `0053e740`), which it applies to
    // a row vector.
    const float angle = position / door_units_per_turn * 2.0F * std::numbers::pi_v<float>;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    switch (axis) {
    case 0:
        placement.rotation = {1, 0, 0, 0, c, -s, 0, s, c};
        break;
    case 1:
        placement.rotation = {c, 0, s, 0, 1, 0, -s, 0, c};
        break;
    default:
        placement.rotation = {c, -s, 0, s, c, 0, 0, 0, 1};
        break;
    }
    const auto turned = multiply(placement.rotation, hinge);
    placement.translation = {hinge.x - turned.x, hinge.y - turned.y, hinge.z - turned.z};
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
                                       std::span<const float> positions) {
    if (doors.size() != positions.size()) {
        throw std::invalid_argument("level doors: as many positions as doors are needed");
    }
    std::vector<ModelPlacement> made(bsp.models.size());
    for (std::size_t i = 0; i < doors.size(); ++i) {
        made.at(doors[i].model) = doors[i].placement(positions[i]);
    }
    return made;
}

void mark_heavy(std::span<Door> doors, std::size_t segment, std::size_t level) {
    constexpr std::size_t heavy_segment = 50;
    constexpr std::size_t heavy_level = 1;
    constexpr std::uint32_t first = 36;
    constexpr std::uint32_t last = 41;
    if (segment != heavy_segment || level != heavy_level) {
        return;
    }
    for (auto& door : doors) {
        door.heavy = door.id >= first && door.id <= last;
    }
}

MovingDoors::MovingDoors(const formats::LevelBsp& bsp, std::vector<Door> doors, float open) {
    std::vector<float> positions;
    for (const auto& door : doors) {
        positions.push_back(door.rotates_endlessly() ? 0.0F : door.open_at * open);
        const bool half_way = open > 0.0F && open < 1.0F;
        doors_.push_back({door, positions.back(), open >= 1.0F, half_way ? Course::Stopped : Course::Forth});
    }
    if (!doors.empty()) {
        placements_ = level::placements(bsp, doors, positions);
    }
}

std::optional<std::size_t> MovingDoors::with_id(std::uint32_t id) const {
    const auto found = std::ranges::find(doors_, id, [](const Moving& moving) { return moving.door.id; });
    return found != doors_.end() ? std::optional(static_cast<std::size_t>(found - doors_.begin())) : std::nullopt;
}

void MovingDoors::part(std::size_t door) {
    if (const auto partner = std::exchange(doors_[door].partner, std::nullopt)) {
        doors_[*partner].partner.reset();
    }
}

void MovingDoors::send(std::size_t door, const Order& order, std::optional<std::size_t> partner) {
    part(door);
    for (const auto one : {std::optional(door), partner}) {
        if (one) {
            part(*one);
            auto& moving = doors_.at(*one);
            moving.opens = order.open;
            moving.course = Course::Forth;
            moving.speed = order.speed;
            moving.sent = true;
            moving.left = order.max_distance;
            moving.loops = order.loops;
            moving.counts = one == door;
            moving.under_way = false;
        }
    }
    if (partner && *partner != door) {
        doors_[door].partner = partner;
        doors_[*partner].partner = door;
    }
    moving_ = true;
}

void MovingDoors::stop(std::size_t door) {
    part(door);
    auto& moving = doors_.at(door);
    moving.course = Course::Stopped;
    moving.sent = false;
    moving.loops = false;
}

std::vector<data::LevelState::Door> MovingDoors::state() const {
    std::vector<data::LevelState::Door> state;
    for (const auto& moving : doors_) {
        if (moving.position != 0.0F || moving.left) {
            state.push_back({moving.door.id, moving.position, moving.left});
        }
    }
    return state;
}

void MovingDoors::put(const data::LevelState::Door& where) {
    const auto which = with_id(where.door);
    if (!which) {
        return;
    }
    auto& moving = doors_[*which];
    const auto [shut, open] = std::minmax({0.0F, moving.door.open_at});
    moving.position = moving.door.rotates_endlessly() ? where.position : std::clamp(where.position, shut, open);
    moving.opens = moving.position != 0.0F;
    moving.course = Course::Stopped;
    placements_[moving.door.model] = moving.door.placement(moving.position);
}

void MovingDoors::open(bool wanted) {
    for (auto& moving : doors_) {
        moving = {moving.door, moving.position, wanted};
    }
    moving_ = !doors_.empty();
}

bool MovingDoors::are_open() const { return std::ranges::any_of(doors_, &Moving::opens); }

void MovingDoors::finish_leg(Moving& moving) {
    if (moving.counts) {
        legs_.push_back({moving.door.id, true});
    }
    moving.under_way = false;
}

void MovingDoors::turn_back(Moving& moving) const {
    if (moving.loops) {
        return;
    }
    moving.under_way = false;
    if (moving.left) {
        moving.opens = !moving.opens;
    } else if (blocked_try_again) {
        moving.course = moving.course == Course::Forth ? Course::Back : Course::Forth;
    } else if (moving.course == Course::GaveUp) {
        moving.course = Course::Stopped;
    } else {
        moving.opens = !moving.opens;
        moving.course = Course::GaveUp;
    }
}

bool MovingDoors::arrives(std::size_t door) {
    auto& moving = doors_[door];
    const bool is_at_end = !moving.door.rotates_endlessly() && moving.course == Course::Forth &&
                           moving.position == (moving.opens ? moving.door.open_at : 0.0F);
    const bool far_enough = moving.left && *moving.left <= 0.0F;
    if (!moving.sent || moving.loops || !(is_at_end || far_enough)) {
        return false;
    }
    arrivals_.push_back({moving.door.id, moving.opens, is_at_end});
    if (is_at_end) {
        finish_leg(moving);
    }
    moving.sent = false;
    moving.left.reset();
    moving.course = is_at_end ? Course::Forth : Course::Stopped;
    return true;
}

bool MovingDoors::update(float seconds, const AskClearance& ask) {
    if (seconds <= 0.0F) {
        return false;
    }
    bool moved = false;
    moving_ = false;
    for (std::size_t i = 0; i < doors_.size(); ++i) {
        auto& moving = doors_[i];
        const auto& door = moving.door;
        const bool endless = door.rotates_endlessly();
        if (moving.course == Course::Stopped || (endless && !moving.opens && !moving.sent) || arrives(i)) {
            continue;
        }
        const float amount = std::min(moving.speed * seconds / seconds_per_door_speed,
                                      moving.left.value_or(std::numeric_limits<float>::infinity()));
        const bool towards_open = moving.opens != (moving.course == Course::Back);
        const float position =
            towards_open ? door.nearer_open(moving.position, amount) : door.nearer_shut(moving.position, amount);
        if (position == moving.position) {
            if (moving.course == Course::Back) {
                moving.course = Course::Forth;
                moving_ = true;
            }
            continue;
        }
        moving_ = moving_ || !(endless || moving.loops);
        const auto placement = door.placement(position);
        if (ask) {
            auto next = placements_;
            next[door.model] = placement;
            const auto by = door.kind == Door::Kind::Sliding
                                ? placement.translation - placements_[door.model].translation
                                : Vec3{};
            const auto clearance = ask(door, next, by);
            if (clearance == Clearance::Blocked) {
                turn_back(moving);
                if (moving.partner) {
                    doors_[*moving.partner].opens = moving.opens;
                    doors_[*moving.partner].course = moving.course;
                    doors_[*moving.partner].under_way = moving.under_way;
                }
            }
            if (clearance != Clearance::Free) {
                continue;
            }
        }
        const bool starts_again = moving.loops && position == door.open_at;
        moving.position = starts_again ? 0.0F : position;
        placements_[door.model] = starts_again ? door.placement(0.0F) : placement;
        moved = true;
        if (moving.counts && !moving.under_way) {
            legs_.push_back({door.id, false});
            moving.under_way = true;
        }
        if (moving.left) {
            *moving.left -= amount;
        }
        const bool is_back = moving.course == Course::Back || moving.course == Course::GaveUp;
        if (is_back && !endless && position == (towards_open ? door.open_at : 0.0F)) {
            finish_leg(moving);
        }
        arrives(i);
    }
    return moved;
}

} // namespace odl::level
