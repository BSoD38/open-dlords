#include "engine/ui/custom/breath_meter.h"

#include "engine/formats/al_texture.h"
#include "engine/ui/art.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <ranges>
#include <span>

namespace odl::ui::custom {

namespace {

// Lengths are in pixels of a screen that is 600 high, as those of the Collector's Edition's interface.
constexpr float layout_height = 600.0F;
constexpr float seconds_of_a_bubble = 0.5F;
// The two ends of the plate need this many between them.
constexpr std::size_t min_bubbles = 10;
// How much longer each bubble makes the plate. The bubbles are larger than that, so they crowd.
constexpr float cell = 1.5F;
// How far above or below the middle of the hollow of the plate a bubble can rest.
constexpr float reach = 2.4F;
// How far from an end of the hollow the first bubble of a row rests.
constexpr float side = 2.0F;
constexpr float plate_height = 21.0F;
// An end of the plate, which is not stretched.
constexpr float cap = 16.0F;
// From an end of the plate to its hollow, where the bubbles are.
constexpr float rim = 9.0F;
constexpr float hollow_top = 5.0F;
constexpr float hollow_height = 11.0F;
// From the top of the screen.
constexpr float top = 14.0F;
// How far above its place it starts to come down.
constexpr float slide = 8.0F;
constexpr float min_bubble_size = 6.0F;
constexpr float max_bubble_size = 8.6F;
// The radius of the ring in a bubble's texture, as a share of the width of the texture.
constexpr float ring = 0.32F;

constexpr float seconds_to_come = 0.2F;
constexpr float seconds_to_leave = 0.6F;
constexpr float seconds_to_refill = 0.35F;
constexpr float seconds_to_grow = 0.25F;
constexpr float seconds_to_burst = 0.35F;
// The meter warns from this much breath on, or from half of the breath of a member that has less than twice that.
constexpr float low_seconds = 10.0F;
constexpr float pulses_a_second_when_low = 1.5F;
constexpr float pulses_a_second_when_spent = 3.0F;

// Of the bubbles: a pale blue, and what it turns to at the height of a pulse.
constexpr Colour calm{0.62F, 0.84F, 1.0F, 0.95F};
constexpr Colour alarmed{1.0F, 0.30F, 0.26F, 0.95F};

// What a bubble has a number of its own for. A swing takes two.
enum Use : std::uint32_t { Moment, Size, Height, Sway, Shake = Sway + 2, Bob = Shake + 2, Bounce = Bob + 2 };

// From 0 up to 1, and always the same for a bubble and a use.
float own(std::size_t bubble, std::uint32_t use) {
    auto bits = static_cast<std::uint32_t>(bubble) * 0x9E3779B1U + use * 0x85EBCA6BU;
    bits ^= bits >> 16;
    bits *= 0x7FEB352DU;
    bits ^= bits >> 15;
    bits *= 0x846CA68BU;
    bits ^= bits >> 16;
    return static_cast<float>(bits >> 8) / 16777216.0F;
}

// From -1 to 1, back and forth at a pace of the bubble's own between `min_pace` and `max_pace` radians a second.
float swing(std::size_t bubble, Use use, float clock, float min_pace, float max_pace) {
    const float pace = min_pace + (max_pace - min_pace) * own(bubble, use);
    return std::sin(clock * pace + 2.0F * std::numbers::pi_v<float> * own(bubble, use + 1));
}

float size_of(std::size_t bubble) { return min_bubble_size + (max_bubble_size - min_bubble_size) * own(bubble, Size); }

float hollow_length_of(std::size_t bubbles) { return std::ceil(static_cast<float>(bubbles) * cell); }

Colour mixed(const Colour& from, const Colour& to, float share) {
    Colour made{};
    for (std::size_t i = 0; i < made.size(); ++i) {
        made[i] = from[i] + (to[i] - from[i]) * share;
    }
    return made;
}

} // namespace

formats::Image BreathMeter::bubble_of(const formats::Image& effect) {
    std::uint8_t max_alpha = 1;
    for (std::size_t at = 3; at < effect.rgba.size(); at += 4) {
        max_alpha = std::max(max_alpha, std::to_integer<std::uint8_t>(effect.rgba[at]));
    }
    formats::Image made{effect.width, effect.height, true, {}};
    made.rgba.reserve(effect.rgba.size());
    for (std::size_t at = 3; at < effect.rgba.size(); at += 4) {
        const auto alpha = std::to_integer<unsigned>(effect.rgba[at]) * 255U / max_alpha;
        made.rgba.insert(made.rgba.end(), 4, static_cast<std::byte>(alpha));
    }
    return made;
}

BreathMeter BreathMeter::loaded(std::span<const std::byte> plate_bitmap, std::span<const std::byte> bubble_effect,
                                const std::function<Texture(const formats::Image&)>& texture) {
    BreathMeter made;
    made.plate = texture(read_art(plate_bitmap, Transparency::GreenKey));
    made.bubble = texture(bubble_of(formats::AlTexture::parse(bubble_effect).frame_as_image(0)));
    return made;
}

std::size_t BreathMeter::bubble_count(float max_seconds) {
    const float count = std::ceil(std::max(max_seconds, 0.0F) / seconds_of_a_bubble);
    return static_cast<std::size_t>(std::clamp(count, float{min_bubbles}, float{max_bubbles}));
}

std::size_t BreathMeter::bubbles_left(float share, std::size_t count) {
    const float level = share * static_cast<float>(count);
    return static_cast<std::size_t>(std::ranges::count_if(std::views::iota(std::size_t{0}, count), [&](auto number) {
        return level > (number == 0 ? 0.0F : static_cast<float>(number) + own(number, Moment));
    }));
}

float BreathMeter::along(std::size_t number) const {
    const float length = hollow_length_of(bubbles_);
    const float radius = size_of(number) * ring;
    const float apart = (length - 2.0F * side) / static_cast<float>(bubbles_);
    const float rest = side + (static_cast<float>(number) + 0.5F) * apart;
    return std::clamp(rest + 2.2F * swing(number, Sway, clock_, 1.1F, 1.9F) +
                          0.9F * swing(number, Shake, clock_, 2.3F, 3.5F),
                      radius, length - radius);
}

void BreathMeter::advance(float seconds, float left, float max_seconds, bool under_water) {
    clock_ += seconds;
    bubbles_ = bubble_count(max_seconds);
    const float share = max_seconds > 0.0F ? std::clamp(left / max_seconds, 0.0F, 1.0F) : 0.0F;
    // The bubbles go with the breath and come back in their own time.
    level_ = share < level_ ? share : std::min(share, level_ + seconds / seconds_to_refill);
    shown_ = under_water ? std::min(shown_ + seconds / seconds_to_come, 1.0F)
                         : std::max(shown_ - seconds / seconds_to_leave, 0.0F);
    low_ = under_water && left <= std::min(low_seconds, max_seconds / 2.0F);
    spent_ = left <= 0.0F;

    const auto bubbles = std::span(states_).first(bubbles_);
    for (auto& state : bubbles) {
        if (state.burst_for >= 0.0F) {
            state.burst_for += seconds;
            if (state.burst_for >= seconds_to_burst) {
                state.burst_for = -1.0F;
            }
        }
        if (state.intact) {
            state.size = std::min(state.size + seconds / seconds_to_grow, 1.0F);
        }
    }
    auto intact = static_cast<std::size_t>(std::ranges::count(bubbles, true, &Bubble::intact));
    const auto wanted = bubbles_left(level_, bubbles_);
    // The bubble that bursts is the one farthest to the right now, wherever it rests.
    for (; intact > wanted; --intact) {
        std::size_t last = 0;
        float farthest = -1.0F;
        for (std::size_t i = 0; i < bubbles_; ++i) {
            if (const float at = along(i); states_[i].intact && at > farthest) {
                last = i;
                farthest = at;
            }
        }
        states_[last].intact = false;
        states_[last].burst_for = 0.0F;
    }
    // The bubbles come back from the left.
    for (; intact < wanted; ++intact) {
        auto& back = *std::ranges::find(bubbles, false, &Bubble::intact);
        back.intact = true;
        back.size = 0.0F;
    }
}

void BreathMeter::add(std::vector<Sprite>& sprites, float screen_width, float screen_height) const {
    if (shown_ <= 0.0F) {
        return;
    }
    const float scale = screen_height / layout_height;
    const auto crisp = scale == std::floor(scale) ? Filter::Nearest : Filter::Linear;
    const float hollow_length = hollow_length_of(bubbles_);
    const float length = hollow_length + 2.0F * rim;
    const float left = std::floor((screen_width / scale - length) / 2.0F);
    const float y = top - std::round((1.0F - shown_) * slide);
    const float hollow_left = left + rim;
    const float pulses = spent_ ? pulses_a_second_when_spent : pulses_a_second_when_low;
    const float pulse = low_ ? 0.5F - 0.5F * std::cos(clock_ * pulses * 2.0F * std::numbers::pi_v<float>) : 0.0F;

    const auto put = [&](const Texture& texture, const Rect& source, const Rect& target, Filter filter,
                         Colour colour) {
        colour[3] *= shown_;
        sprites.push_back({texture.number,
                           source,
                           {target.x * scale, target.y * scale, target.width * scale, target.height * scale},
                           filter,
                           colour});
    };

    // The plate is as long as its bubbles ask for: its two ends, and between them as much of its middle as is
    // needed, more than once over where the bitmap is too short.
    const Colour plate_colour{1.0F, 1.0F - 0.6F * pulse, 1.0F - 0.7F * pulse, 1.0F};
    const float middle = length - 2.0F * cap;
    const float max_piece_width = plate.width - 2.0F * cap;
    put(plate, {0.0F, 0.0F, cap, plate_height}, {left, y, cap, plate_height}, crisp, plate_colour);
    for (float done = 0.0F; done < middle; done += max_piece_width) {
        const float piece = std::min(max_piece_width, middle - done);
        put(plate, {cap, 0.0F, piece, plate_height}, {left + cap + done, y, piece, plate_height}, crisp,
            plate_colour);
    }
    put(plate, {plate.width - cap, 0.0F, cap, plate_height}, {left + length - cap, y, cap, plate_height}, crisp,
        plate_colour);

    const Rect full_bubble{0.0F, 0.0F, bubble.width, bubble.height};
    const float hollow_y = y + hollow_top;
    const float middle_y = hollow_y + hollow_height / 2.0F;
    const auto colour = mixed(calm, alarmed, pulse);
    const auto bubble_at = [&](float x, float bubble_y, float size, float strength) {
        put(bubble, full_bubble, {x - size / 2.0F, bubble_y - size / 2.0F, size, size}, Filter::Trilinear,
            {colour[0], colour[1], colour[2], colour[3] * strength});
    };
    for (std::size_t i = 0; i < bubbles_; ++i) {
        const auto& state = states_[i];
        const float size = size_of(i);
        const float radius = size * ring;
        // The bubbles rest all along the hollow, each at a height of its own, and each floats about its place in a
        // way of its own. None leaves the hollow.
        const float x = hollow_left + along(i);
        const float rest_y = middle_y + reach * (2.0F * own(i, Height) - 1.0F);
        const float bubble_y = std::clamp(rest_y + 1.0F * swing(i, Bob, clock_, 1.3F, 2.1F) +
                                              0.4F * swing(i, Bounce, clock_, 2.9F, 4.1F),
                                          hollow_y + radius, hollow_y + hollow_height - radius);
        if (state.intact) {
            const float grown = state.size * (2.0F - state.size);
            bubble_at(x, bubble_y, size * grown, 1.0F);
        }
        if (state.burst_for >= 0.0F) {
            // A ring that widens and fades.
            const float gone = state.burst_for / seconds_to_burst;
            bubble_at(x, bubble_y, size * (1.0F + 1.4F * gone), 1.0F - gone);
        }
    }
}

} // namespace odl::ui::custom
