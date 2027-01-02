#include "engine/ui/steam_bag.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

namespace odl::ui {

namespace {

// In pixels of Steam's layout from the top left corner of a bag, and the pieces in texels of the texture.
constexpr Rect panel{0.0F, 0.0F, 319.0F, 268.0F};
constexpr Rect gold_panel{0.0F, 282.0F, 319.0F, 23.0F};
constexpr Rect lit_cross{5.0F, 315.0F, 17.0F, 17.0F};
constexpr Rect cross{278.0F, 8.0F, 17.0F, 17.0F};
constexpr Rect first_slot{23.0F, 33.0F, 52.0F, 52.0F};
constexpr float slot_step = 55.0F;
constexpr std::size_t slots_per_row = 5;
// Of the texture of the highlights, 1 pixel inside the slot.
constexpr Rect lit_square{90.0F, 63.0F, 50.0F, 50.0F};
constexpr float gold_line = 279.0F;

Rect bag_place(std::size_t bag_index) {
    constexpr std::size_t bags_per_column = 3;
    return {951.0F - 329.0F * static_cast<float>(bag_index / bags_per_column),
            631.0F - 278.0F * static_cast<float>(bag_index % bags_per_column), panel.width, panel.height};
}

} // namespace

Rect SteamBags::slot_place(std::size_t bag_index, std::size_t slot) {
    const auto bag = bag_place(bag_index);
    return {bag.x + first_slot.x + slot_step * static_cast<float>(slot % slots_per_row),
            bag.y + first_slot.y + slot_step * static_cast<float>(slot / slots_per_row), first_slot.width,
            first_slot.height};
}

void SteamBags::add(std::vector<Sprite>& sprites, std::span<const Bag> bags, int gold,
                    const std::optional<Press>& lit, float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    // Steam `004a2210`: a capital at the start of each word.
    const auto& worded = PlayerFrame::shown_name;

    for (std::size_t bag_index = 0; bag_index < bags.size(); ++bag_index) {
        const auto& bag = bags[bag_index];
        const auto place = bag_place(bag_index);
        canvas.put(texture.number, panel, place.x, place.y);
        const auto title = worded(titles.at(bag.number));
        canvas.write_centred(title_font, title, place.x + 152.0F, place.y + 19.0F);
        if (bag_index == 0) {
            canvas.put(texture.number, gold_panel, place.x, place.y + panel.height);
            canvas.write(title_font, worded(gold_word), place.x + 28.0F, place.y + gold_line);
            canvas.write_ending(gold_font, std::to_string(gold), place.x + 284.0F, place.y + gold_line);
        }
        for (std::size_t i = 0; i < bag.slots.size(); ++i) {
            const auto& slot = bag.slots[i];
            const auto at = slot_place(bag_index, i);
            if (slot.icon) {
                canvas.put(slot.icon->texture, slot.icon->source, at.x, at.y);
            }
            if (slot.count) {
                const auto text = *slot.count < 1000 ? std::to_string(*slot.count) : "***";
                canvas.write_ending(count_font, text, at.x + 42.0F, at.y + 14.0F);
            }
            if (lit == Press{Press::On::Slot, bag.number, i}) {
                canvas.put(highlight.number, lit_square, at.x + 1.0F, at.y + 1.0F);
            }
        }
        if (lit == Press{Press::On::Cross, bag.number}) {
            canvas.put(texture.number, lit_cross, place.x + cross.x, place.y + cross.y);
        }
    }
}

std::optional<SteamBags::Press> SteamBags::pressed(std::span<const std::size_t> bags, float x, float y,
                                                   float screen_width, float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    for (std::size_t bag_index = 0; bag_index < bags.size(); ++bag_index) {
        const std::size_t bag = bags[bag_index];
        auto place = bag_place(bag_index);
        place.height += bag_index == 0 ? gold_panel.height : 0.0F;
        if (!contains(place, across, down)) {
            continue;
        }
        if (contains(cross, across - place.x, down - place.y)) {
            return Press{Press::On::Cross, bag};
        }
        for (std::size_t slot = 0; slot < slot_count; ++slot) {
            if (contains(slot_place(bag_index, slot), across, down)) {
                return Press{Press::On::Slot, bag, slot};
            }
        }
        return Press{Press::On::Bag, bag};
    }
    return std::nullopt;
}

void add_held_icon(std::vector<Sprite>& sprites, const Region& held, float x, float y, float screen_width,
                   float screen_height) {
    const auto size =
        SteamLayout(screen_width, screen_height).on_screen({0.0F, 0.0F, held.source.width, held.source.height});
    sprites.push_back({held.texture, held.source, {x, y, size.width, size.height}, Filter::Linear});
}

} // namespace odl::ui
