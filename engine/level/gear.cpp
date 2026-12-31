#include "engine/level/gear.h"

#include <algorithm>
#include <array>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <utility>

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
// The `body_variant` of shoulder pieces that are worn on the upper arms.
constexpr std::uint16_t on_the_upper_arms = 6;
// Weapons of any other kind are ranged, thrown or magic. Some magic weapons can be used in melee.
constexpr std::uint16_t melee_weapon = 0;
constexpr std::uint16_t thrown_weapon = 1;
constexpr std::uint16_t bow = 2;
// The kind of key or special item that is a gem.
constexpr std::uint16_t gem = 1;
// The kind of jewellery that is a belt.
constexpr std::uint16_t belt = 2;
// A special item that is not shown: a creature that has it gets texture swaps.
constexpr std::uint16_t mark = 936;
constexpr std::array<std::int32_t, 4> party_like_body_types{78, 80, 81, 82};
constexpr std::int32_t body_type_with_variants = 25;

struct MarkedLook {
    // A creature that has one of these NPC ids, or one of these monster records, has the look.
    std::array<std::uint16_t, 2> npcs;
    std::uint16_t record;
    std::array<std::array<std::string_view, 2>, 2> substitutes;
};
// The first matching entry wins.
constexpr std::array<MarkedLook, 3> marked_looks{{
    {{50, 99},
     0,
     {{{"PCEM_Emindor_Face", "PCEM_Emindor_FaceScarred"}, {"PCEM_Emindor_Eyes_O", "PCEM_Emindor_Eyes_Scarred"}}}},
    {{155, 0}, 814, {{{"PCWM_DEFAULT_TORSO", "PCWM_Maloke_Torso"}, {}}}},
    {{0, 0}, 813, {{{"PCZM_DEFAULT_TORSO", "PCZM_DarkLeather_Torso"}, {}}}},
}};
// The routine that replaces a texture of a member of the party (1.5C `00472bd0`) knows the eyes
// of two body types by other names than the ones it is asked for.
constexpr std::array<std::array<std::string_view, 2>, 2> eyes_named_otherwise{{
    {"PCHF_DEFAULT_EYES_O", "PCHF_DEFAULT_FACE_EYES_O"},
    {"PCUM_DEFAULT_EYES_O", "PCUM_DEFAULT_FACEA_EYES_"},
}};
// The gear placements of a monster record for a weapon in either hand, and the one for a weapon that is not held.
constexpr std::uint8_t in_the_right_hand = 1;
constexpr std::uint8_t in_the_left_hand = 2;
constexpr std::uint8_t ranged = 6;
// The game tracks the chosen piece of each placement in sixteen entries.
constexpr std::size_t placements = 16;
// The sockets for which the game takes one side of a pair of shoulder pieces.
constexpr std::array<std::uint8_t, 3> right_side{16, 11, RightUpperArm};
constexpr std::array<std::uint8_t, 3> left_side{17, 12, LeftUpperArm};

enum class Hand { Right, Left, None };

// The hand for an item, from the first piece of the record's gear that is this item with a weapon placement. The
// right hand when there is none.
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

// Visits, in order, the first `max_count` worn items that are in the item table.
template <typename Visit>
void each_worn(std::span<const std::uint16_t> worn, const GearTables& tables, Visit&& visit,
               std::size_t max_count = max_worn) {
    for (const auto number : worn.first(std::min(worn.size(), max_count))) {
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

namespace {

std::uint16_t weapon_placed(std::uint8_t placement, const MonsterRecord& record, std::span<const std::uint16_t> worn,
                            const data::ItemTable& items) {
    for (const auto& piece : record.gear) {
        if (piece.placement != placement || std::ranges::find(worn, piece.item) == worn.end() ||
            piece.item > items.count()) {
            continue;
        }
        if (items.item(piece.item).category == ItemRecord::Weapon) {
            return piece.item;
        }
    }
    return 0;
}

std::uint8_t hand_that_throws(std::int32_t body_type) {
    switch (body_type) {
    case 40: return 26;
    case 61: return 7;
    case 77: return LeftHand;
    default: return RightHand;
    }
}

} // namespace

std::uint16_t weapon_of(const MonsterRecord& record, std::span<const std::uint16_t> worn,
                        const data::ItemTable& items) {
    return weapon_placed(in_the_right_hand, record, worn, items);
}

std::uint16_t ranged_weapon_of(const MonsterRecord& record, std::span<const std::uint16_t> worn,
                               const data::ItemTable& items) {
    const auto weapon = weapon_placed(ranged, record, worn, items);
    return weapon != 0 && items.item(weapon).kind != melee_weapon ? weapon : std::uint16_t{0};
}

std::uint16_t second_weapon_of(const MonsterRecord& record, std::span<const std::uint16_t> worn,
                               const data::ItemTable& items) {
    const auto weapon = weapon_placed(in_the_left_hand, record, worn, items);
    return weapon != 0 && items.item(weapon).kind == melee_weapon ? weapon : std::uint16_t{0};
}

std::vector<Attachment> put_away_of(const MonsterRecord& record, std::uint16_t ranged_weapon,
                                    const GearTables& tables) {
    std::vector<Attachment> held;
    const auto hold = [&](std::uint16_t number, std::uint8_t in) {
        if (number == 0 || number > tables.items.count() || in >= tables.attachments.sockets.size()) {
            return;
        }
        const auto model = tables.attachments.shown_as(record.body_type, tables.items.item(number).world_model);
        if (model >= 1 && tables.models.find(static_cast<std::size_t>(model)) != nullptr) {
            held.push_back({number, static_cast<std::uint16_t>(model), in});
        }
    };
    if (ranged_weapon == 0 || ranged_weapon > tables.items.count()) {
        return held;
    }
    const auto& weapon = tables.items.item(ranged_weapon);
    if (weapon.kind == thrown_weapon) {
        hold(ranged_weapon, hand_that_throws(record.body_type));
    } else if (weapon.has(ItemRecord::ShownOnCharacter)) {
        hold(ranged_weapon, RightHand);
    }
    if (weapon.kind == bow) {
        hold(weapon.projectile_item, LeftHand);
    }
    return held;
}

float weapon_reach(const MonsterRecord& record, std::span<const std::uint16_t> worn, const data::ItemTable& items) {
    const auto number = weapon_of(record, worn, items);
    if (number == 0) {
        return 0.0F;
    }
    const auto& weapon = items.item(number);
    return static_cast<float>(weapon.kind == melee_weapon ? weapon.reach : weapon.range);
}

std::uint16_t shield_of(std::span<const std::uint16_t> worn, const data::ItemTable& items) {
    const auto held = std::ranges::find_if(worn, [&](std::uint16_t number) {
        return number != 0 && number <= items.count() && items.item(number).category == ItemRecord::Shield;
    });
    return held != worn.end() ? *held : std::uint16_t{0};
}

int shield_rating(std::span<const std::uint16_t> worn, const data::ItemTable& items) {
    int rating = 0;
    for (const auto number : worn) {
        if (number != 0 && number <= items.count() && items.item(number).category == ItemRecord::Shield) {
            rating += items.item(number).armour;
        }
    }
    return rating;
}

std::vector<Attachment> attachments_of(const MonsterRecord& record, std::span<const std::uint16_t> worn,
                                       const GearTables& tables) {
    const std::int32_t body_type = record.body_type;
    const auto& rules = tables.attachments.rules(body_type);
    std::vector<Attachment> shown;
    const auto attach = [&](std::uint16_t number, const ItemRecord& item, std::optional<std::uint8_t> socket) {
        if (shown.size() == max_attachments || (socket && *socket >= tables.attachments.sockets.size())) {
            return;
        }
        std::int32_t model = item.world_model;
        const bool of_a_pair = item.category == ItemRecord::Armour && item.kind == shoulder_pair && socket;
        if (of_a_pair && is_one_of(right_side, *socket)) {
            const auto* pair = tables.attachments.shoulder_pair(body_type, model);
            model = pair != nullptr ? pair->right : model;
        } else if (of_a_pair && is_one_of(left_side, *socket)) {
            const auto* pair = tables.attachments.shoulder_pair(body_type, model);
            model = pair != nullptr ? pair->left : model;
        } else {
            model = tables.attachments.shown_as(body_type, model);
        }
        if (model < 1 || tables.models.find(static_cast<std::size_t>(model)) == nullptr) {
            return;
        }
        shown.push_back({number, static_cast<std::uint16_t>(model), socket});
    };
    // Set by the shown helm, which decides how much of the hair is left.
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
    if (dressed_as_the_party(body_type) && shown.size() < max_attachments) {
        if (const auto own = hair_of(body_type, {}, helm_kind, tables)) {
            shown.push_back(*own);
        }
    }
    return shown;
}

std::vector<Attachment> attachments_of_member(std::int32_t body_type, const MembersDress& dress,
                                              const GearTables& tables) {
    constexpr std::uint16_t magic_weapon = 3;
    const auto& table = tables.attachments;
    std::vector<Attachment> shown;
    const auto attach = [&](std::uint16_t number, std::int32_t model, std::optional<std::uint8_t> socket) {
        if (shown.size() < max_attachments && (!socket || *socket < table.sockets.size()) && model >= 1 &&
            tables.models.find(static_cast<std::size_t>(model)) != nullptr) {
            shown.push_back({number, static_cast<std::uint16_t>(model), socket});
        }
    };
    const auto of_its_people = [&](const std::vector<data::AttachmentTable::MembersModel>& models,
                                   const ItemRecord& item) {
        return data::AttachmentTable::shown_on_a_member(models, item.world_model, dress.people, dress.is_female);
    };
    std::uint16_t helm_kind = 0;
    // The game attaches it after the hair.
    std::optional<std::pair<std::uint16_t, std::int32_t>> helm_in_place_of_hair;
    std::size_t melee_weapons = 0;
    bool shows_ranged = false;
    each_worn(dress.worn, tables, [&](std::uint16_t number, const ItemRecord& item) {
        if (!item.has(ItemRecord::ShownOnCharacter)) {
            return;
        }
        switch (item.category) {
        case ItemRecord::Armour:
            if (item.kind == helm) {
                helm_kind = item.stance;
                const auto model = of_its_people(table.members_helms, item);
                if (item.has(ItemRecord::WornInPlaceOfHair)) {
                    helm_in_place_of_hair = {number, model};
                } else {
                    attach(number, model, Helm);
                }
            } else if (item.kind == shoulder_pair) {
                const bool high = item.body_variant == on_the_upper_arms;
                attach(number, of_its_people(table.members_right_shoulders, item),
                       high ? RightUpperArm : RightShoulder);
                attach(number, of_its_people(table.members_left_shoulders, item),
                       high ? LeftUpperArm : LeftShoulder);
            }
            break;
        case ItemRecord::Weapon:
            if (item.kind == melee_weapon ||
                (item.kind == magic_weapon && item.has(ItemRecord::MagicWeaponUsableInMelee))) {
                ++melee_weapons;
                if (melee_weapons == 1 ? !dress.ranged_in_hand : melee_weapons == 2) {
                    attach(number, item.world_model, melee_weapons == 1 ? RightHand : LeftHand);
                }
            } else if (dress.ranged_in_hand && !std::exchange(shows_ranged, true)) {
                attach(number, item.world_model, RightHand);
            }
            break;
        case ItemRecord::Shield:
            attach(number, item.world_model, MembersShield);
            break;
        case ItemRecord::Light:
            attach(number, item.world_model, LeftHand);
            break;
        default:
            break;
        }
    }, dress.worn.size());
    if (const auto own = hair_of(body_type, dress.look, helm_kind, tables); own && shown.size() < max_attachments) {
        shown.push_back(*own);
    }
    if (helm_in_place_of_hair) {
        attach(helm_in_place_of_hair->first, helm_in_place_of_hair->second, std::nullopt);
    }
    return shown;
}

WornArmour armour_of_member(std::span<const std::uint16_t> worn, const GearTables& tables) {
    using Table = data::BodyTextureTable;
    WornArmour armour{};
    each_worn(worn, tables, [&](std::uint16_t, const ItemRecord& item) {
        const auto kind = static_cast<std::uint8_t>(item.body_variant <= Table::armour_kinds ? item.body_variant : 0);
        if (item.category == ItemRecord::Armour && item.kind == body_armour) {
            armour[Table::Torso] = kind;
        } else if (item.category == ItemRecord::Armour && item.kind == leg_armour) {
            armour[Table::Legs] = kind;
        } else if (item.category == ItemRecord::Armour && item.kind == gloves) {
            armour[Table::Hands] = kind;
        } else if (item.category == ItemRecord::Armour && item.kind == boots) {
            armour[Table::Feet] = kind;
        } else if (item.category == ItemRecord::Jewellery && item.kind == belt) {
            armour[Table::Waist] = kind;
        }
    }, worn.size());
    return armour;
}

std::optional<Attachment> hair_of(std::int32_t body_type, data::Look look, std::size_t helm_kind,
                                  const GearTables& tables) {
    const auto& by_helm = tables.attachments.hair(body_type, look);
    const auto number = helm_kind < by_helm.size() ? by_helm[helm_kind] : std::uint16_t{0};
    if (number == 0 || number > tables.items.count()) {
        return std::nullopt;
    }
    const auto& item = tables.items.item(number);
    const auto model = tables.attachments.shown_as(body_type, item.world_model);
    const bool in_place = item.has(ItemRecord::WornInPlaceOfHair);
    if (model < 1 || tables.models.find(static_cast<std::size_t>(model)) == nullptr ||
        (!in_place && Hair >= tables.attachments.sockets.size())) {
        return std::nullopt;
    }
    return Attachment{number, static_cast<std::uint16_t>(model),
                      in_place ? std::nullopt : std::optional<std::uint8_t>(Hair)};
}

bool dressed_as_the_party(std::int32_t body_type) {
    return std::find(party_like_body_types.begin(), party_like_body_types.end(), body_type) !=
           party_like_body_types.end();
}

std::vector<data::TextureSwap> texture_swaps_of(const MonsterRecord& record, std::uint16_t kind,
                                                std::span<const std::uint16_t> worn, const GearTables& tables) {
    using Table = data::BodyTextureTable;
    const std::int32_t body_type = record.body_type;
    const bool as_the_party = dressed_as_the_party(body_type);
    // The variant named by the item worn on each part of the body: when two items cover one part, the later wins.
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
            if (const auto* swap =
                    tables.textures.armour(body_type, armour[part], static_cast<Table::ArmourPart>(part))) {
                swaps.push_back(*swap);
            }
        }
    } else if (body_type == body_type_with_variants) {
        // The game takes the face and the eyes from the record and not from what is worn.
        for (std::size_t slot = Table::Head; slot < Table::Face; ++slot) {
            if (auto swap = tables.textures.variant(body_type, static_cast<Table::VariantSlot>(slot), variants[slot])) {
                swaps.push_back(std::move(*swap));
            }
        }
    }
    return swaps;
}

std::vector<data::TextureSwap> texture_swaps_of_member(std::int32_t body_type, data::Look look,
                                                       const WornArmour& armour,
                                                       const data::BodyTextureTable& textures) {
    const auto* member = textures.member(body_type);
    if (member == nullptr || !look.valid()) {
        return {};
    }
    // The game replaces the textures of the body parts and then those of the head, one after another, so there the
    // later of two swaps for one texture wins.
    std::vector<data::TextureSwap> swaps;
    const auto& head = member->head[look.skin][look.hair_colour];
    for (auto named = head.rbegin(); named != head.rend(); ++named) {
        swaps.push_back(*named);
        for (const auto& [asked, known_as] : eyes_named_otherwise) {
            if (named->original == asked) {
                swaps.back().original = known_as;
            }
        }
    }
    for (std::size_t part = armour.size(); part-- > 0;) {
        const std::size_t kind = armour[part] <= data::BodyTextureTable::armour_kinds ? armour[part] : 0;
        swaps.push_back(member->armour[look.skin][kind][part]);
    }
    return swaps;
}

bool mirrored(std::uint32_t creature_number, std::int32_t body_type, const data::AttachmentTable& attachments) {
    return creature_number >= first_placed_creature && creature_number % 2 == 1 &&
           attachments.rules(body_type).mirrored_when_odd;
}

} // namespace odl::level
