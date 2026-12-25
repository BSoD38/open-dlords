#include "engine/level/gear.h"

#include <algorithm>
#include <array>
#include <memory>
#include <random>

namespace odl::level {

using data::ItemRecord;
using formats::MonsterRecord;

namespace {

// Kinds of armour.
constexpr std::uint16_t helm = 5;
constexpr std::uint16_t hair = 6;
constexpr std::uint16_t shoulder_pair = 7;
constexpr std::uint16_t right_shoulder = 8;
constexpr std::uint16_t left_shoulder = 9;
// The variant of the body that a pair of shoulder pieces worn on the upper arms shows.
constexpr std::uint16_t on_the_upper_arms = 6;
// The kind of key or special item that is a gem.
constexpr std::uint16_t gem = 1;
// The placements of a record's gear that say which hand a weapon is for, and the one of a
// weapon that is not held.
constexpr std::uint8_t in_the_right_hand = 1;
constexpr std::uint8_t in_the_left_hand = 2;
constexpr std::uint8_t ranged = 6;
// The game keeps where it put the piece of a placement in sixteen places.
constexpr std::size_t placements = 16;
// The sockets for which the game takes one side of a pair of shoulder pieces.
constexpr std::array<std::uint8_t, 3> right_side{16, 11, RightUpperArm};
constexpr std::array<std::uint8_t, 3> left_side{17, 12, LeftUpperArm};

enum class Hand { Right, Left, None };

// The hand of the first piece of the record's gear that is this item with a placement for a
// weapon: the right one when there is none.
Hand hand_of(const MonsterRecord& record, std::uint16_t item) {
    for (const auto& piece : record.gear) {
        if (piece.item != item) {
            continue;
        }
        if (piece.placement == in_the_right_hand) {
            return Hand::Right;
        }
        if (piece.placement == in_the_left_hand) {
            return Hand::Left;
        }
        if (piece.placement == ranged) {
            return Hand::None;
        }
    }
    return Hand::Right;
}

bool is_one_of(const std::array<std::uint8_t, 3>& sockets, std::uint8_t socket) {
    return std::find(sockets.begin(), sockets.end(), socket) != sockets.end();
}

} // namespace

Roll seeded_roll(std::uint32_t seed) {
    return [engine = std::make_shared<std::mt19937>(seed)] {
        return static_cast<std::uint32_t>((std::uint64_t{(*engine)()} * 100) >> 32);
    };
}

std::vector<std::uint16_t> rolled_gear(const MonsterRecord& record, const Roll& roll) {
    std::vector<std::uint16_t> items;
    std::array<std::optional<std::size_t>, placements> place_of{};
    for (const auto& piece : record.gear) {
        if (piece.placement == 0) {
            continue;
        }
        // The game reads the chance as a signed byte.
        if (static_cast<std::int32_t>(roll()) >= static_cast<std::int8_t>(piece.chance) ||
            piece.placement >= placements) {
            continue;
        }
        auto& place = place_of[piece.placement];
        if (!place) {
            place = items.size();
            items.push_back(0);
        }
        items[*place] = piece.item;
    }
    std::erase(items, 0);
    if (items.size() > most_worn) {
        items.resize(most_worn);
    }
    return items;
}

std::vector<Attachment> attachments_of(const MonsterRecord& record, std::span<const std::uint16_t> worn,
                                       const GearTables& tables) {
    const std::int32_t body = record.body;
    const auto& rules = tables.attachments.rules(body);
    std::vector<Attachment> shown;
    const auto attach = [&](std::uint16_t number, const ItemRecord& item, std::optional<std::uint8_t> socket) {
        if (shown.size() == most_attachments || (socket && *socket >= tables.attachments.sockets.size())) {
            return;
        }
        std::int32_t model = item.world_model;
        const bool of_a_pair = item.category == ItemRecord::Armour && item.kind == shoulder_pair && socket;
        if (of_a_pair && is_one_of(right_side, *socket)) {
            const auto* pair = tables.attachments.shoulder_pair(body, model);
            model = pair != nullptr ? pair->right : model;
        } else if (of_a_pair && is_one_of(left_side, *socket)) {
            const auto* pair = tables.attachments.shoulder_pair(body, model);
            model = pair != nullptr ? pair->left : model;
        } else {
            model = tables.attachments.shown_as(body, model);
        }
        if (model < 1 || tables.models.find(static_cast<std::size_t>(model)) == nullptr) {
            return;
        }
        shown.push_back({number, static_cast<std::uint16_t>(model), socket});
    };
    for (std::size_t slot = 0; slot < std::min(worn.size(), most_worn); ++slot) {
        const auto number = worn[slot];
        if (number == 0 || number > tables.items.count()) {
            continue;
        }
        const auto& item = tables.items.item(number);
        if (!item.has(ItemRecord::ShownOnCharacter)) {
            continue;
        }
        switch (item.category) {
        case ItemRecord::Armour:
            if (item.kind == helm) {
                attach(number, item, Helm);
            } else if (item.kind == hair) {
                attach(number, item,
                       item.has(ItemRecord::WornInPlaceOfHair) ? std::nullopt : std::optional<std::uint8_t>(Helm));
            } else if (item.kind == shoulder_pair && item.body_variant == on_the_upper_arms) {
                attach(number, item, RightUpperArm);
                attach(number, item, LeftUpperArm);
            } else if (item.kind == shoulder_pair) {
                attach(number, item, rules.left_shoulder);
                attach(number, item, rules.right_shoulder);
            } else if (item.kind == left_shoulder) {
                attach(number, item, rules.left_shoulder);
            } else if (item.kind == right_shoulder) {
                attach(number, item, rules.right_shoulder);
            }
            break;
        case ItemRecord::Weapon:
            if (const auto hand = hand_of(record, number); hand != Hand::None) {
                attach(number, item, hand == Hand::Right ? RightHand : LeftHand);
            }
            break;
        case ItemRecord::Shield:
            if (rules.shield) {
                attach(number, item, *rules.shield);
            }
            break;
        case ItemRecord::Key:
        case ItemRecord::Special:
            attach(number, item, item.kind == gem ? Gem : LeftHand);
            break;
        case ItemRecord::Light:
            attach(number, item, LeftHand);
            break;
        default:
            break;
        }
    }
    return shown;
}

bool mirrored(std::uint32_t creature_number, std::int32_t body, const data::AttachmentTable& attachments) {
    return creature_number >= first_placed_creature && creature_number % 2 == 1 &&
           attachments.rules(body).mirrored_when_odd;
}

} // namespace odl::level
