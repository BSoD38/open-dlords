#pragma once

#include "engine/data/attachment_table.h"
#include "engine/data/body_texture_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/formats/data_tables.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace odl::level {

// The sockets that the game's code refers to by number when it dresses a creature (1.5C `0047e580`).
enum Socket : std::uint8_t {
    RightHand = 0,
    LeftHand = 1,
    Helm = 10,
    // The sockets of a player character's shield and shoulder pieces.
    PlayerShield = 15,
    RightShoulder = 16,
    LeftShoulder = 17,
    RightUpperArm = 18,
    LeftUpperArm = 19,
    Gem = 20,
    Hair = 23,
};

// The game numbers the monsters it places from this value, after the player.
inline constexpr std::uint32_t first_placed_creature = 8;
inline constexpr std::uint32_t player_number = 0;
// The creatures that are spawned around the player in mid-play are numbered from this value.
inline constexpr std::uint32_t first_spawned_creature = 0x10000;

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

// For each NPC number, the items that its script can put on its NPC: `formats::npc_equipped_items`.
using ScriptItems = std::map<std::uint16_t, std::vector<std::uint16_t>>;

// The game's data tables on what creatures wear.
struct GearTables {
    const data::ItemTable& items;
    const data::ItemModelTable& models;
    const data::AttachmentTable& attachments;
    const data::BodyTextureTable& textures;
    // Null when no script puts anything on.
    const ScriptItems* script_items = nullptr;
};

// Returns a number from 0 to 99.
using Roll = std::function<std::uint32_t()>;

Roll seeded_roll(std::uint32_t seed);

// The items a monster starts with, from its record (1.5C `00492700`, `00492790`). Each gear piece is kept with the
// piece's chance. When two pieces for one placement are kept, the later one wins. There is one roll for every piece
// that has a placement.
std::vector<std::uint16_t> rolled_gear(const formats::MonsterRecord& record, const Roll& roll);

// The id of the weapon that a monster starts with in its hand, 0 for none, and of the bow or thrown weapon that it
// takes in its hand for a target out of reach, 0 for none (1.5C `0047e580`).
std::uint16_t weapon_of(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                        const data::ItemTable& items);
std::uint16_t ranged_weapon_of(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                               const data::ItemTable& items);
// The id of the melee weapon of its second hand, 0 for none.
std::uint16_t second_weapon_of(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                               const data::ItemTable& items);
// The reach of the weapon in its hand if that is a melee weapon, else its range, in world units (1.5C `0053ad20`). 0
// without a weapon.
float weapon_reach(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                   const data::ItemTable& items);

// The item number of the first held shield, 0 for none.
std::uint16_t shield_of(std::span<const std::uint16_t> worn, const data::ItemTable& items);
// The armour rating of the held shield, 0 for none (1.5C `0047e580`).
int shield_rating(std::span<const std::uint16_t> worn, const data::ItemTable& items);

// The attachments drawn for the items that a monster wears (1.5C `0047e580`, `00510920`), each with the model the
// game attaches for the creature's body type. A piece without a model or a socket in the game is skipped. A monster
// that the game dresses like a player character also gets the hair of its body type (1.5C `00482500`), as its helm
// leaves it.
std::vector<Attachment> attachments_of(const formats::MonsterRecord& record, std::span<const std::uint16_t> worn,
                                       const GearTables& tables);

// The attachments for what a monster holds only at times: its ranged weapon, and the arrow of a bow in the left hand
// (1.5C `00418f80`, `0042c1e0`, `0042c620`). They are drawn once the monster has them in its hands.
std::vector<Attachment> put_away_of(const formats::MonsterRecord& record, std::uint16_t ranged_weapon,
                                    const GearTables& tables);

// The attachments for the items that its script can put on a monster (1.5C `0047ee90`): those of `attachments_of` for
// these items. They are drawn once the script has put the item on.
std::vector<Attachment> script_attachments_of(const formats::MonsterRecord& record, const GearTables& tables);

// Whether the game dresses monsters of this body type like player characters: their armour is texture swaps on the
// body, and they have hair of their own.
bool uses_player_dress(std::int32_t body_type);

// The texture swaps of a monster's body (1.5C `0047e580`), in the game's order: when two swap the same texture, the
// first wins. `kind` is the index of the monster's record.
std::vector<data::TextureSwap> texture_swaps_of(const formats::MonsterRecord& record, std::uint16_t kind,
                                                std::span<const std::uint16_t> worn, const GearTables& tables);

// The armour kind on each part of a player character's body, 0 for none.
using WornArmour = std::array<std::uint8_t, data::BodyTextureTable::armour_parts>;

// What the game needs to dress a player character, besides its body type.
struct PlayerOutfit {
    std::uint8_t people = 0;
    bool is_female = false;
    data::Look look{};
    // The items it wears, in order.
    std::vector<std::uint16_t> worn{};
    // Whether it holds its ranged weapon, and not the first melee weapon.
    bool ranged_in_hand = false;
    // Whether it is drawn mirrored (1.5C `0047dff0`, Steam `00495510`).
    bool is_right_handed = false;

    bool operator==(const PlayerOutfit&) const = default;
};

// The attachments of a player character for the items it wears (1.5C `004825a0`, `00510920`), with the hair of its
// look.
// A helm and a pair of shoulder pieces use the model for the player's people and sex, and any other piece has one
// model. The weapon in hand goes in the hand of socket 0 and a second melee weapon in the other. Magic weapons that can
// be used in melee count as melee weapons. The other worn weapons are not shown.
std::vector<Attachment> attachments_of_player(std::int32_t body_type, const PlayerOutfit& dress,
                                              const GearTables& tables);

// The armour kind on each part of a player's body, from what it wears: when two items cover one part, the later wins.
WornArmour armour_of_player(std::span<const std::uint16_t> worn, const GearTables& tables);

// The texture swaps of a player character's body, from its look and its armour (1.5C `004825a0`, `00481390`): when two
// swap the same texture, the first wins. Empty for a body type that no player has.
std::vector<data::TextureSwap> player_texture_swaps(std::int32_t body_type, data::Look look,
                                                    const WornArmour& armour,
                                                    const data::BodyTextureTable& textures);

// The hair of a creature of this body type (1.5C `00482500`). It depends on what the shown helm leaves of the hair and,
// for a player character, on its look. Empty when the game has no hair, no model or no socket for it.
std::optional<Attachment> hair_of(std::int32_t body_type, data::Look look, std::size_t helm_kind,
                                  const GearTables& tables);

// Whether the game draws a monster mirrored (1.5C `0047dff0`): a monster with an odd number, unless the code excludes
// its body type. A player character, numbered below the monsters, has a mirroring flag of its own instead.
bool mirrored(std::uint32_t creature_number, std::int32_t body_type, const data::AttachmentTable& attachments);

} // namespace odl::level
