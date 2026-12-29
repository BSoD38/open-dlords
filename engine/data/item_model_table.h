#pragma once

#include "engine/data/source_id.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace odl::data {

// The model of an item lying in the world: a file in grn_model, which the game opens under the name that
// `ModelTable::opened_file` returns, and the initial scale of an object with this model.
struct ItemModel {
    // Empty for a number without a model.
    std::string file;
    float scale = 0;

    bool operator==(const ItemModel&) const = default;
};

// Item models, indexed by the number in an item's record (`ItemRecord::world_model`). The importer takes them from
// the game executable.
struct ItemModelTable {
    static constexpr std::string_view file_name = "item_models.odl";
    static constexpr std::size_t max_models = 4096;

    SourceId source;
    std::vector<ItemModel> models;

    // Null for 0, which means no model, and for a number the game has no model for.
    const ItemModel* find(std::size_t number) const;

    static bool valid_model(const ItemModel& model);
    static ItemModelTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data
