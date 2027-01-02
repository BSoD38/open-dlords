#include "engine/ui/gear_page.h"

namespace odl::ui {

namespace {

constexpr float page_x = 10.0F;
constexpr float page_y = 59.0F;
constexpr Colour dark{0.0F, 0.0F, 0.0F, 144.0F / 255.0F};
constexpr float penalty_x = 160.0F;
constexpr float penalty_y = 178.0F;

struct Place {
    float x;
    float y;
};
// From the corner of the page, as the numbers of `rules::GearPlace` have them.
constexpr std::array<Place, GearPage::place_count> places{{{21, 33},
                                                           {54, 33},
                                                           {21, 66},
                                                           {119, 33},
                                                           {215, 33},
                                                           {248, 33},
                                                           {215, 66},
                                                           {248, 66},
                                                           {21, 104},
                                                           {21, 175},
                                                           {21, 246},
                                                           {21, 317},
                                                           {215, 104},
                                                           {215, 175},
                                                           {215, 246},
                                                           {215, 317}}};

} // namespace

float GearPage::top_of(std::size_t place) { return page_y + places.at(place).y; }

std::optional<std::size_t> GearPage::under(const State& state, float x, float y, float screen_width,
                                           float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    for (std::size_t i = 0; i < place_count; ++i) {
        const auto& icon = state.gear[i];
        if (icon && contains({page_x + places[i].x, page_y + places[i].y, icon->width(), icon->height()},
                             x / layout.scale, y / layout.scale)) {
            return i;
        }
    }
    return std::nullopt;
}

void GearPage::add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const {
    const CollectorsCanvas canvas(sprites, CollectorsLayout(screen_width, screen_height));
    canvas.fill(white, figure_area, dark);
    if (figure.width > 0.0F) {
        canvas.stretch(figure, figure_area);
    }
    canvas.put(page, page_x, page_y);
    for (std::size_t i = 0; i < place_count; ++i) {
        if (state.gear[i]) {
            state.gear[i]->add(canvas, white, page_x + places[i].x, page_y + places[i].y);
        }
    }
    for (std::size_t word = 0; word < word_count; ++word) {
        constexpr std::size_t rows = 3;
        const bool is_right_column = word >= rows;
        const float label_x = is_right_column ? 177.0F : 38.0F;
        const float value_end = is_right_column ? 277.0F : 138.0F;
        const float y = 474.0F + 22.0F * static_cast<float>(word % rows);
        const int number = state.numbers[word];
        const bool has_sign = word == Damage || word == Speed;
        canvas.write(label_font, words[word], label_x, y);
        canvas.write_ending(word % 2 == 0 ? value_font : number_font,
                            (has_sign && number >= 0 ? "+" : "") + std::to_string(number), value_end, y);
    }
    if (state.penalty > 0) {
        auto text = penalty_words;
        if (const auto place = text.find("%d"); place != std::string::npos) {
            text.replace(place, 2, std::to_string(state.penalty));
        }
        canvas.write_centred(number_font, text, penalty_x, penalty_y);
    }
}

} // namespace odl::ui
