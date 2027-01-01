#pragma once

#include "engine/ui/collectors_canvas.h"
#include "engine/ui/sprite.h"

#include <optional>

namespace odl::ui {

// An item on the pages of the Collector's Edition: docs/systems/ui/pages-collectors.md#the-pack.
struct PackIcon {
    enum class Charge { None, Crystal, Rune };

    // Its size is that of the place that answers the pointer.
    Region icon;
    // What a crystal or a rune shows its charge by: the icon that it has without one, and what is left of the most.
    Charge charge = Charge::None;
    std::optional<Region> spent{};
    int charges = 0;
    int max_charges = 0;
    // The durability that is lost, in percent.
    int worn_off = 0;
    // The frame around an item that is worn.
    std::optional<Region> frame{};

    float width() const { return icon.source.width; }
    float height() const { return icon.source.height; }
    // `white` is a texture of one opaque white texel. `trimmed` is how many of the outer pixels of the icon do not
    // show. 1.5C `004e1fa0`.
    void add(const CollectorsCanvas& canvas, const Texture& white, float x, float y, float trimmed = 0.0F) const;

private:
    // The first row of the icon with the charge, 0 for a full one and all rows for an empty one.
    float first_charged_row() const;
};

} // namespace odl::ui
