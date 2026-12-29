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

// The flags passed when the game creates an item (1.5C `0050e1b0`). An item of the overworld gets both, and one that
// a level's object file places gets neither.
enum ItemFlag : std::uint32_t {
    // The item is put down on the floor: see `set_down_in_a_level`. Outside a level, an item stored at the height 0
    // lies `item_over_the_ground` over the ground, and any other where it is stored.
    SetDown = 0x01,
    // Without it, an item of a level that would land higher than the record has it stays where
    // it is.
    MayRise = 0x02,
};

// In world units.
inline constexpr float item_over_the_ground = 128.0F;
// The height of an item's emitter above the item.
inline constexpr float item_emitter_height = 64.0F;

// Bit of the first option byte of an item in a level's object file: an item whose type gives it no emitter gets a
// column of smoke (1.5C `005100c0`, Steam `005352a0`).
inline constexpr std::uint8_t item_smokes = 0x02;
inline constexpr data::PropEmitterSetup smoke_of_an_item{67, 1.0F, {{128}}};

inline constexpr data::PropEmitterSetup blue_stars{40, 1.0F, {{107}}};

// An item that lies in the world, as the game creates it.
struct LyingItem {
    // Its id in the item table and the index of its model in the table of item models.
    std::uint16_t item = 0;
    std::size_t model = 0;
    // In world units, and in the game's units of angle.
    formats::Vec3 position;
    formats::Vec3 angles;
    // The world transform (model-to-world matrix): see `model::world_transform`.
    model::Matrix transform = model::identity;
    // Its emitter, which emits for as long as the item lies there.
    std::optional<data::PropEmitterSetup> emitter = std::nullopt;
    // Its object number in its level or the overworld, 0 for an item that is not one of those objects.
    std::uint32_t object = 0;

    bool operator==(const LyingItem&) const = default;
};

struct Lying {
    enum class Refused {
        // The item is not in the table, or the game has no room for its model.
        NoSuchItem,
        // An item without a model, which the game creates but cannot draw.
        NothingToDraw,
    };
    std::optional<LyingItem> item;
    Refused refused = Refused::NoSuchItem;
};

// Empty when the item has no emitter.
std::optional<CarriedEmitter> carried_emitter(const LyingItem& item);

// The item with this id. `position` is where the game has it once it is put down.
Lying lying(std::int32_t item, const formats::Vec3& position, const formats::Vec3& angles,
            const data::ItemTable& items, const data::ItemModelTable& models);

// The final position of a level item that a record with `flags` places at `position`: an item that is set down rests
// one world unit above the resting position there.
formats::Vec3 set_down_in_a_level(const formats::Vec3& position, std::uint32_t flags,
                                  const RestingPosition& resting_position);

struct PlacedItems {
    std::vector<LyingItem> items;
    std::size_t refused = 0;
    std::size_t without_model = 0;
};

// The items of a level's object file, in world units relative to the level's origin, each at the position in its
// record.
PlacedItems placed_items(const formats::LevelObjects& objects, const data::ItemTable& items,
                         const data::ItemModelTable& models);

} // namespace odl::level
