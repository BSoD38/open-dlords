#pragma once

#include "engine/model/drawable.h"
#include "engine/model/playback.h"
#include "engine/model/pose.h"

#include <memory>
#include <optional>
#include <vector>

namespace odl::scene {

// The poses of what plays animations of its own in a scene. Those with the same model and playback share a pose, and
// a pose that holds still is computed once.
class OwnPoses {
public:
    // The pose at `now`. It lasts until a `forget_unused` before which it was not asked for again. `drawable` and
    // `animations` have to outlive it.
    const model::Pose* at(const model::Drawable& drawable, const model::AnimationSet& animations,
                          const model::Playback& playback, double now);
    // Forgets the poses that were not asked for since the last call.
    void forget_unused();
    void clear() { poses_.clear(); }

private:
    struct OwnPose {
        const model::Drawable* drawable = nullptr;
        model::Playback playback;
        model::Pose pose;
        std::optional<double> posed_at;
        bool used = false;
    };

    std::vector<std::unique_ptr<OwnPose>> poses_;
};

} // namespace odl::scene
