#pragma once

#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/vec3.h"
#include "engine/level/creatures.h"
#include "engine/level/lighting.h"
#include "engine/model/pose.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace odl::level {

// What its caller asks of the game as it makes an item (1.5C `0050e1b0`). The game makes an item
// of the overworld with both and one that a level's object file places with neither.
enum ItemFlag : std::uint32_t {
    // Is set down: see `set_down_in_a_level`. Outside a level, an item stored at the height 0
    // lies `item_over_the_ground` over the ground, and any other where it is stored.
    SetDown = 0x01,
    // Without it, an item of a level that would land higher than the record has it stays where
    // it is.
    MayRise = 0x02,
};

// In world units.
inline constexpr float item_over_the_ground = 128.0F;
// How far over where an item lies its emitter is.
inline constexpr float item_emitter_height = 64.0F;

// Bit of the first option byte of an item in a level's object file: an item that has no emitter
// by what it is gets a column of smoke (1.5C `005100c0`, Steam `005352a0`).
inline constexpr std::uint8_t item_smokes = 0x02;
inline constexpr data::PropEmitterSetup smoke_of_an_item{67, 1.0F, {{128}}};

inline constexpr data::PropEmitterSetup blue_stars{40, 1.0F, {{107}}};

// An item that lies in the world, as the game makes it.
struct LyingItem {
    // Its number in the item table and that of its model in the table of item models.
    std::uint16_t item = 0;
    std::size_t model = 0;
    // In world units, and in the game's units of angle.
    formats::Vec3 position;
    formats::Vec3 angles;
    // The world transform (model-to-world matrix): see `model::world_transform`.
    model::Matrix transform = model::identity;
    // The emitter that it carries, which emits for as long as it lies there.
    std::optional<data::PropEmitterSetup> emitter = std::nullopt;
    // Its number among the objects of its level or of the overworld, 0 for one that is none of them.
    std::uint32_t object = 0;

    bool operator==(const LyingItem&) const = default;
};

struct Lying {
    enum class Refused {
        // Not an item of the table, or one of a model the game has no room for.
        NoSuchItem,
        // An item without a model, which the game makes with nothing to draw.
        NothingToDraw,
    };
    std::optional<LyingItem> item;
    Refused refused = Refused::NoSuchItem;
};

// Nothing for an item without an emitter.
std::optional<CarriedEmitter> carried_emitter(const LyingItem& item);

// The item of a number at the position where the game has it once it is set down.
Lying lying(std::int32_t item, const formats::Vec3& position, const formats::Vec3& angles,
            const data::ItemTable& items, const data::ItemModelTable& models);

// The position of an item of a level that a record with `flags` places at `position`: one that
// is set down rests one world unit above where an object comes to rest there.
formats::Vec3 set_down_in_a_level(const formats::Vec3& position, std::uint32_t flags,
                                  const RestingPosition& resting_position);

struct PlacedItems {
    std::vector<LyingItem> items;
    std::size_t refused = 0;
    std::size_t without_model = 0;
};

// The items of a level's object file, in world units relative to the level's origin: each where
// its record has it.
PlacedItems placed_items(const formats::LevelObjects& objects, const data::ItemTable& items,
                         const data::ItemModelTable& models);

} // namespace odl::level
