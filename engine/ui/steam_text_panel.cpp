#include "engine/ui/steam_text_panel.h"

#include "engine/ui/marked_text.h"
#include "engine/ui/player_frame.h"
#include "engine/ui/steam_canvas.h"

#include <algorithm>

namespace odl::ui {

namespace {

// The pieces in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect panel{0.0F, 0.0F, 448.0F, 323.0F};
constexpr Rect lit_cross{5.0F, 378.0F, 17.0F, 17.0F};
constexpr Rect panel_place{416.0F, 241.0F, panel.width, panel.height};
constexpr Rect cross_place{823.0F, 249.0F, lit_cross.width, lit_cross.height};
constexpr float middle = 639.0F;
constexpr float title_line = 260.0F;
constexpr float name_line = 301.0F;
constexpr float text_left = 454.0F;
constexpr float text_width = 370.0F;

void add_panel(const SteamCanvas& canvas, const Texture& texture, std::optional<SteamTextPanel::Spot> lit) {
    canvas.put(texture.number, panel, panel_place.x, panel_place.y);
    if (lit == SteamTextPanel::Spot::Cross) {
        canvas.put(texture.number, lit_cross, cross_place.x, cross_place.y);
    }
}

// From the first line that follows an `@` on, an empty line comes before each (steam `00502450`).
std::vector<MarkedLine> with_empty_lines(const std::vector<MarkedLine>& lines) {
    constexpr std::size_t max_lines = 32;
    std::vector<MarkedLine> spaced;
    bool in_paragraphs = false;
    for (const auto& line : lines) {
        in_paragraphs = in_paragraphs || line.starts_paragraph;
        if (in_paragraphs) {
            spaced.emplace_back();
        }
        spaced.push_back(line);
    }
    spaced.resize(std::min(spaced.size(), max_lines));
    return spaced;
}

} // namespace

void SteamTextPanel::add_quest(std::vector<Sprite>& sprites, std::string_view name, std::string_view task,
                               std::optional<Spot> lit, float screen_width, float screen_height) const {
    constexpr float first_line = 333.0F;
    constexpr float line_step = 20.0F;
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    add_panel(canvas, texture, lit);
    canvas.write_centred(title_font, PlayerFrame::shown_name(new_quest_title), middle, title_line);
    canvas.write_centred(name_font, PlayerFrame::shown_name(name), middle, name_line);
    float y = first_line;
    for (const auto& line : lines_of(task_font, task, text_width)) {
        canvas.write(task_font, line.text, text_left, y);
        y += line_step;
    }
}

void SteamTextPanel::add_item(std::vector<Sprite>& sprites, std::string_view text, std::optional<Spot> lit,
                              float screen_width, float screen_height) const {
    constexpr float step = 8.0F;
    constexpr float room = 244.0F;
    constexpr float highest_line = 277.0F;
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    add_panel(canvas, texture, lit);
    const auto lines = with_empty_lines(lines_of(text_font, text, text_width));
    const float too_high = std::max(step * static_cast<float>(lines.size()) - room, 0.0F);
    float y = std::max(name_line - too_high, highest_line);
    bool has_title = false;
    for (const auto& line : lines) {
        y += line.starts_paragraph ? step : 0.0F;
        if (!line.is_title) {
            canvas.write(text_font, line.text, text_left, y);
            y += step;
        } else if (has_title) {
            canvas.write_centred(text_font, line.text, middle, y);
        } else {
            canvas.write_centred(title_font, line.text, middle, title_line);
            has_title = true;
        }
    }
}

std::optional<SteamTextPanel::Spot> SteamTextPanel::under(float x, float y, float screen_width,
                                                          float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    if (contains(cross_place, across, down)) {
        return Spot::Cross;
    }
    return contains(panel_place, across, down) ? std::optional(Spot::Panel) : std::nullopt;
}

} // namespace odl::ui
