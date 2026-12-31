#include "engine/ui/steam_lock_screen.h"

#include "engine/formats/text.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/steam_layout.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace odl::ui {

namespace {

// In pixels of Steam's layout from the top left corner of the panel, and the pieces in texels of the texture.
constexpr float panel_left = 760.0F;
constexpr float panel_top = 296.0F;
constexpr Rect panel{0.0F, 0.0F, 380.0F, 433.0F};
constexpr Rect ring_area{52.0F, 205.0F, 272.0F, 38.0F};
constexpr float place_step = 39.0F;
constexpr Rect bash_bar{602.0F, 196.0F, 155.0F, 13.0F};
constexpr float bash_bar_x = 156.0F;
constexpr float bash_bar_y = 134.0F;
// What lights a button under the pointer, and the place of the first button.
constexpr Rect lit_button{621.0F, 161.0F, 112.0F, 27.0F};
constexpr Rect first_button{225.0F, 335.0F, 112.0F, 27.0F};
constexpr float button_step = 26.0F;
constexpr std::size_t button_count = 3;
constexpr Rect lit_cross{411.0F, 189.0F, 17.0F, 17.0F};
constexpr Rect cross{324.0F, 32.0F, 17.0F, 17.0F};
constexpr Rect to_find_frame{411.0F, 226.0F, 56.0F, 56.0F};
constexpr Rect first_to_find{52.0F, 259.0F, 56.0F, 56.0F};
constexpr Rect first_lockpick{44.0F, 352.0F, 56.0F, 56.0F};
constexpr float square_step = 54.0F;
constexpr float symbol_inset = 8.0F;
// Of the texture of the highlights: the square around what the pointer is over and around the lockpick that is
// chosen, 1 pixel inside the place.
constexpr Rect lit_square{90.0F, 63.0F, 50.0F, 50.0F};
// The symbols are in three rows of the texture: blue-grey, coloured and golden.
enum class SymbolSet : std::uint8_t { Plain, Coloured, Golden };
constexpr Rect symbol_source(std::uint8_t symbol, SymbolSet set) {
    return {406.0F + 40.0F * static_cast<float>(symbol), 16.0F + 40.0F * static_cast<float>(set), 38.0F, 38.0F};
}
constexpr float label_x = 66.0F;
constexpr float value_x = 159.0F;
constexpr float first_line = 90.0F;
constexpr float line_step = 18.0F;
constexpr float caption_line = 188.0F;
constexpr float hint_x = 126.0F;

// Steam `004a20f0`: the letters a to z, and the character codes from 0xE0 on.
std::string in_capitals(std::string_view text) {
    constexpr char32_t small_to_capital = 0x20;
    std::string capitals;
    while (!text.empty()) {
        char32_t code = formats::take_code_point(text);
        if ((code >= 'a' && code <= 'z') || (code >= 0xE0 && code <= 0xFF)) {
            code -= small_to_capital;
        }
        formats::append_utf8(capitals, code);
    }
    return capitals;
}

// The chance that the screen words as a difficulty, in percent.
int ease_of(const LockScreen::Attempt& attempt) {
    const bool one_to_find = attempt.to_find.size() == 1 && !attempt.automatic;
    return std::clamp(attempt.chance + (one_to_find ? 40 : 0), 1, 99);
}

SteamLockScreen::Word difficulty_of(int ease) {
    if (ease < 25) {
        return SteamLockScreen::VeryHard;
    }
    if (ease < 50) {
        return SteamLockScreen::Hard;
    }
    return ease < 75 ? SteamLockScreen::Moderate : SteamLockScreen::Easy;
}

constexpr std::array<LockScreen::Action, button_count> buttons{LockScreen::Action::Start, LockScreen::Action::Bash,
                                                               LockScreen::Action::Leave};

} // namespace

void SteamLockScreen::add(std::vector<Sprite>& sprites, const Attempt& attempt, const std::optional<Press>& lit,
                          float screen_width, float screen_height) const {
    // The panel is in the area of 4:3 in the middle of the screen. Each side of a rectangle on the screen is
    // rounded by itself.
    const SteamLayout layout(screen_width, screen_height);
    const auto placed = [&](float x, float y, float width, float height) {
        return Rect{std::round((panel_left + x) * layout.across) + layout.margin,
                    std::round((panel_top + y) * layout.down), std::round(width * layout.across),
                    std::round(height * layout.down)};
    };
    const auto put = [&](const Texture& from, const Rect& source, float x, float y) {
        sprites.push_back({from.number, source, placed(x, y, source.width, source.height), Filter::Linear});
    };
    const auto fill = [&](const Rect& place, const Colour& colour) {
        sprites.push_back({white.number,
                           {0.0F, 0.0F, 1.0F, 1.0F},
                           placed(place.x, place.y, place.width, place.height),
                           Filter::Nearest,
                           colour});
    };
    // A line of white text that stands on `y`.
    const auto write = [&](const Font& font, std::string_view text, float x, float y) {
        add_text(sprites, font, text, (panel_left + x) * layout.across + layout.margin,
                 (panel_top + y) * layout.down, {1.0F, 1.0F, 1.0F, 1.0F}, {layout.across, layout.down});
    };
    // With its middle at `x`, by a half of its width that is a whole number.
    const auto centred = [&](const Font& font, std::string_view text, float x, float y) {
        write(font, text, x - std::trunc(width_of(font, text) / 2.0F), y);
    };
    const auto is_lit = [&](Action action, std::size_t index = 0) { return lit == Press{action, index}; };
    // Steam `004a2210`: a capital at the start of each word.
    const auto& worded = PlayerFrame::shown_name;
    const bool lock = attempt.effect == 0;
    const bool in_countdown = attempt.countdown > 0.0F;
    const float pointer = attempt.position * place_step;

    put(texture, panel, 0.0F, 0.0F);
    centred(title_font, worded(words[lock ? PickLock : DisarmTrap]), 184.0F, 46.0F);
    const std::array<Word, 4> labels{lock ? Lock : Trap, Level, Difficulty, BashPercent};
    for (std::size_t line = 0; line < labels.size(); ++line) {
        write(label_font, worded(words[labels[line]]), label_x, first_line + line_step * static_cast<float>(line));
    }
    const auto effect =
        static_cast<std::size_t>(std::clamp(attempt.effect, 0, static_cast<int>(LockScreen::effect_count) - 1));
    write(value_font, worded(lock ? words[attempt.jammed ? Jammed : Locked] : effects[effect]), value_x, first_line);
    write(value_font, std::to_string(attempt.level), value_x, first_line + line_step);
    const int ease = ease_of(attempt);
    write(value_font,
          words[difficulty_of(ease)] + " (" + std::to_string(ease) + "%/" + std::to_string(attempt.bash_chance) + "%)",
          value_x, first_line + 2.0F * line_step);
    if (attempt.bash_progress > 0) {
        const int whole = static_cast<int>(bash_bar.width);
        const int filled = std::clamp(whole * attempt.bash_progress / 100, 1, whole);
        put(texture, {bash_bar.x, bash_bar.y, static_cast<float>(filled), bash_bar.height}, bash_bar_x, bash_bar_y);
    }
    centred(value_font, std::to_string(attempt.bash_progress) + '%', 233.0F, first_line + 3.0F * line_step);

    const std::array<Word, button_count> button_words{lock ? Picklock : Disarm, Bash, Leave};
    for (std::size_t i = 0; i < button_count; ++i) {
        const float y = button_step * static_cast<float>(i);
        if (is_lit(buttons[i])) {
            put(texture, lit_button, first_button.x, first_button.y + y);
        }
        centred(value_font, in_capitals(words[button_words[i]]), 278.0F, 351.0F + y);
    }
    if (is_lit(Action::Close)) {
        put(texture, lit_cross, cross.x, cross.y);
    }
    // The seconds left before the pointer runs, or Go while it runs, at both sides of the caption.
    if (in_countdown || attempt.running) {
        const auto beside = in_countdown ? std::to_string((attempt.milliseconds_left() - 1) / 1000 + 1) : words[Go];
        centred(countdown_font, beside, 91.0F, caption_line);
        centred(countdown_font, beside, 286.0F, caption_line);
    }
    const Word caption = in_countdown ? StartIn : attempt.running ? DisarmNow : TrapDevices;
    centred(caption_font, worded(words[caption]), 184.0F, caption_line);
    centred(caption_font, worded(words[Lockpicks]), 122.0F, 342.0F);

    for (std::size_t place = 0; place < LockScreen::ring_places; ++place) {
        const float x = place_step * static_cast<float>(place);
        if (attempt.ring[place] < LockScreen::symbol_count) {
            const bool reached = attempt.running && x <= std::trunc(pointer);
            put(texture, symbol_source(attempt.ring[place], reached ? SymbolSet::Coloured : SymbolSet::Plain),
                ring_area.x + x, ring_area.y);
        }
    }
    if (const int alpha = attempt.cover_alpha(); alpha > 0) {
        fill(ring_area, {0.0F, 0.0F, 0.0F, static_cast<float>(std::min(alpha, 255)) / 255.0F});
    }
    if (attempt.running) {
        fill({ring_area.x, ring_area.y, std::clamp(std::trunc(pointer), 1.0F, ring_area.width), ring_area.height},
             LockScreen::pointer_colour);
    }
    for (std::size_t i = 0; i < attempt.to_find.size(); ++i) {
        const float x = first_to_find.x + square_step * static_cast<float>(i);
        put(texture, to_find_frame, x, first_to_find.y);
        if (is_lit(Action::Pick, i)) {
            put(highlight, lit_square, x + 1.0F, first_to_find.y + 1.0F);
        }
        if (attempt.to_find[i].symbol < LockScreen::symbol_count) {
            const bool found = attempt.running && attempt.to_find[i].found;
            put(texture, symbol_source(attempt.to_find[i].symbol, found ? SymbolSet::Golden : SymbolSet::Coloured),
                x + symbol_inset, first_to_find.y + symbol_inset);
        }
    }
    for (std::size_t i = 0; i < attempt.lockpicks.size(); ++i) {
        if (!attempt.lockpicks[i]) {
            continue;
        }
        const float x = first_lockpick.x + square_step * static_cast<float>(i);
        const auto& icon = attempt.lockpicks[i]->source;
        sprites.push_back({attempt.lockpicks[i]->texture, icon,
                           placed(x, first_lockpick.y, icon.width, icon.height), Filter::Linear});
        if (attempt.chosen_lockpick == i) {
            put(highlight, lit_square, x + 1.0F, first_lockpick.y + 1.0F);
        }
        if (is_lit(Action::Choose, i)) {
            put(highlight, lit_square, x + 1.0F, first_lockpick.y + 1.0F);
        }
    }
    if (attempt.to_find.size() == 1 && !attempt.automatic) {
        write(value_font, worded(words[HintAbove]), hint_x, 275.0F);
        write(value_font, worded(words[HintBeside]), hint_x, 300.0F);
    }
}

// Steam `0044cf50` gives the screen its places to press as it draws (`004b5930`).
std::optional<SteamLockScreen::Press> SteamLockScreen::pressed(const Attempt& attempt, float x, float y,
                                                               float screen_width, float screen_height) const {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across - panel_left;
    const float down = y / layout.down - panel_top;
    // `first`, or the place that is `index` steps of `step` across or down from it.
    const auto on = [&](const Rect& first, float step_across = 0.0F, float step_down = 0.0F, std::size_t index = 0) {
        const float left = first.x + step_across * static_cast<float>(index);
        const float top = first.y + step_down * static_cast<float>(index);
        return across >= left && across < left + first.width && down >= top && down < top + first.height;
    };
    for (std::size_t i = 0; i < button_count; ++i) {
        if ((attempt.can_start() || buttons[i] == Action::Leave) && on(first_button, 0.0F, button_step, i)) {
            return Press{buttons[i]};
        }
    }
    if (on(cross)) {
        return Press{Action::Close};
    }
    if (attempt.automatic) {
        return std::nullopt;
    }
    if (attempt.running) {
        for (std::size_t i = 0; i < attempt.to_find.size(); ++i) {
            if (!attempt.to_find[i].found && on(first_to_find, square_step, 0.0F, i)) {
                return Press{Action::Pick, i};
            }
        }
        return std::nullopt;
    }
    for (std::size_t i = 0; i < attempt.lockpicks.size(); ++i) {
        if (attempt.lockpicks[i] && on(first_lockpick, square_step, 0.0F, i)) {
            return Press{Action::Choose, i};
        }
    }
    return std::nullopt;
}

} // namespace odl::ui
