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
// An idle GPU takes a while to raise its clock frequencies.
constexpr std::chrono::milliseconds warm_up{500};

double milliseconds_since(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

// The median of the times, and their 95th percentile.
std::string summary(std::vector<double> times) {
    if (times.empty()) {
        return "not known";
    }
    std::sort(times.begin(), times.end());
    std::ostringstream text;
    text << std::fixed << std::setprecision(3) << times[times.size() / 2] << " ms (95th percentile "
         << times[times.size() * 95 / 100] << ')';
    return text.str();
}

} // namespace

void time_frames(odl::render::OffscreenTarget& target, std::uint64_t count, const std::function<void(float)>& advance,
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
    std::vector<double> totals;
    for (std::uint64_t frame = 0; frame < count; ++frame) {
        const auto start = Clock::now();
        advance(frame_seconds);
        moving.push_back(milliseconds_since(start));
        const auto times = target.draw(draw, background);
        totals.push_back(milliseconds_since(start));
        recording.push_back(times.cpu);
        if (times.gpu) {
            drawing.push_back(*times.gpu);
        }
    }
    std::cout << "of " << count << " frames, the median time\n"
              << "  update           " << summary(moving) << '\n'
              << "  recording        " << summary(recording) << '\n'
              << "  GPU              " << summary(drawing) << '\n'
              << "  total            " << summary(totals) << '\n';
}
