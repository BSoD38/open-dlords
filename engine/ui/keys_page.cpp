#include "engine/ui/keys_page.h"

#include <algorithm>

namespace odl::ui {

namespace {

// In pixels of the layout.
struct Column {
    float label_end;
    float fields_x;
    std::array<float, 2> key_x;
    std::array<float, 2> click_x;
};
constexpr std::array<Column, 2> columns{
    {{145.0F, 148.0F, {173.0F, 221.0F}, {150.0F, 264.0F}}, {644.0F, 646.0F, {672.0F, 720.0F}, {649.0F, 763.0F}}}};
constexpr float first_row_y = 160.0F;
constexpr float row_step = 22.0F;
// From the top of the fields of a row.
constexpr float click_drop = 1.0F;
constexpr float label_drop = 5.0F;
constexpr float key_drop = 7.0F;
constexpr float click_side = 20.0F;

constexpr float box_x = 299.0F;
constexpr float box_y = 284.0F;
constexpr float box_middle = 403.0F;
constexpr float command_y = 305.0F;
constexpr std::array<float, 3> request_tops{344.0F, 358.0F, 372.0F};

const Column& column_of(std::size_t row) { return columns.at(row / KeysPage::rows_in_a_column); }
float row_y(std::size_t row) { return first_row_y + row_step * static_cast<float>(row % KeysPage::rows_in_a_column); }

} // namespace

std::optional<OptionsScreen::Button> KeysPage::press(State& state, float x, float y, float screen_width,
                                                     float screen_height) {
    if (state.waiting) {
        return std::nullopt;
    }
    const CollectorsScreen screen(screen_width, screen_height);
    const auto button = OptionsScreen::pressed(screen, OptionsScreen::Keys, x, y);
    for (std::size_t row = 0; row < std::min(state.rows.size(), row_count); ++row) {
        for (std::size_t key = 0; key < columns[0].click_x.size() && !state.rows[row].unavailable; ++key) {
            if (contains({column_of(row).click_x[key], row_y(row) + click_drop, click_side, click_side},
                         screen.across(x), screen.down(y))) {
                state.waiting = KeyField{row, key};
            }
        }
    }
    if (button || state.waiting) {
        state.sounds.push_back(OptionsScreen::click_sound);
    }
    return button;
}

void KeysPage::add(std::vector<Sprite>& sprites, const State& state, const OptionsScreen& shared, float screen_width,
                   float screen_height) const {
    const CollectorsScreen screen(screen_width, screen_height);
    const auto canvas = CollectorsCanvas::on(sprites, screen);
    shared.add(sprites, screen, OptionsScreen::Keys, state.note);
    for (std::size_t row = 0; row < row_count; ++row) {
        canvas.put(fields, column_of(row).fields_x, row_y(row));
    }
    for (std::size_t row = 0; row < std::min(state.rows.size(), row_count); ++row) {
        const auto& [label, keys, unavailable] = state.rows[row];
        const auto& colour = unavailable ? grey_text : white_text;
        canvas.write_ending(shared.label_font, label, column_of(row).label_end, row_y(row) + label_drop, colour);
        for (std::size_t key = 0; key < keys.size(); ++key) {
            canvas.write(shared.value_font, keys[key], column_of(row).key_x[key], row_y(row) + key_drop, colour);
        }
    }
    if (state.waiting) {
        canvas.put(box, box_x, box_y);
        canvas.write_centred(command_font, state.rows.at(state.waiting->row).label, box_middle, command_y);
        for (std::size_t line = 0; line < request.size(); ++line) {
            canvas.write_centred(request_font, request[line], box_middle, request_tops[line]);
        }
    }
}

} // namespace odl::ui
