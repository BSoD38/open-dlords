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

// The sockets that the game's code names by number where it dresses a creature (1.5C `0047e580`).
enum Socket : std::uint8_t {
    RightHand = 0,
    LeftHand = 1,
    Helm = 10,
    // Where a member of the party carries its shield, and its shoulder pieces.
    MembersShield = 15,
    RightShoulder = 16,
    LeftShoulder = 17,
    RightUpperArm = 18,
    LeftUpperArm = 19,
    Gem = 20,
    Hair = 23,
};

// The game numbers the monsters it places from here, after the party.
inline constexpr std::uint32_t first_placed_creature = 8;
inline constexpr std::uint32_t first_party_member = 0;

inline constexpr std::size_t max_worn = 10;
inline constexpr std::size_t max_attachments = 16;

// An item that a creature wears or holds, as it is drawn.
struct Attachment {
    std::uint16_t item = 0;
    // A number of the table of item models.
    std::uint16_t model = 0;
    // The socket (bone) it is attached to. Without one it is a head piece worn in place of
    // hair, a model on the body's own skeleton that takes the body's pose.
    std::optional<std::uint8_t> socket;

    bool operator==(const Attachment&) const = default;
};

// The game's tables about what a creature wears.
struct GearTables {
    const data::ItemTable& items;
    const data::ItemModelTable& models;
    const data::AttachmentTable& attachments;
    const data::BodyTextureTable& textures;
};

// A number from 0 to 99.
using Roll = std::function<std::uint32_t()>;

// Rolls that are the same whenever they are made of the same seed.
Roll seeded_roll(std::uint32_t seed);

// The items a monster of a record starts with (1.5C `00492700`, `00492790`): of each piece of
// its gear by the piece's chance, and of two pieces for one placement the later that comes up.
// It rolls once for every piece that has a placement.
std::vector<std::uint16_t> rolled_gear(const formats::MonsterRecord& record, const Roll& roll);

// The number of the item that a monster fights with, 0 for none (1.5C `0053ad20`).
std::uint16_t weapon_of(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                        const data::ItemTable& items);
// How far it strikes with that, or shoots with one for that, in world units. 0 without one.
float weapon_reach(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                   const data::ItemTable& items);

// The number of the first shield that it holds, 0 for none.
std::uint16_t shield_of(std::span<const std::uint16_t> worn, const data::ItemTable& items);
// The rating of the shield that it holds, 0 for none (1.5C `0047e580`).
int shield_rating(std::span<const std::uint16_t> worn, const data::ItemTable& items);

// What a monster of a record shows of the items it wears (1.5C `0047e580`, `00510920`): each
// with the model the game attaches for a creature of its body. A piece the game has no model
// or no socket for is skipped. A monster that the game dresses as it dresses the party has
// the hair of its body besides (1.5C `00482500`), as the helm it wears leaves it.
std::vector<Attachment> attachments_of(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                                       const GearTables& tables);

// The bodies of the monsters that the game dresses as it dresses the party: their armour is
// texture swaps on the body, and they have hair of their own.
bool dressed_as_the_party(std::int32_t body);

// The texture swaps of a monster's body (1.5C `0047e580`), in the order in which the game
// takes them: of two for one texture, the first counts. `kind` is the number of its record.
std::vector<data::TextureSwap> texture_swaps_of(const formats::MonsterRecord& record, std::uint16_t kind,
                                                std::span<const std::uint16_t> worn, const GearTables& tables);

// The kind of armour that a member of the party wears on each part of its body: 0 on a part
// that wears none.
using WornArmour = std::array<std::uint8_t, data::BodyTextureTable::armour_parts>;

// What the game dresses a member of the party by, besides its body.
struct MembersDress {
    std::uint8_t people = 0;
    bool woman = false;
    data::Look look{};
    // The items it wears, in their order.
    std::span<const std::uint16_t> worn{};
};

// What a member of the party shows of the items it wears (1.5C `004825a0`, `00510920`), with the hair of
// its looks. A helm and a pair of shoulder pieces have the model of its people and its sex, and any other
// piece its own. The first weapon for blows is in the hand of socket 0 and the second in the other, and
// one to shoot or to throw with in neither.
// shortcut: the first `max_worn` items alone, as for a monster; lift that with the first member that
// wears more.
std::vector<Attachment> attachments_of_member(std::int32_t body, const MembersDress& dress,
                                              const GearTables& tables);

// The kind of armour on each part of a member's body, by what it wears: of two items on one part, that
// of the later.
WornArmour armour_of_member(std::span<const std::uint16_t> worn, const GearTables& tables);

// The texture swaps of the body of a member of the party, by its looks and its armour (1.5C
// `004825a0`, `00481390`): of two for one texture, the first counts. None for a body that no
// member has.
std::vector<data::TextureSwap> texture_swaps_of_member(std::int32_t body, data::Look look, const WornArmour& armour,
                                                       const data::BodyTextureTable& textures);

// The hair of a creature of a body (1.5C `00482500`), by what the helm it shows leaves of the
// hair and, for a member of the party, by its looks. Nothing where the game has no hair, no
// model or no socket for it.
std::optional<Attachment> hair_of(std::int32_t body, data::Look look, std::size_t helm_kind, const GearTables& tables);

// Whether the game draws a monster mirrored (1.5C `0047dff0`): one of an odd number, unless
// its body is one that the code leaves as it is. A member of the party, whose number is below
// those of the monsters, is mirrored by a mark of its own and not by this.
bool mirrored(std::uint32_t creature_number, std::int32_t body, const data::AttachmentTable& attachments);

} // namespace odl::level
