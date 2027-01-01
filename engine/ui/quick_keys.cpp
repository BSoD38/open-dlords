#include "engine/ui/quick_keys.h"

#include "engine/ui/collectors_canvas.h"

namespace odl::ui {

namespace {

constexpr float top = 500.0F;
constexpr float large_x = 25.0F;
constexpr float large_y = 13.0F;
constexpr float trimmed = 6.0F;
constexpr float margin = 5.0F;
constexpr float area = 35.0F;
constexpr float max_name_width = 150.0F;

float left_of_the_panel(const CollectorsLayout& layout) { return layout.width - 289.0F; }

float key_x(std::size_t key) { return 105.0F + 45.0F * static_cast<float>(key % 4); }
float key_y(std::size_t key) { return top + 14.0F + 38.0F * static_cast<float>(key / 4); }

} // namespace

std::optional<std::size_t> QuickKeys::under(const State& state, float x, float y, float screen_width,
                                            float screen_height) {
    const CollectorsLayout layout(screen_width, screen_height);
    const float across = x / layout.scale - left_of_the_panel(layout);
    const float down = y / layout.scale;
    if (state.large && contains({large_x, top + large_y, state.large->icon.width(), state.large->icon.height()},
                                across, down)) {
        return large_field;
    }
    for (std::size_t key = 0; key < key_count; ++key) {
        if (state.keys[key] && contains({key_x(key) - margin, key_y(key) - margin, area, area}, across, down)) {
            return key;
        }
    }
    return std::nullopt;
}

void QuickKeys::add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float left = left_of_the_panel(layout);
    canvas.put(panel, left, top);
    if (state.large) {
        state.large->icon.add(canvas, white, left + large_x, top + large_y, trimmed);
        add_name(canvas, *state.large, left);
    }
    for (std::size_t key = 0; key < key_count; ++key) {
        if (const auto& shown = state.keys[key]) {
            canvas.put(shown->icon, left + key_x(key), key_y(key));
            if (shown->count > 0) {
                canvas.write_ending(font, std::to_string(shown->count), left + key_x(key) + 26.0F, key_y(key) + 16.0F);
            }
        }
    }
}

// 1.5C `004e6ea0`.
void QuickKeys::add_name(const CollectorsCanvas& canvas, const Large& large, float left) const {
    constexpr float plate_y = top - 15.0F;
    constexpr float text_y = top - 10.0F;
    constexpr float right_end = 35.0F;
    auto name = with_ascii_capitals(large.name);
    name.resize(count_fitting(font, name, max_name_width));
    const float width = width_of(font, name);
    const float divider_x = left + 50.0F + width;
    const float right_x = divider_x + divider.width;
    canvas.put(Region{plate.number, {0.0F, 0.0F, width + 46.0F, plate.height}}, left + 13.0F, plate_y);
    canvas.put(divider, divider_x, top - 13.0F);
    canvas.put(Region{plate.number, {plate.width - right_end, 0.0F, right_end, plate.height}}, right_x, plate_y);
    canvas.write(font, name, left + 36.0F, text_y);
    canvas.write_centred(font, std::to_string(large.count), right_x + 13.0F, text_y);
}

} // namespace odl::ui
