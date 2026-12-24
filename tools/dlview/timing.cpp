#include "timing.h"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

constexpr float frame_seconds = 1.0F / 60.0F;
// A card at rest takes a while to raise its clocks.
constexpr std::chrono::milliseconds warm_up{500};

double milliseconds_since(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

// The middle of the times, and the one that a frame in twenty is slower than.
std::string summary(std::vector<double> times) {
    if (times.empty()) {
        return "not known";
    }
    std::sort(times.begin(), times.end());
    std::ostringstream text;
    text << std::fixed << std::setprecision(3) << times[times.size() / 2] << " ms (slow frames "
         << times[times.size() * 95 / 100] << ')';
    return text.str();
}

} // namespace

void time_frames(odl::render::PictureTarget& target, std::uint64_t count, const std::function<void(float)>& advance,
                 const odl::render::DrawFrame& draw, const odl::render::Colour& background) {
    if (count == 0) {
        return;
    }
    for (const auto start = Clock::now(); Clock::now() - start < warm_up;) {
        advance(frame_seconds);
        target.draw(draw, background);
    }
    std::vector<double> moving;
    std::vector<double> recording;
    std::vector<double> drawing;
    std::vector<double> whole;
    for (std::uint64_t frame = 0; frame < count; ++frame) {
        const auto start = Clock::now();
        advance(frame_seconds);
        moving.push_back(milliseconds_since(start));
        const auto times = target.draw(draw, background);
        whole.push_back(milliseconds_since(start));
        recording.push_back(times.recording);
        if (times.on_the_device) {
            drawing.push_back(*times.on_the_device);
        }
    }
    std::cout << "of " << count << " frames, the middle one took\n"
              << "  moving things    " << summary(moving) << '\n'
              << "  recording        " << summary(recording) << '\n'
              << "  the card's work  " << summary(drawing) << '\n'
              << "  all of it        " << summary(whole) << '\n';
}
