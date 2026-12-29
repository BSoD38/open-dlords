#pragma once

#include "engine/assets/install.h"
#include "engine/assets/tables.h"

#include <cstddef>
#include <set>

namespace odl::assets {

// The models that stand in many parts of the world. A part is a level or a block of the overworld.
struct FrequentModels {
    // Indices in the model table: what props are drawn as, whole and broken, shut and open.
    std::set<std::size_t> props;
    // Indices in the body table.
    std::set<std::size_t> body_types;
};

// Those in at least `least_parts` parts, by the game's object files. A file that cannot be read counts as empty.
FrequentModels frequent_models(const Install& install, const Tables& tables, std::size_t least_parts);

} // namespace odl::assets
