#include "engine/ui/moon_bridge_page.h"

#include "engine/ui/collectors_canvas.h"

#include <cmath>
#include <string_view>

namespace odl::ui {

namespace {

// In pixels of the layout, from the corner of the frame.
constexpr float title_x = 158.0F;
constexpr float title_y = 33.0F;
constexpr float dial_caption_x = 76.0F;
constexpr float name_x = 222.0F;
constexpr float here_name_y = 63.0F;
constexpr float listed_name_y = 143.0F;
constexpr float listed_name_width = 97.0F;
constexpr float row_x = 165.0F;
constexpr float here_row_y = 86.0F;
constexpr float listed_row_y = 166.0F;
constexpr float dial_x = 19.0F;
constexpr float dial_y = 86.0F;
constexpr float rune_step = 40.0F;
constexpr std::size_t dial_columns = 3;
constexpr Rect previous_arrow{153.0F, 140.0F, 17.0F, 17.0F};
constexpr Rect next_arrow{275.0F, 140.0F, 17.0F, 17.0F};
constexpr Rect cross{264.0F, 15.0F, 29.0F, 29.0F};
constexpr float lit_cross_x = 268.0F;
constexpr float lit_cross_y = 17.0F;

struct Point {
    float x;
    float y;
};

Point corner_of(const Texture& frame, const CollectorsLayout& layout) {
    return {std::trunc(layout.width / 2.0F) - std::trunc(frame.width / 2.0F),
            CollectorsLayout::height / 2.0F - std::trunc(frame.height / 2.0F)};
}

Point dial_place(std::size_t rune) {
    return {dial_x + rune_step * static_cast<float>(rune % dial_columns),
            dial_y + rune_step * static_cast<float>(rune / dial_columns)};
}

std::string rune_file(std::size_t rune, std::string_view ending) {
    std::string file = "interface/MoonRunes/moongate_rune";
    file += static_cast<char>('A' + rune);
    file += ending;
    return file;
}

} // namespace

std::string MoonBridgePage::dark_rune_file(std::size_t rune) { return rune_file(rune, "_drk.bmp"); }

std::string MoonBridgePage::lit_rune_file(std::size_t rune) { return rune_file(rune, ".bmp"); }

// 1.5C `004ea3a0` sets the areas in this order (`0049d5e0`), and the first one that has the pointer answers.
std::optional<MoonBridgePage::Press> MoonBridgePage::pressed(const State& state, float x, float y, float screen_width,
                                                             float screen_height) const {
    if (state.is_departing) {
        return std::nullopt;
    }
    const CollectorsLayout layout(screen_width, screen_height);
    const auto corner = corner_of(frame, layout);
    const float across = x / layout.scale - corner.x;
    const float down = y / layout.scale - corner.y;
    if (contains(previous_arrow, across, down)) {
        return Press{Action::Previous};
    }
    if (contains(next_arrow, across, down)) {
        return Press{Action::Next};
    }
    // Every rune answers over the size of the first dark bitmap.
    const auto& size = dark_runes.front();
    for (std::uint8_t rune = 0; rune < rune_count; ++rune) {
        const auto place = dial_place(rune);
        if (state.known[rune] && !state.picked[rune] &&
            contains({place.x, place.y, size.width, size.height}, across, down)) {
            return Press{Action::Pick, rune};
        }
    }
    return contains(cross, across, down) ? std::optional(Press{Action::Close}) : std::nullopt;
}

void MoonBridgePage::add(std::vector<Sprite>& sprites, const State& state, float x, float y, float screen_width,
                         float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const auto corner = corner_of(frame, layout);
    const auto centred = [&](std::string_view text, float middle, float top) {
        canvas.write_centred(text_font, text, corner.x + middle, corner.y + top);
    };
    const auto add_row = [&](const Bridge& bridge, float top) {
        for (std::size_t i = 0; i < bridge_runes; ++i) {
            if (bridge.runes[i] < rune_count) {
                canvas.put(dark_runes[bridge.runes[i]], corner.x + row_x + rune_step * static_cast<float>(i),
                           corner.y + top);
            }
        }
    };
    canvas.put(frame, corner.x, corner.y);
    centred(to_ascii_upper(title), title_x, title_y);
    centred(to_ascii_upper(dial_caption), dial_caption_x, here_name_y);
    centred(state.here.name, name_x, here_name_y);
    add_row(state.here, here_row_y);
    // The game cuts the name as its string has it, and puts what is left in capitals.
    const auto& listed = state.listed.name;
    centred(to_ascii_upper(listed.substr(0, count_fitting(text_font, listed, listed_name_width))), name_x,
            listed_name_y);
    add_row(state.listed, listed_row_y);
    for (std::size_t rune = 0; rune < rune_count; ++rune) {
        if (state.known[rune]) {
            const auto place = dial_place(rune);
            canvas.put((state.picked[rune] ? lit_runes : dark_runes)[rune], corner.x + place.x, corner.y + place.y);
        }
    }
    if (pressed(state, x, y, screen_width, screen_height) == Press{Action::Close}) {
        canvas.put(lit_cross, corner.x + lit_cross_x, corner.y + lit_cross_y);
    }
}

} // namespace odl::ui
