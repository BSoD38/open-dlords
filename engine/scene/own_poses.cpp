#include "engine/scene/own_poses.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace odl::scene {

const model::Pose* OwnPoses::at(const model::Drawable& drawable, const model::AnimationSet& animations,
                                const model::Playback& playback, double now) {
    auto found = std::ranges::find_if(
        poses_, [&](const auto& own) { return own->drawable == &drawable && own->playback == playback; });
    if (found == poses_.end()) {
        poses_.push_back(std::make_unique<OwnPose>(OwnPose{&drawable, playback, {}, std::nullopt}));
        found = std::prev(poses_.end());
    }
    auto& own = **found;
    if (!own.posed_at || (*own.posed_at != now && !playback.is_pose_constant(animations))) {
        own.pose = model::pose_at(drawable, animations, playback, now);
        own.posed_at = now;
    }
    own.used = true;
    return &own.pose;
}

void OwnPoses::forget_unused() {
    std::erase_if(poses_, [](const auto& own) { return !std::exchange(own->used, false); });
}

} // namespace odl::scene
