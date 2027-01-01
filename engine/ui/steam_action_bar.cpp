#include "engine/ui/steam_action_bar.h"

#include "engine/ui/steam_canvas.h"

#include <algorithm>
#include <cmath>

namespace odl::ui {

namespace {

using On = SteamActionBar::Press::On;

// The pieces in texels of their texture, and the places in pixels of Steam's layout.
constexpr Rect whole_bar{0.0F, 56.0F, 1280.0F, 72.0F};
constexpr Rect second_row_plate{311.0F, 11.0F, 660.0F, 44.0F};

constexpr Rect left_end{111.0F, 150.0F, 17.0F, 56.0F};
constexpr Rect right_end{135.0F, 150.0F, 17.0F, 56.0F};
constexpr Rect no_weapon{160.0F, 150.0F, 65.0F, 70.0F};
constexpr Rect slot_key_plate{62.0F, 150.0F, 14.0F, 15.0F};
constexpr Rect window_key_plate{78.0F, 150.0F, 14.0F, 15.0F};
constexpr Rect first_window_button{2.0F, 52.0F, 36.0F, 39.0F};
constexpr float bag_buttons_top = 94.0F;
// Across, from a button to that of an open window or bag.
constexpr float to_the_open_one = 246.0F;
constexpr Rect glow{6.0F, 150.0F, 52.0F, 56.0F};
constexpr Rect grey_shield{248.0F, 150.0F, 31.0F, 37.0F};
constexpr Rect gold_shield{248.0F, 190.0F, 31.0F, 37.0F};
constexpr Rect grey_pointer{285.0F, 150.0F, 31.0F, 37.0F};
constexpr Rect gold_pointer{285.0F, 190.0F, 31.0F, 37.0F};

// Of the texture of the highlights, 1 pixel inside the slot.
constexpr Rect used_square{32.0F, 63.0F, 50.0F, 50.0F};
constexpr Rect lit_square{90.0F, 63.0F, 50.0F, 50.0F};

constexpr std::array<const char*, SteamActionBar::slot_count> slot_keys{
    "1",  "2",  "3",  "4",  "5",  "6",  "7",  "8",  "9",  "0",   "-",   "=",
    "f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12"};

constexpr Rect weapon_place{246.0F, 966.0F, 52.0F, 52.0F};
constexpr Rect block_mode_place{10.0F, 926.0F, 31.0F, 37.0F};
constexpr Rect pointer_mode_place{49.0F, 926.0F, 31.0F, 37.0F};

Rect slot_place(std::size_t slot) {
    return {307.0F + 56.0F * static_cast<float>(slot % SteamActionBar::slots_in_a_row),
            slot < SteamActionBar::slots_in_a_row ? 966.0F : 902.0F, 52.0F, 52.0F};
}

Rect button_place(float first, std::size_t number) {
    return {first + 39.0F * static_cast<float>(number), 976.0F, first_window_button.width, first_window_button.height};
}
Rect window_place(std::size_t window) { return button_place(5.0F, window); }
Rect bag_place(std::size_t bag) { return button_place(1044.0F, bag); }

// In the order of the art. That of the third bag is the last one.
Rect button_piece(std::size_t at, bool is_open) {
    auto piece = first_window_button;
    piece.x += 41.0F * static_cast<float>(at) + (is_open ? to_the_open_one : 0.0F);
    return piece;
}

bool shows(const SteamActionBar::State& state, std::size_t slot) {
    return slot < SteamActionBar::slots_in_a_row || state.slots[slot].icon || state.shows_empty_slots;
}

// How strong the glow is: it comes for a second, goes for a second, and is away for a third one.
float glow_at(float seconds) {
    const float since = std::fmod(seconds, 3.0F);
    return std::max(1.0F - std::abs(since - 1.0F), 0.0F);
}

void put_faded(std::vector<Sprite>& sprites, const SteamCanvas& canvas, const Texture& texture, const Rect& source,
               float x, float y, float alpha) {
    canvas.put(texture.number, source, x, y);
    // The colours of the texture are multiplied by its alpha.
    sprites.back().colour = {alpha, alpha, alpha, alpha};
}

// A clock that loses its square clockwise from the top as the wait goes by. Steam `004f80c0`.
void add_shade(std::vector<Sprite>& sprites, const SteamCanvas& canvas, const Texture& texture, const Rect& slot,
               float wait) {
    constexpr int cells = 172;
    constexpr int cells_in_a_row = 22;
    const int cell = std::clamp(static_cast<int>((1.0F - wait) * static_cast<float>(cells)), 0, cells - 1);
    const Rect source{2.0F + 46.0F * static_cast<float>(cell % cells_in_a_row),
                      2.0F + 46.0F * static_cast<float>(cell / cells_in_a_row), 44.0F, 44.0F};
    put_faded(sprites, canvas, texture, source, slot.x + 4.0F, slot.y + 4.0F, 154.0F / 255.0F);
}

} // namespace

void SteamActionBar::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Press>& lit,
                         float screen_width, float screen_height) const {
    const SteamLayout layout(screen_width, screen_height);
    const SteamCanvas canvas(sprites, layout);

    if (state.shows_empty_slots) {
        canvas.put(bar.number, second_row_plate, 311.0F, 907.0F);
    }
    canvas.put(bar.number, whole_bar, 0.0F, 952.0F);
    if (layout.margin > 0.0F) {
        canvas.put(buttons.number, left_end, -15.0F, 968.0F);
        canvas.put(buttons.number, right_end, 1278.0F, 968.0F);
    }

    if (state.weapon) {
        canvas.put(state.weapon->texture, state.weapon->source, weapon_place.x, weapon_place.y);
        if (lit == Press{On::Weapon}) {
            canvas.put(highlight.number, lit_square, weapon_place.x + 1.0F, weapon_place.y + 1.0F);
        }
        canvas.put(buttons.number, slot_key_plate, weapon_place.x + 1.0F, weapon_place.y + 36.0F);
        canvas.write_centred(font, "Q", weapon_place.x + 5.0F, weapon_place.y + 45.0F);
    } else {
        canvas.put(buttons.number, no_weapon, 242.0F, 954.0F);
    }

    for (std::size_t i = 0; i < state.slots.size(); ++i) {
        if (!shows(state, i)) {
            continue;
        }
        const auto& slot = state.slots[i];
        const auto place = slot_place(i);
        if (slot.icon) {
            canvas.put(slot.icon->texture, slot.icon->source, place.x, place.y);
            if (!slot.is_usable) {
                add_shade(sprites, canvas, shade, place, 1.0F);
            } else {
                const bool is_used = state.used == i;
                if (!is_used && lit == Press{On::Slot, i}) {
                    canvas.put(highlight.number, lit_square, place.x + 1.0F, place.y + 1.0F);
                }
                if (slot.wait > 0.0F) {
                    add_shade(sprites, canvas, shade, place, slot.wait);
                }
                if (is_used) {
                    canvas.put(highlight.number, used_square, place.x + 1.0F, place.y + 1.0F);
                }
            }
            if (slot.count) {
                const auto text = *slot.count < 1000 ? std::to_string(*slot.count) : "***";
                canvas.write_ending(font, text, place.x + 42.0F, place.y + 14.0F);
            }
        }
        canvas.put(buttons.number, slot_key_plate, place.x + 1.0F, place.y + 36.0F);
        canvas.write_centred(slot.has_red_key ? red_font : font, slot_keys[i], place.x + 5.0F, place.y + 45.0F);
    }

    for (std::size_t window = 0; window < window_count; ++window) {
        const auto place = window_place(window);
        canvas.put(buttons.number, button_piece(window, state.windows[window].is_open), place.x, place.y);
        canvas.put(buttons.number, window_key_plate, place.x - 2.0F, place.y + 27.0F);
        canvas.write_centred(font, window_keys[window], place.x + 2.0F, place.y + 35.0F);
    }
    const float strength = glow_at(state.seconds);
    for (std::size_t window = 0; window < window_count; ++window) {
        const auto place = window_place(window);
        if (strength > 0.0F && (state.windows[window].is_open || state.windows[window].has_news)) {
            put_faded(sprites, canvas, buttons, glow, place.x - 8.0F, place.y - 8.0F, strength);
        }
        if (lit == Press{On::Window, window}) {
            canvas.put(buttons.number, glow, place.x - 8.0F, place.y - 8.0F);
        }
    }

    for (std::size_t bag = 0; bag < bag_count; ++bag) {
        static constexpr std::array<std::size_t, bag_count> in_the_art{0, 1, 5, 2, 3, 4};
        const auto place = bag_place(bag);
        auto piece = button_piece(in_the_art[bag], state.open_bags[bag]);
        piece.y = bag_buttons_top;
        canvas.put(buttons.number, piece, place.x, place.y);
    }
    for (std::size_t bag = 0; bag < bag_count; ++bag) {
        const auto place = bag_place(bag);
        for (const bool glows : {state.open_bags[bag], lit == Press{On::Bag, bag}}) {
            if (glows) {
                canvas.put(buttons.number, glow, place.x - 8.0F, place.y - 8.0F);
            }
        }
    }

    const bool has_gold_shield = state.is_blocking || !state.is_point_and_click;
    canvas.put(buttons.number, has_gold_shield ? gold_shield : grey_shield, block_mode_place.x, block_mode_place.y);
    canvas.put(buttons.number, state.is_point_and_click ? gold_pointer : grey_pointer, pointer_mode_place.x,
               pointer_mode_place.y);
}

std::optional<SteamActionBar::Press> SteamActionBar::pressed(const State& state, float x, float y, float screen_width,
                                                             float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    if (state.weapon && contains(weapon_place, across, down)) {
        return Press{On::Weapon};
    }
    for (std::size_t slot = 0; slot < slot_count; ++slot) {
        if (shows(state, slot) && contains(slot_place(slot), across, down)) {
            return Press{On::Slot, slot};
        }
    }
    for (std::size_t window = 0; window < window_count; ++window) {
        if (contains(window_place(window), across, down)) {
            return Press{On::Window, window};
        }
    }
    for (std::size_t bag = 0; bag < bag_count; ++bag) {
        if (contains(bag_place(bag), across, down)) {
            return Press{On::Bag, bag};
        }
    }
    if (contains(block_mode_place, across, down)) {
        return Press{On::BlockMode};
    }
    if (contains(pointer_mode_place, across, down)) {
        return Press{On::PointerMode};
    }
    return std::nullopt;
}

} // namespace odl::ui
