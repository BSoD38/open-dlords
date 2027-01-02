#include "engine/ui/message_bar.h"

#include "engine/ui/collectors_canvas.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace odl::ui {

namespace {

constexpr float seconds_of_a_notice = 1.5F;
constexpr float seconds_of_damage = 1.0F;
constexpr float top = 571.0F;
constexpr float text_top = top + 5.0F;
constexpr float min_plate_width = 140.0F;
constexpr float max_name_width = 150.0F;

// The width of the health of a target with all of its hit points.
int full_health(int max_hit_points) {
    return std::min(max_hit_points > 100 ? max_hit_points / 10 + 50 : max_hit_points / 4 + 25, 88);
}

} // namespace

void MessageBar::push(std::string notice, bool waits) {
    if (waits && shown_) {
        waiting_ = std::move(notice);
        return;
    }
    shown_ = std::move(notice);
    seconds_left_ = seconds_of_a_notice;
    waiting_.reset();
}

void MessageBar::push(Damage damage) {
    shown_ = std::move(damage);
    seconds_left_ = seconds_of_damage;
}

void MessageBar::advance(float seconds) {
    if (!shown_ || (seconds_left_ -= seconds) > 0.0F) {
        return;
    }
    shown_ = std::exchange(waiting_, std::nullopt);
    seconds_left_ = seconds_of_a_notice;
}

void MessageBar::add(std::vector<Sprite>& sprites, const InteractableName& interactable, float screen_width,
                     float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float middle = std::trunc(layout.width / 2.0F);
    if (!shown_) {
        if (interactable.is_passage) {
            add_line(canvas, number_font, interactable.name, plate.width, middle);
        } else {
            add_line(canvas, text_font, interactable.name, min_plate_width, middle);
        }
    } else if (const auto* damage = std::get_if<Damage>(&*shown_)) {
        add_damage(canvas, *damage, middle);
    } else {
        add_line(canvas, text_font, std::get<std::string>(*shown_), min_plate_width, middle);
    }
}

// 1.5C `004e6aa0`, and `004e6900` for a passage.
void MessageBar::add_line(const CollectorsCanvas& canvas, const Font& font, std::string_view text, float min_width,
                          float middle) const {
    if (text.empty()) {
        return;
    }
    const auto capitals = with_ascii_capitals(std::string(text));
    const float half = std::trunc(std::max(width_of(font, capitals) + 32.0F, min_width) / 2.0F);
    const float shown = std::min(half, plate.width);
    canvas.put(Region{plate.number, {0.0F, 0.0F, shown, plate.height}}, middle - half, top);
    canvas.put(Region{plate.number, {plate.width - shown, 0.0F, shown, plate.height}}, middle, top);
    canvas.write_centred(font, capitals, middle, text_top);
}

// 1.5C `00538160`, `004e6c40`.
void MessageBar::add_damage(const CollectorsCanvas& canvas, const Damage& damage, float middle) const {
    auto name = with_ascii_capitals(damage.name);
    name.resize(count_fitting(text_font, name, max_name_width));
    const bool dies = damage.hit_points < 1;
    const bool is_word = damage.killing_blow || dies;
    const auto text = damage.killing_blow ? critical_word : dies ? dies_word : std::to_string(damage.amount);

    const int most = std::max(damage.max_hit_points, 1);
    const int full = full_health(most);
    const int filled = dies ? 0 : std::clamp(full * damage.hit_points / most, 1, full);
    const auto colour = damage.hit_points < most / 5   ? Health::Red
                        : damage.hit_points < most / 2 ? Health::Gold
                                                       : Health::Green;

    const float text_width = width_of(number_font, text);
    const float room = std::max(static_cast<float>(full), text_width + 4.0F);
    const float left_end = width_of(text_font, name) + 21.0F;
    const float right_end = room + 4.0F;
    const float left = middle - std::trunc((left_end + right_end) / 2.0F);
    const float health_x = left + left_end - 1.0F;
    canvas.put(Region{plate.number, {0.0F, 0.0F, left_end, plate.height}}, left, top);
    canvas.put(divider, left + left_end - divider.width, top + 2.0F);
    canvas.put(Region{plate.number, {plate.width - right_end, 0.0F, right_end, plate.height}}, left + left_end, top);
    if (filled > 0) {
        const auto& bar = health.at(static_cast<std::size_t>(colour));
        canvas.put(Region{bar.number, {0.0F, 0.0F, static_cast<float>(filled), bar.height}}, health_x, text_top);
    }
    canvas.write(text_font, name, left + 10.0F, text_top);
    const float before = std::trunc(room / 2.0F) - std::trunc(text_width / 2.0F) - (is_word ? 3.0F : 0.0F);
    canvas.write(number_font, text, health_x + std::max(before, 0.0F), text_top);
}

} // namespace odl::ui
