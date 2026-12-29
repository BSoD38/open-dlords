#pragma once

#include "engine/data/attachment_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/formats/data_tables.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace odl::level {

// The sockets that the game's code refers to by number when it dresses a creature (1.5C `0047e580`).
enum Socket : std::uint8_t {
    RightHand = 0,
    LeftHand = 1,
    Helm = 10,
    // The sockets of a party member's shield and shoulder pieces.
    MembersShield = 15,
    RightShoulder = 16,
    LeftShoulder = 17,
    RightUpperArm = 18,
    LeftUpperArm = 19,
    Gem = 20,
    Hair = 23,
};

// The game numbers the monsters it places from this value, after the party.
inline constexpr std::uint32_t first_placed_creature = 8;
inline constexpr std::uint32_t first_party_member = 0;

inline constexpr std::size_t max_worn = 10;
inline constexpr std::size_t max_attachments = 16;

// An item that a creature wears or holds, as it is drawn.
struct Attachment {
    std::uint16_t item = 0;
    // Index in the table of item models.
    std::uint16_t model = 0;
    // The socket (bone) it is attached to. Without one it is a head piece worn in place of hair: a model on the
    // body's own skeleton that takes the body's pose.
    std::optional<std::uint8_t> socket;

    bool operator==(const Attachment&) const = default;
};

// The game's data tables on what creatures wear.
struct GearTables {
    const data::ItemTable& items;
    const data::ItemModelTable& models;
    const data::AttachmentTable& attachments;
    const data::BodyTextureTable& textures;
};

// Returns a number from 0 to 99.
using Roll = std::function<std::uint32_t()>;

// A `Roll` that gives the same sequence for the same seed.
Roll seeded_roll(std::uint32_t seed);

// The items a monster starts with, from its record (1.5C `00492700`, `00492790`). Each gear piece is kept with the
// piece's chance. When two pieces for one placement are kept, the later one wins. There is one roll for every piece
// that has a placement.
std::vector<std::uint16_t> rolled_gear(const formats::MonsterRecord& record, const Roll& roll);

// The id of the item that a monster fights with, 0 for none (1.5C `0053ad20`).
std::uint16_t weapon_of(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                        const data::ItemTable& items);
// The reach of that weapon if it is a melee weapon, else its range, in world units. 0 without a weapon.
float weapon_reach(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                   const data::ItemTable& items);

// The item number of the first held shield, 0 for none.
std::uint16_t shield_of(std::span<const std::uint16_t> worn, const data::ItemTable& items);
// The armour rating of the held shield, 0 for none (1.5C `0047e580`).
int shield_rating(std::span<const std::uint16_t> worn, const data::ItemTable& items);

// The attachments drawn for the items that a monster wears (1.5C `0047e580`, `00510920`), each with the model the
// game attaches for the creature's body. A piece without a model or a socket in the game is skipped. A monster that
// the game dresses like a party member also gets the hair of its body (1.5C `00482500`), as its helm leaves it.
std::vector<Attachment> attachments_of(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                                       const GearTables& tables);

// Whether the game dresses monsters with this body like party members: their armour is texture swaps on the body, and
// they have hair of their own.
bool dressed_as_the_party(std::int32_t body);

// The texture swaps of a monster's body (1.5C `0047e580`), in the game's order: when two swap the same texture, the
// first wins. `kind` is the index of the monster's record.
std::vector<data::TextureSwap> texture_swaps_of(const formats::MonsterRecord& record, std::uint16_t kind,
                                                std::span<const std::uint16_t> worn, const GearTables& tables);

// The armour kind on each part of a party member's body, 0 for none.
using WornArmour = std::array<std::uint8_t, data::BodyTextureTable::armour_parts>;

// What the game needs to dress a party member, besides its body.
struct MembersDress {
    std::uint8_t people = 0;
    bool woman = false;
    data::Look look{};
    // The items it wears, in order.
    std::span<const std::uint16_t> worn{};
};

// The attachments of a party member for the items it wears (1.5C `004825a0`, `00510920`), with the hair of its look.
// A helm and a pair of shoulder pieces use the model for the member's people and sex, and any other piece has one
// model. The first melee weapon goes in the hand of socket 0 and the second in the other. Magic weapons that can be
// used in melee count as melee weapons. A ranged or thrown weapon is not shown.
// shortcut: only the first `max_worn` items, as for a monster; raise the limit once a member can wear more.
std::vector<Attachment> attachments_of_member(std::int32_t body, const MembersDress& dress,
                                              const GearTables& tables);

// The armour kind on each part of a member's body, from what it wears: when two items cover one part, the later wins.
WornArmour armour_of_member(std::span<const std::uint16_t> worn, const GearTables& tables);

// The texture swaps of a party member's body, from its look and its armour (1.5C `004825a0`, `00481390`): when two
// swap the same texture, the first wins. Empty for a body that no member has.
std::vector<data::TextureSwap> texture_swaps_of_member(std::int32_t body, data::Look look, const WornArmour& armour,
                                                       const data::BodyTextureTable& textures);

// The hair of a creature with this body (1.5C `00482500`). It depends on what the shown helm leaves of the hair and,
// for a party member, on its look. Empty when the game has no hair, no model or no socket for it.
std::optional<Attachment> hair_of(std::int32_t body, data::Look look, std::size_t helm_kind, const GearTables& tables);

// Whether the game draws a monster mirrored (1.5C `0047dff0`): a monster with an odd number, unless the code excludes
// its body. A party member, numbered below the monsters, has a mirroring flag of its own instead.
bool mirrored(std::uint32_t creature_number, std::int32_t body, const data::AttachmentTable& attachments);

} // namespace odl::level
