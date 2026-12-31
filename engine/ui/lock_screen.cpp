#include "engine/ui/lock_screen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace odl::ui {

namespace {

// The height of the screen that the Collector's Edition lays its interface out on.
constexpr float layout_height = 600.0F;
constexpr float above_the_lower_edge = 32.0F;
// In pixels of the layout, from the top left corner of the frame.
constexpr Rect shade{24.0F, 65.0F, 308.0F, 146.0F};
constexpr Rect ring_area{37.0F, 127.0F, 195.0F, 27.0F};
constexpr float place_step = 28.0F;
// The width that the frame has for the word of the odds.
constexpr float odds_word_room = 40.0F;
constexpr float chosen_item_x = 254.0F;
constexpr float chosen_item_y = 69.0F;
constexpr float button_x = 247.0F;
constexpr float button_y = 106.0F;
constexpr float button_step = 24.0F;
constexpr std::size_t button_count = 4;
constexpr float countdown_x = 287.0F;
constexpr float to_find_x = 32.0F;
constexpr float to_find_y = 164.0F;
constexpr float to_find_step = 42.0F;
constexpr float symbol_inset = 5.0F;
constexpr float shade_alpha = 128.0F / 255.0F;
constexpr Colour pointer_colour{224.0F / 255.0F, 0.0F, 0.0F, 128.0F / 255.0F};

std::string file_of(const char* format, std::size_t number) {
    std::array<char, 48> name{};
    std::snprintf(name.data(), name.size(), format, number);
    return name.data();
}

// 1.5C `0048a660`: the letters a to z alone.
std::string in_capitals(std::string text) {
    std::ranges::transform(text, text.begin(), [](char letter) {
        return letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
    });
    return text;
}

// The scale of the layout on the screen, and the top left corner of the frame in pixels of the layout.
struct Placed {
    float scale;
    float left;
    float top;
};
Placed placed(const Texture& frame, float screen_width, float screen_height) {
    const float scale = screen_height / layout_height;
    return {scale, std::trunc(screen_width / scale / 2.0F) - std::trunc(frame.width / 2.0F),
            layout_height - frame.height - above_the_lower_edge};
}

// Whether the three buttons above LEAVE are there.
bool can_start(const LockScreen::Attempt& attempt) {
    return !attempt.running && attempt.countdown <= 0.0F && !(attempt.effect == 0 && attempt.jammed);
}

int odds_of(const LockScreen::Attempt& attempt) {
    const int count = static_cast<int>(attempt.to_find.size());
    int odds = attempt.chance;
    if (attempt.automatic) {
        for (int symbol = 1; symbol < count; ++symbol) {
            odds = odds * attempt.chance / 100;
        }
    } else {
        odds += (3 - count) * 10;
    }
    return std::clamp(odds, 1, 99);
}

} // namespace

std::string LockScreen::plain_symbol_file(std::size_t symbol) {
    return file_of("interface/traps/DEVGD_bw%02zu.bmp", symbol);
}

std::string LockScreen::coloured_symbol_file(std::size_t symbol) {
    return file_of("interface/traps/DEVGD_clr%02zu.bmp", symbol);
}

void LockScreen::add(std::vector<Sprite>& sprites, const Attempt& attempt, float screen_width,
                     float screen_height) const {
    const auto [scale, left, top] = placed(frame, screen_width, screen_height);
    const auto filter = scale == std::floor(scale) ? Filter::Nearest : Filter::Linear;
    const auto put = [&](const Texture& texture, float x, float y) {
        sprites.push_back({texture.number,
                           {0.0F, 0.0F, texture.width, texture.height},
                           {(left + x) * scale, (top + y) * scale, texture.width * scale, texture.height * scale},
                           filter});
    };
    const auto fill = [&](const Rect& place, const Colour& colour) {
        sprites.push_back({white.number,
                           {0.0F, 0.0F, 1.0F, 1.0F},
                           {(left + place.x) * scale, (top + place.y) * scale, place.width * scale,
                            place.height * scale},
                           Filter::Nearest,
                           colour});
    };
    // `narrowed` multiplies the width of the text.
    const auto write = [&](const Font& font, std::string_view text, float x, float y, float narrowed = 1.0F) {
        add_text(sprites, font, text, (left + x) * scale, (top + y) * scale, {1.0F, 1.0F, 1.0F, 1.0F},
                 {scale * narrowed, scale});
    };
    // With its middle at `x`, by a half of its width that is a whole number.
    const auto centred = [&](const Font& font, std::string_view text, float x, float y) {
        write(font, text, x - std::trunc(width_of(font, text) / 2.0F), y);
    };
    const auto symbol_of = [&](std::uint8_t symbol, bool coloured) -> const Texture* {
        return symbol < symbol_count ? &(coloured ? coloured_symbols : plain_symbols)[symbol] : nullptr;
    };
    const bool lock = attempt.effect == 0;
    const bool in_countdown = attempt.countdown > 0.0F;
    const int milliseconds_left = static_cast<int>(std::ceil(attempt.countdown * 1000.0F));
    const float pointer = attempt.position * place_step;

    fill(shade, {0.0F, 0.0F, 0.0F, shade_alpha});
    put(frame, 0.0F, 0.0F);
    write(label_font, words[Trap], 37.0F, 75.0F);
    write(label_font, words[Level], 37.0F, 100.0F);
    // The word of Steam's install is wider than its place.
    const float odds_word_width = width_of(label_font, words[Odds]);
    write(label_font, words[Odds], 143.0F, 100.0F,
          odds_word_width > odds_word_room ? odds_word_room / odds_word_width : 1.0F);
    centred(value_font, in_capitals(words[lock ? PickLock : DisarmTrap]), std::trunc(frame.width / 2.0F), 36.0F);
    const auto effect = static_cast<std::size_t>(std::clamp(attempt.effect, 0, static_cast<int>(effect_count) - 1));
    write(value_font, in_capitals(lock ? words[attempt.jammed ? Jammed : Locked] : effects[effect]), 86.0F, 75.0F);
    centred(value_font, std::to_string(attempt.level), 103.0F, 100.0F);
    centred(value_font, std::to_string(odds_of(attempt)) + '%', 209.0F, 100.0F);

    // Before the buttons, which cover what an icon has below its upper 37 pixels.
    if (attempt.chosen_item) {
        const auto& source = attempt.chosen_item->source;
        sprites.push_back({attempt.chosen_item->texture,
                           source,
                           {(left + chosen_item_x) * scale, (top + chosen_item_y) * scale, source.width * scale,
                            source.height * scale},
                           filter});
    }
    const std::array<Word, button_count> button_words{lock ? Picklock : Disarm, Bash, Inventory, Leave};
    for (std::size_t i = 0; i < button_count; ++i) {
        if (can_start(attempt) || button_words[i] == Leave) {
            const float y = button_y + button_step * static_cast<float>(i);
            put(button, button_x, y);
            centred(label_font, words[button_words[i]], button_x + std::trunc(button.width / 2.0F), y + 6.0F);
        }
    }
    // The 3 for the third second before the pointer runs, the 2, the 1, and the GO! while it runs.
    const int seconds_left = (milliseconds_left - 1) / 1000;
    if (in_countdown ? seconds_left < 3 : attempt.running) {
        const auto& shown = countdown[in_countdown ? static_cast<std::size_t>(2 - seconds_left) : 3];
        put(shown, countdown_x - std::trunc(shown.width / 2.0F), ring_area.y);
    }
    for (std::size_t place = 0; place < ring_places; ++place) {
        const float x = place_step * static_cast<float>(place);
        if (const auto* symbol = symbol_of(attempt.ring[place], attempt.running && x <= std::trunc(pointer))) {
            put(*symbol, ring_area.x + x, ring_area.y);
        }
    }
    if (!attempt.running || attempt.automatic) {
        const int alpha = (in_countdown ? milliseconds_left * 255 / 3000 : 255) - attempt.inspect_chance * 255 / 100;
        if (alpha > 0) {
            fill(ring_area, {0.0F, 0.0F, 0.0F, static_cast<float>(std::min(alpha, 255)) / 255.0F});
        }
    }
    if (attempt.running) {
        fill({ring_area.x, ring_area.y, std::clamp(std::trunc(pointer), 1.0F, ring_area.width), ring_area.height},
             pointer_colour);
    }
    for (std::size_t i = 0; i < attempt.to_find.size(); ++i) {
        const bool found = attempt.running && attempt.to_find[i].found;
        const float x = to_find_x + to_find_step * static_cast<float>(i);
        put(found ? gold_frame : grey_frame, x, to_find_y);
        if (const auto* symbol = symbol_of(attempt.to_find[i].symbol, found)) {
            put(*symbol, x + symbol_inset, to_find_y + symbol_inset);
        }
    }
    if (attempt.to_find.size() == 1 && !attempt.automatic) {
        write(hint_font, words[HintAbove], 72.0F, 163.0F);
        write(hint_font, words[HintBeside], 74.0F, 182.0F);
    }
}

// 1.5C `0043f0b0` gives the screen its places to press as it draws (`0049d5e0`).
std::optional<LockScreen::Press> LockScreen::pressed(const Attempt& attempt, float x, float y, float screen_width,
                                                     float screen_height) const {
    const auto [scale, left, top] = placed(frame, screen_width, screen_height);
    const float across = x / scale - left;
    const float down = y / scale - top;
    const auto on = [&](const Texture& texture, float texture_x, float texture_y) {
        return across >= texture_x && across < texture_x + texture.width && down >= texture_y &&
               down < texture_y + texture.height;
    };
    constexpr std::array<Action, button_count> buttons{Action::Start, Action::Bash, Action::Inventory, Action::Leave};
    for (std::size_t i = 0; i < button_count; ++i) {
        if ((can_start(attempt) || buttons[i] == Action::Leave) &&
            on(button, button_x, button_y + button_step * static_cast<float>(i))) {
            return Press{buttons[i]};
        }
    }
    if (attempt.running && !attempt.automatic) {
        for (std::size_t i = 0; i < attempt.to_find.size(); ++i) {
            const float frame_x = to_find_x + to_find_step * static_cast<float>(i);
            if (!attempt.to_find[i].found && on(gold_frame, frame_x, to_find_y)) {
                return Press{Action::Pick, i};
            }
        }
    }
    return std::nullopt;
}

} // namespace odl::ui
