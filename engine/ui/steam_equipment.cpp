#include "engine/ui/steam_equipment.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

#include <cmath>

namespace odl::ui {

namespace {

// The pieces in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect window{0.0F, 0.0F, 500.0F, 598.0F};
constexpr float window_x = 16.0F;
constexpr float window_y = 152.0F;
constexpr Rect lit_cross{18.0F, 612.0F, 17.0F, 17.0F};
constexpr Rect cross{462.0F, 174.0F, 17.0F, 17.0F};
constexpr Rect panel_of_numbers{13.0F, 654.0F, 207.0F, 91.0F};
constexpr Rect panel_of_points{242.0F, 637.0F, 211.0F, 108.0F};
constexpr Rect lit_down{238.0F, 608.0F, 30.0F, 25.0F};
constexpr Rect lit_up{302.0F, 608.0F, 30.0F, 25.0F};
// Of the texture of the highlights, 1 pixel inside the slot.
constexpr Rect lit_square{90.0F, 63.0F, 50.0F, 50.0F};

// The six rows of the attributes and of the numbers. The first of each.
constexpr float row_step = 18.0F;
constexpr Rect attribute_row{68.0F, 224.0F, 190.0F, 17.0F};
constexpr Rect number_row{288.0F, 224.0F, 190.0F, 17.0F};
constexpr Rect arrow_down{258.0F, 224.0F, 27.0F, 17.0F};
constexpr Rect arrow_up{318.0F, 224.0F, 27.0F, 17.0F};
constexpr float first_line = 237.0F;

constexpr float slot_side = 52.0F;
constexpr std::size_t slots_per_column = 7;

// Where a description ends, to the right and below.
constexpr float description_right = 1260.0F;
constexpr float description_bottom = 924.0F;

Rect in_row(const Rect& first, std::size_t row) {
    return {first.x, first.y + row_step * static_cast<float>(row), first.width, first.height};
}

} // namespace

Rect SteamEquipment::slot_place(std::size_t slot) {
    return {slot < slots_per_column ? 45.0F : 434.0F, 349.0F + 55.0F * static_cast<float>(slot % slots_per_column),
            slot_side, slot_side};
}

void SteamEquipment::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
                         float screen_width, float screen_height) const {
    using Kind = Spot::Kind;
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    const auto& worded = PlayerFrame::shown_name;

    canvas.put(texture.number, window, window_x, window_y);
    const float heading_x = 122.0F - SteamCanvas::half_of(name_font, state.heading[0]);
    canvas.write(name_font, state.heading[0], heading_x, 176.0F);
    canvas.write(level_font, state.heading[1], heading_x, 192.0F);
    if (state.points) {
        canvas.put(texture.number, panel_of_points, 258.0F, 224.0F);
    } else {
        canvas.put(texture.number, panel_of_numbers, 268.0F, 242.0F);
    }

    for (std::size_t i = 0; i < attribute_count; ++i) {
        const float line = first_line + row_step * static_cast<float>(i);
        const auto value = std::to_string(state.attributes[i].value);
        canvas.write(label_font, worded(attributes[i]), 68.0F, line);
        if (!state.points) {
            canvas.write_ending(attribute_font, value, 240.0F, line);
            continue;
        }
        canvas.write_centred(attribute_font, value, 299.0F, line);
        if (lit == Spot{Kind::ArrowDown, i}) {
            canvas.put(texture.number, lit_down, 254.0F, in_row(arrow_down, i).y - 3.0F);
        } else if (lit == Spot{Kind::ArrowUp, i}) {
            canvas.put(texture.number, lit_up, 318.0F, in_row(arrow_up, i).y - 3.0F);
        }
    }

    const auto write_pair = [&](Word word, float x, const std::string& value, float right, float line) {
        canvas.write(label_font, worded(words[word]), x, line);
        canvas.write_ending(value_font, value, right, line);
    };
    const auto fraction_text = [](int now, int most) { return std::to_string(now) + '/' + std::to_string(most); };
    write_pair(Health, 114.0F, fraction_text(state.hit_points, state.max_hit_points), 243.0F, 699.0F);
    write_pair(Mana, 114.0F, fraction_text(state.mana, state.max_mana), 243.0F, 717.0F);
    write_pair(Armour, 286.0F, std::to_string(state.armour), 415.0F, 699.0F);
    write_pair(Experience, 286.0F, std::to_string(state.experience), 415.0F, 717.0F);

    if (state.points) {
        canvas.write_centred(label_font, worded(words[Points]), 414.0F, first_line);
        canvas.write_centred(value_font, std::to_string(*state.points), 412.0F, 282.0F);
    } else {
        for (std::size_t i = 0; i < number_count; ++i) {
            const float line = first_line + row_step * static_cast<float>(i);
            canvas.write(label_font, worded(numbers[i]), 288.0F, line);
            canvas.write_ending(value_font, state.numbers[i], 460.0F, line);
        }
    }

    for (std::size_t i = 0; i < slot_count; ++i) {
        const auto place = slot_place(i);
        if (const auto& icon = state.icons[i]) {
            canvas.put(icon->texture, icon->source, place.x, place.y);
        }
        if (lit == Spot{Kind::Slot, i}) {
            canvas.put(highlight.number, lit_square, place.x + 1.0F, place.y + 1.0F);
        }
    }
    if (lit == Spot{Kind::Cross}) {
        canvas.put(texture.number, lit_cross, cross.x, cross.y);
    }
    if (figure.width > 0.0F) {
        // As wide as it is high on any screen, unlike the window.
        const SteamLayout layout(screen_width, screen_height);
        const float width = std::ceil(figure_area.width * layout.down);
        const float middle = (figure_area.x + figure_area.width / 2.0F) * layout.across + layout.margin;
        sprites.push_back({figure.number,
                           {0.0F, 0.0F, figure.width, figure.height},
                           {std::round(middle - width / 2.0F), std::round(figure_area.y * layout.down), width,
                            std::ceil(figure_area.height * layout.down)},
                           Filter::Linear});
    }
}

// Steam `004f8f40`, `004f8ff0`.
void SteamEquipment::describe(std::vector<Sprite>& sprites, const Spot& spot, const SteamItemFrame& frame,
                              float screen_width, float screen_height) const {
    using Kind = Spot::Kind;
    if (spot.kind == Kind::Window || spot.kind == Kind::Cross || spot.kind == Kind::Slot) {
        return;
    }
    std::vector<FrameLine> lines;
    for (const auto& line : (spot.kind == Kind::Number ? about_numbers : about_attributes).at(spot.number)) {
        lines.push_back({line, lines.empty() ? FrameLine::Title : FrameLine::Gold});
    }
    if (!lines.empty()) {
        frame.add(sprites, lines, -description_right, -description_bottom, screen_width, screen_height);
    }
}

std::optional<SteamEquipment::Spot> SteamEquipment::pressed(const State& state, float x, float y, float screen_width,
                                                            float screen_height) {
    using Kind = Spot::Kind;
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    if (!contains({window_x, window_y, window.width, window.height}, across, down)) {
        return std::nullopt;
    }
    if (contains(cross, across, down)) {
        return Spot{Kind::Cross};
    }
    for (std::size_t i = 0; i < attribute_count; ++i) {
        if (contains(in_row(attribute_row, i), across, down)) {
            return Spot{Kind::Attribute, i};
        }
        if (state.points && state.attributes[i].put_in > 0 && contains(in_row(arrow_down, i), across, down)) {
            return Spot{Kind::ArrowDown, i};
        }
        if (state.points.value_or(0) > 0 && contains(in_row(arrow_up, i), across, down)) {
            return Spot{Kind::ArrowUp, i};
        }
        if (!state.points && contains(in_row(number_row, i), across, down)) {
            return Spot{Kind::Number, i};
        }
    }
    for (std::size_t i = 0; i < slot_count; ++i) {
        if (contains(slot_place(i), across, down)) {
            return Spot{Kind::Slot, i};
        }
    }
    return Spot{};
}

} // namespace odl::ui
