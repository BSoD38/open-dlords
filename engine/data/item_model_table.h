#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// What an item is drawn as where it lies in the world: a file of grn_model, which the game opens
// as `ModelTable::opened_file` has it, and the scale an object of it starts with.
struct ItemModel {
    // Empty for a number without a model.
    std::string file;
    float scale = 0;

    bool operator==(const ItemModel&) const = default;
};

// The models of items by the number an item's record names (`ItemRecord::world_model`), which
// the importer takes from the game executable.
struct ItemModelTable {
    static constexpr std::string_view file_name = "item_models.odl";
    static constexpr std::size_t max_models = 4096;

    SourceId source;
    std::vector<ItemModel> models;

    // Null for 0, which stands for no model, and for a number the game has no model for.
    const ItemModel* find(std::size_t number) const;

    static bool valid_model(const ItemModel& model);
    static ItemModelTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
