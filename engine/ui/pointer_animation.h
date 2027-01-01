#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace odl::ui {

// How many pixels of a screen of that height a pixel of the mouse pointer takes, across and down.
constexpr std::uint32_t pointer_scale(std::uint32_t screen_height) { return std::max(screen_height / 600U, 1U); }

// Which image of the mouse pointer shows (1.5C `0049df90`).
class PointerAnimation {
public:
    // The first `at_rest` of the `images` repeat. `seconds_per_image` is above 0.
    PointerAnimation(std::size_t images, std::size_t at_rest, float seconds_per_image)
        : images_(images), at_rest_(at_rest), seconds_per_image_(seconds_per_image) {}

    std::size_t image() const { return shown_; }

    // The other images show once, from the next change on. The game steps past the first of them, which never shows.
    void press() { at_ = at_rest_; }

    void advance(float seconds) {
        for (waited_ += seconds; waited_ >= seconds_per_image_; waited_ -= seconds_per_image_) {
            at_ = (at_ + 1) % (at_ < at_rest_ ? at_rest_ : images_);
            shown_ = at_;
        }
    }

private:
    std::size_t images_;
    std::size_t at_rest_;
    float seconds_per_image_;
    float waited_ = 0;
    std::size_t at_ = 0;
    std::size_t shown_ = 0;
};

} // namespace odl::ui
