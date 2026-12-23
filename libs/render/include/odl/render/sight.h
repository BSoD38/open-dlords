#pragma once

#include <glm/glm.hpp>

namespace odl::render {

struct Box {
    glm::vec3 low{0.0F};
    glm::vec3 high{0.0F};
};

// True when nothing in the box can show on the screen that `to_clip` takes places to, Vulkan's
// with depth from 0 to w: all of the box lies beyond one side of the screen, or nearer than the
// nearest that is drawn, or past the farthest. A box that this does not find out of sight may
// yet be.
bool out_of_sight(const glm::mat4& to_clip, const Box& box);

} // namespace odl::render
