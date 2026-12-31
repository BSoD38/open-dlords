#include "engine/ui/pack_icon.h"

#include <algorithm>
#include <cmath>

namespace odl::ui {

// 1.5C `004dc3d0`.
float PackIcon::first_charged_row() const {
    if (charge == Charge::None || !spent) {
        return 0.0F;
    }
    const int rows = charge == Charge::Crystal ? 28 : 37;
    const int bottom = charge == Charge::Crystal ? 47 : 55;
    if (max_charges < 1 || charges < 1) {
        return height();
    }
    const int charged = std::max(charges * rows / max_charges, 1);
    return charged < rows ? static_cast<float>(bottom - charged) : 0.0F;
}

void PackIcon::add(const CollectorsCanvas& canvas, const Texture& white, float x, float y) const {
    constexpr Colour wear{240.0F / 255.0F, 0.0F, 0.0F, 64.0F / 255.0F};
    constexpr float inset = 4.0F;
    const float first = std::min(first_charged_row(), height());
    if (first > 0.0F) {
        auto upper = *spent;
        upper.source.height = first;
        canvas.put(upper, x, y);
    }
    if (first < height()) {
        auto lower = icon;
        lower.source.y += first;
        lower.source.height -= first;
        canvas.put(lower, x, y + first);
    }
    if (worn_off > 0) {
        const float worn = std::trunc((height() - 2.0F * inset) * static_cast<float>(std::min(worn_off, 100)) / 100.0F);
        canvas.fill(white, {x + inset, y + height() - inset - worn, width() - 2.0F * inset, worn}, wear);
    }
    if (frame) {
        canvas.put(*frame, x, y);
    }
}

} // namespace odl::ui
