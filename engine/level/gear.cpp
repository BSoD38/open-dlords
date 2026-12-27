#include "engine/level/gear.h"

#include <algorithm>
#include <array>
#include <memory>
#include <random>
#include <string>
#include <string_view>

namespace odl::level {

using data::ItemRecord;
using formats::MonsterRecord;

namespace {

// Kinds of armour.
constexpr std::uint16_t body_armour = 0;
constexpr std::uint16_t leg_armour = 1;
constexpr std::uint16_t gloves = 3;
constexpr std::uint16_t boots = 4;
constexpr std::uint16_t helm = 5;
constexpr std::uint16_t hair = 6;
constexpr std::uint16_t shoulder_pair = 7;
constexpr std::uint16_t right_shoulder = 8;
constexpr std::uint16_t left_shoulder = 9;
// The variant of the body that a pair of shoulder pieces worn on the upper arms shows.
constexpr std::uint16_t on_the_upper_arms = 6;
// Weapons of any other kind shoot or are thrown.
constexpr std::uint16_t melee_weapon = 0;
// The kind of key or special item that is a gem.
constexpr std::uint16_t gem = 1;
// The kind of jewellery that is a belt.
constexpr std::uint16_t belt = 2;
// A special item that is not shown: a creature that has it gets texture swaps.
constexpr std::uint16_t mark = 936;
constexpr std::array<std::int32_t, 4> party_like_bodies{78, 80, 81, 82};
constexpr std::int32_t body_with_variants = 25;

struct MarkedLook {
    // A creature that talks as one of these, or is of one of these records, has the look.
    std::array<std::uint16_t, 2> npcs;
    std::uint16_t record;
    std::array<std::array<std::string_view, 2>, 2> substitutes;
};
// The first that fits counts.
constexpr std::array<MarkedLook, 3> marked_looks{{
    {{50, 99},
     0,
     {{{"PCEM_Emindor_Face", "PCEM_Emindor_FaceScarred"}, {"PCEM_Emindor_Eyes_O", "PCEM_Emindor_Eyes_Scarred"}}}},
    {{155, 0}, 814, {{{"PCWM_DEFAULT_TORSO", "PCWM_Maloke_Torso"}, {}}}},
    {{0, 0}, 813, {{{"PCZM_DEFAULT_TORSO", "PCZM_DarkLeather_Torso"}, {}}}},
}};
// The placements of a record's gear that say which hand a weapon is for, and the one of a
// weapon that is not held.
constexpr std::uint8_t in_the_right_hand = 1;
constexpr std::uint8_t in_the_left_hand = 2;
constexpr std::uint8_t ranged = 6;
// The game keeps where it put the piece of a placement in sixteen entries.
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

// The items a creature has of those it wears, in their order.
template <typename Visit> void each_worn(std::span<const std::uint16_t> worn, const GearTables& tables, Visit&& visit) {
    for (std::size_t slot = 0; slot < std::min(worn.size(), max_worn); ++slot) {
        const auto number = worn[slot];
        if (number != 0 && number <= tables.items.count()) {
            visit(number, tables.items.item(number));
        }
    }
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
    if (items.size() > max_worn) {
        items.resize(max_worn);
    }
    return items;
}

float weapon_reach(const MonsterRecord& record, std::span<const std::uint16_t> worn, const data::ItemTable& items) {
    for (const auto& piece : record.gear) {
        if ((piece.placement != in_the_right_hand && piece.placement != ranged) ||
            std::ranges::find(worn, piece.item) == worn.end() || piece.item > items.count()) {
            continue;
        }
        if (const auto& weapon = items.item(piece.item); weapon.category == ItemRecord::Weapon) {
            return static_cast<float>(weapon.kind == melee_weapon ? weapon.reach : weapon.range);
        }
    }
    return 0.0F;
}

std::vector<Attachment> attachments_of(const MonsterRecord& record, std::span<const std::uint16_t> worn,
                                       const GearTables& tables) {
    const std::int32_t body = record.body;
    const auto& rules = tables.attachments.rules(body);
    std::vector<Attachment> shown;
    const auto attach = [&](std::uint16_t number, const ItemRecord& item, std::optional<std::uint8_t> socket) {
        if (shown.size() == max_attachments || (socket && *socket >= tables.attachments.sockets.size())) {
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
    // What the helm that is shown leaves of the hair.
    std::uint16_t helm_kind = 0;
    each_worn(worn, tables, [&](std::uint16_t number, const ItemRecord& item) {
        if (!item.has(ItemRecord::ShownOnCharacter)) {
            return;
        }
        switch (item.category) {
        case ItemRecord::Armour:
            if (item.kind == helm) {
                attach(number, item, Helm);
                helm_kind = item.stance;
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
    });
    if (dressed_as_the_party(body) && helm_kind < rules.hair.size()) {
        if (const auto number = rules.hair[helm_kind]; number != 0 && number <= tables.items.count()) {
            const auto& item = tables.items.item(number);
            attach(number, item,
                   item.has(ItemRecord::WornInPlaceOfHair) ? std::nullopt : std::optional<std::uint8_t>(Hair));
        }
    }
    return shown;
}

bool dressed_as_the_party(std::int32_t body) {
    return std::find(party_like_bodies.begin(), party_like_bodies.end(), body) != party_like_bodies.end();
}

std::vector<data::TextureSwap> texture_swaps_of(const MonsterRecord& record, std::uint16_t kind,
                                                std::span<const std::uint16_t> worn, const GearTables& tables) {
    using Table = data::BodyTextureTable;
    const std::int32_t body = record.body;
    const bool as_the_party = dressed_as_the_party(body);
    // The variant that the item worn on each part of the body names: of two items on one part,
    // that of the later.
    std::array<std::uint16_t, Table::armour_parts> armour{};
    std::array<std::uint16_t, Table::variant_slots> variants{};
    bool marked = false;
    each_worn(worn, tables, [&](std::uint16_t number, const ItemRecord& item) {
        const auto covers = [&](Table::ArmourPart part, Table::VariantSlot slot) {
            (as_the_party ? armour[part] : variants[slot]) = item.body_variant;
        };
        if (item.category == ItemRecord::Armour && item.kind == hair) {
            variants[Table::Head] = item.body_variant;
        } else if (item.category == ItemRecord::Armour && item.kind == body_armour) {
            covers(Table::Torso, Table::Chest);
        } else if (item.category == ItemRecord::Armour && item.kind == leg_armour) {
            covers(Table::Legs, Table::Trousers);
        } else if (item.category == ItemRecord::Armour && item.kind == gloves) {
            covers(Table::Hands, Table::Gloves);
        } else if (item.category == ItemRecord::Armour && item.kind == boots) {
            covers(Table::Feet, Table::Boots);
        } else if (item.category == ItemRecord::Jewellery && item.kind == belt) {
            covers(Table::Waist, Table::Belt);
        } else if ((item.category == ItemRecord::Key || item.category == ItemRecord::Special) &&
                   !item.has(ItemRecord::ShownOnCharacter) && number == mark) {
            marked = true;
        }
    });

    std::vector<data::TextureSwap> swaps;
    if (marked) {
        const auto look = std::find_if(marked_looks.begin(), marked_looks.end(), [&](const MarkedLook& candidate) {
            const bool talks_as_one = record.npc != 0 && std::find(candidate.npcs.begin(), candidate.npcs.end(),
                                                                   record.npc) != candidate.npcs.end();
            return talks_as_one || (candidate.record != 0 && candidate.record == kind);
        });
        if (look != marked_looks.end()) {
            for (const auto& [original, substitute] : look->substitutes) {
                if (!original.empty()) {
                    swaps.push_back(
                        {std::string(original), tables.textures.variant_folder, std::string(substitute)});
                }
            }
        }
    }
    if (as_the_party) {
        for (std::size_t part = 0; part < armour.size(); ++part) {
            if (const auto* swap = tables.textures.armour(body, armour[part], static_cast<Table::ArmourPart>(part))) {
                swaps.push_back(*swap);
            }
        }
    } else if (body == body_with_variants) {
        // The game takes the face and the eyes from the record and not from what is worn.
        for (std::size_t slot = Table::Head; slot < Table::Face; ++slot) {
            if (auto swap = tables.textures.variant(body, static_cast<Table::VariantSlot>(slot), variants[slot])) {
                swaps.push_back(std::move(*swap));
            }
        }
    }
    return swaps;
}

bool mirrored(std::uint32_t creature_number, std::int32_t body, const data::AttachmentTable& attachments) {
    return creature_number >= first_placed_creature && creature_number % 2 == 1 &&
           attachments.rules(body).mirrored_when_odd;
}

} // namespace odl::level
