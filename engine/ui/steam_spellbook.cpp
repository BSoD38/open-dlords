#include "engine/ui/steam_spellbook.h"

#include "engine/formats/text.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

namespace odl::ui {

namespace {

using Kind = SteamSpellbook::Spot::Kind;

// The pieces in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect window{0.0F, 0.0F, 612.0F, 557.0F};
constexpr Rect tab_frame{112.0F, 575.0F, 65.0F, 64.0F};
constexpr Rect arrow_back{176.0F, 601.0F, 34.0F, 26.0F};
constexpr Rect arrow_on{220.0F, 601.0F, 34.0F, 26.0F};
constexpr Rect lit_arrow_back{255.0F, 594.0F, 45.0F, 40.0F};
constexpr Rect lit_arrow_on{300.0F, 594.0F, 45.0F, 40.0F};
constexpr Rect lit_cross{5.0F, 608.0F, 17.0F, 17.0F};
constexpr Rect spell_frame{37.0F, 576.0F, 59.0F, 59.0F};
// Of the texture of the highlights.
constexpr Rect lit_square{90.0F, 63.0F, 50.0F, 50.0F};

constexpr Rect back_place{498.0F, 647.0F, arrow_back.width, arrow_back.height};
constexpr Rect on_place{544.0F, 647.0F, arrow_on.width, arrow_on.height};
constexpr Rect cross_place{572.0F, 174.0F, lit_cross.width, lit_cross.height};
constexpr float column_step = 288.0F;
constexpr float icon_side = 52.0F;
constexpr float icon_inset = 3.0F;

struct Tab {
    float top;
    // The column of its icon in the texture. The grey one of a closed tab is 46 further.
    float icon;
};
constexpr std::array<Tab, SteamSpellbook::tab_count> tabs{
    {{334.0F, 438.0F}, {402.0F, 530.0F}, {470.0F, 622.0F}, {538.0F, 714.0F}, {248.0F, 346.0F}, {624.0F, 806.0F}}};

Rect tab_place(std::size_t tab) { return {613.0F, tabs[tab].top, tab_frame.width, tab_frame.height}; }

// Of its frame.
Rect spell_place(std::size_t spell) {
    const auto column = static_cast<float>(spell / SteamSpellbook::rows_per_column);
    const auto row = static_cast<float>(spell % SteamSpellbook::rows_per_column);
    return {67.0F + column_step * column, 326.0F + 64.0F * row, spell_frame.width, spell_frame.height};
}

Rect icon_place(const Rect& frame) { return {frame.x + icon_inset, frame.y + icon_inset, icon_side, icon_side}; }

} // namespace

Rect SteamSpellbook::reagent_place(std::size_t reagent) {
    constexpr std::size_t reagents_per_column = 24;
    constexpr std::size_t reagents_per_row = 4;
    constexpr float step = 57.0F;
    const std::size_t place = reagent % reagents_per_column;
    return {62.0F + step * static_cast<float>(place % reagents_per_row) +
                column_step * static_cast<float>(reagent / reagents_per_column),
            295.0F + step * static_cast<float>(place / reagents_per_row), spell_frame.width, spell_frame.height};
}

void SteamSpellbook::add(std::vector<Sprite>& sprites, const State& state, const std::optional<Spot>& lit,
                         float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    // Steam `004a2210`: a capital at the start of each word.
    const auto& worded = PlayerFrame::shown_name;
    const auto put = [&](const Rect& source, const Rect& place) {
        canvas.put(texture.number, source, place.x, place.y);
    };
    const auto put_icon = [&](const std::optional<Region>& icon, const Rect& frame) {
        put(spell_frame, frame);
        if (icon) {
            const auto place = icon_place(frame);
            canvas.put(icon->texture, icon->source, place.x, place.y);
        }
    };
    put(window, {16.0F, 152.0F});
    const float heading_left = 122.0F - SteamCanvas::half_of(name_font, state.heading[0]);
    canvas.write(name_font, state.heading[0], heading_left, 176.0F);
    canvas.write(player_level_font, state.heading[1], heading_left, 192.0F);

    for (std::size_t tab = 0; tab < tab_count; ++tab) {
        constexpr float grey_icon_further = 46.0F;
        const auto place = tab_place(tab);
        put(tab_frame, place);
        put({tabs[tab].icon + (tab == state.tab ? 0.0F : grey_icon_further), 586.0F, 44.0F, 44.0F},
            {place.x + 4.0F, place.y + 9.0F});
    }
    put(arrow_back, back_place);
    put(arrow_on, on_place);
    if (lit == Spot{Kind::PageBack}) {
        put(lit_arrow_back, {492.0F, 640.0F});
    } else if (lit == Spot{Kind::PageOn}) {
        put(lit_arrow_on, {539.0F, 640.0F});
    } else if (lit == Spot{Kind::Cross}) {
        put(lit_cross, cross_place);
    }

    const bool has_reagents = state.tab == reagents_tab;
    for (std::size_t column = 0; column < column_count; ++column) {
        const float middle = (has_reagents ? 172.0F : 177.0F) + column_step * static_cast<float>(column);
        canvas.write_centred(title_font, worded(titles.at(state.tab)), middle, 263.0F);
        if (state.tab < school_count) {
            const auto level = std::to_string(column_count * state.page + column + 1);
            canvas.write_centred(level_font, formats::filled(level_words, {level}), middle, 281.0F);
        }
    }
    if (has_reagents) {
        for (std::size_t i = 0; i < state.reagents.size(); ++i) {
            const auto& [icon, count] = state.reagents[i];
            const auto place = reagent_place(i);
            put_icon(icon, place);
            if (count > 0) {
                canvas.write_ending(count_font, std::to_string(count), place.x + 45.0F, place.y + 45.0F);
            }
            if (lit == Spot{Kind::Reagent, i}) {
                canvas.put(highlight.number, lit_square, place.x + 4.0F, place.y + 4.0F);
            }
        }
        return;
    }
    for (std::size_t i = 0; i < state.spells.size(); ++i) {
        if (const auto& spell = state.spells[i]) {
            const auto place = spell_place(i);
            put_icon(spell->icon, place);
            canvas.write(spell->is_known ? spell_font : unknown_spell_font, worded(spell->name), place.x + 65.0F,
                         place.y + 16.0F);
        }
    }
}

std::optional<SteamSpellbook::Spot> SteamSpellbook::pressed(const State& state, float x, float y, float screen_width,
                                                            float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const auto is_on = [&, across = (x - layout.margin) / layout.across, down = y / layout.down](const Rect& place) {
        return contains(place, across, down);
    };
    if (is_on(cross_place)) {
        return Spot{Kind::Cross};
    }
    if (is_on(back_place)) {
        return Spot{Kind::PageBack};
    }
    if (is_on(on_place)) {
        return Spot{Kind::PageOn};
    }
    for (std::size_t tab = 0; tab < tab_count; ++tab) {
        if (is_on(tab_place(tab))) {
            return Spot{Kind::Tab, tab};
        }
    }
    if (state.tab == reagents_tab) {
        for (std::size_t i = 0; i < reagent_count; ++i) {
            if (is_on(icon_place(reagent_place(i)))) {
                return Spot{Kind::Reagent, i};
            }
        }
        return std::nullopt;
    }
    for (std::size_t i = 0; i < state.spells.size(); ++i) {
        if (state.spells[i] && state.spells[i]->is_known && is_on(icon_place(spell_place(i)))) {
            return Spot{Kind::Spell, i};
        }
    }
    return std::nullopt;
}

} // namespace odl::ui
