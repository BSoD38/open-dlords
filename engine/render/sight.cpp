#include "engine/render/sight.h"

#include <algorithm>
#include <array>

namespace odl::render {

bool out_of_sight(const glm::mat4& to_clip, const Box& box) {
    std::array<glm::vec4, 8> corners;
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        corners[corner] = to_clip * glm::vec4((corner & 1U) != 0 ? box.high.x : box.low.x,
                                              (corner & 2U) != 0 ? box.high.y : box.low.y,
                                              (corner & 4U) != 0 ? box.high.z : box.low.z, 1.0F);
    }
    using Corner = const glm::vec4&;
    const auto all = [&corners](bool (*beyond)(Corner)) {
        return std::all_of(corners.begin(), corners.end(), beyond);
    };
    return all([](Corner at) { return at.x < -at.w; }) || all([](Corner at) { return at.x > at.w; }) ||
           all([](Corner at) { return at.y < -at.w; }) || all([](Corner at) { return at.y > at.w; }) ||
           all([](Corner at) { return at.z < 0.0F; }) || all([](Corner at) { return at.z > at.w; });
}

} // namespace odl::render
