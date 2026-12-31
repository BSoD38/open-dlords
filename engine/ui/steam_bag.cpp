#include "engine/ui/steam_bag.h"

#include "engine/ui/player_frame.h"
#include "engine/ui/steam_layout.h"

#include <cmath>
#include <string_view>

namespace odl::ui {

namespace {

// In pixels of Steam's layout from the top left corner of a bag, and the pieces in texels of the texture.
constexpr Rect panel{0.0F, 0.0F, 319.0F, 268.0F};
constexpr Rect gold_panel{0.0F, 282.0F, 319.0F, 23.0F};
constexpr Rect lit_cross{5.0F, 315.0F, 17.0F, 17.0F};
constexpr Rect cross{278.0F, 8.0F, 17.0F, 17.0F};
constexpr Rect first_slot{23.0F, 33.0F, 52.0F, 52.0F};
constexpr float slot_step = 55.0F;
constexpr std::size_t slots_in_a_row = 5;
// Of the texture of the highlights, 1 pixel inside the slot.
constexpr Rect lit_square{90.0F, 63.0F, 50.0F, 50.0F};
constexpr float gold_line = 279.0F;

Rect bag_place(std::size_t opened_before) {
    constexpr std::size_t bags_in_a_column = 3;
    return {951.0F - 329.0F * static_cast<float>(opened_before / bags_in_a_column),
            631.0F - 278.0F * static_cast<float>(opened_before % bags_in_a_column), panel.width, panel.height};
}

bool is_on(const Rect& place, float x, float y) {
    return x >= place.x && x < place.x + place.width && y >= place.y && y < place.y + place.height;
}

} // namespace

Rect SteamBags::slot_place(std::size_t opened_before, std::size_t slot) {
    const auto bag = bag_place(opened_before);
    return {bag.x + first_slot.x + slot_step * static_cast<float>(slot % slots_in_a_row),
            bag.y + first_slot.y + slot_step * static_cast<float>(slot / slots_in_a_row), first_slot.width,
            first_slot.height};
}

void SteamBags::add(std::vector<Sprite>& sprites, std::span<const Bag> bags, int gold,
                    const std::optional<Press>& lit, float screen_width, float screen_height) const {
    const SteamLayout layout(screen_width, screen_height);
    const auto put = [&](std::uint32_t from, const Rect& source, float x, float y) {
        sprites.push_back({from, source, layout.on_screen({x, y, source.width, source.height}), Filter::Linear});
    };
    // A line of white text that stands on `y`.
    const auto write = [&](const Font& font, std::string_view text, float x, float y) {
        add_text(sprites, font, text, x * layout.across + layout.margin, y * layout.down, {1.0F, 1.0F, 1.0F, 1.0F},
                 {layout.across, layout.down});
    };
    // Steam `004a2210`: a capital at the start of each word.
    const auto& worded = PlayerFrame::shown_name;

    for (std::size_t opened_before = 0; opened_before < bags.size(); ++opened_before) {
        const auto& bag = bags[opened_before];
        const auto place = bag_place(opened_before);
        put(texture.number, panel, place.x, place.y);
        const auto title = worded(titles.at(bag.number));
        write(title_font, title, place.x + 152.0F - std::trunc(width_of(title_font, title) / 2.0F), place.y + 19.0F);
        if (opened_before == 0) {
            const auto amount = std::to_string(gold);
            put(texture.number, gold_panel, place.x, place.y + panel.height);
            write(title_font, worded(gold_word), place.x + 28.0F, place.y + gold_line);
            write(gold_font, amount, place.x + 284.0F - width_of(gold_font, amount), place.y + gold_line);
        }
        for (std::size_t i = 0; i < bag.slots.size(); ++i) {
            const auto& slot = bag.slots[i];
            const auto at = slot_place(opened_before, i);
            if (slot.icon) {
                put(slot.icon->texture, slot.icon->source, at.x, at.y);
            }
            if (slot.count) {
                const auto text = *slot.count < 1000 ? std::to_string(*slot.count) : "***";
                write(count_font, text, at.x + 42.0F - width_of(count_font, text), at.y + 14.0F);
            }
            if (lit == Press{Press::On::Slot, bag.number, i}) {
                put(highlight.number, lit_square, at.x + 1.0F, at.y + 1.0F);
            }
        }
        if (lit == Press{Press::On::Cross, bag.number}) {
            put(texture.number, lit_cross, place.x + cross.x, place.y + cross.y);
        }
    }
}

std::optional<SteamBags::Press> SteamBags::pressed(std::span<const std::size_t> bags, float x, float y,
                                                   float screen_width, float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    for (std::size_t opened_before = 0; opened_before < bags.size(); ++opened_before) {
        const std::size_t bag = bags[opened_before];
        auto place = bag_place(opened_before);
        place.height += opened_before == 0 ? gold_panel.height : 0.0F;
        if (!is_on(place, across, down)) {
            continue;
        }
        if (is_on(cross, across - place.x, down - place.y)) {
            return Press{Press::On::Cross, bag};
        }
        for (std::size_t slot = 0; slot < slot_count; ++slot) {
            if (is_on(slot_place(opened_before, slot), across, down)) {
                return Press{Press::On::Slot, bag, slot};
            }
        }
        return Press{Press::On::Bag, bag};
    }
    return std::nullopt;
}

void add_on_the_pointer(std::vector<Sprite>& sprites, const Region& held, float x, float y, float screen_width,
                        float screen_height) {
    const auto size =
        SteamLayout(screen_width, screen_height).on_screen({0.0F, 0.0F, held.source.width, held.source.height});
    sprites.push_back({held.texture, held.source, {x, y, size.width, size.height}, Filter::Linear});
}

} // namespace odl::ui
