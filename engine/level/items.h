#pragma once

#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/vec3.h"
#include "engine/level/creatures.h"
#include "engine/model/pose.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace odl::level {

// What the record that places an item asks of the game as it makes the item (1.5C `0050e1b0`):
// the first option of a level's record. The game makes an item of the overworld with both.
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

// The items of a level's object file, in world units relative to the level's origin.
PlacedItems placed_items(const formats::LevelObjects& objects, const data::ItemTable& items,
                         const data::ItemModelTable& models, const formats::LevelBsp& bsp);

} // namespace odl::level
