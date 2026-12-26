#include "engine/model/playback.h"

#include <algorithm>
#include <limits>

namespace odl::model {

AnimationSet AnimationSet::of(const data::Model& entry, const Model& model, const SceneSource& scenes) {
    AnimationSet set;
    for (const auto& listed : entry.animations) {
        const auto scene = scenes ? scenes(listed.file) : std::nullopt;
        if (auto bound = scene ? Animation::bind(*scene, 0, model) : std::nullopt) {
            set.animations.insert_or_assign(listed.number, std::move(*bound));
        }
    }
    if (!entry.animations.empty() && set.find(entry.animations.front().number) != nullptr) {
        set.first = entry.animations.front().number;
    }
    return set;
}

const Animation* AnimationSet::find(std::uint8_t number) const {
    const auto found = animations.find(number);
    return found != animations.end() ? &found->second : nullptr;
}

void bind_starting_animation(Drawable& drawable, const data::Model& entry, const AnimationSet::SceneSource& scenes) {
    if (entry.animations.empty() || drawable.models.empty()) {
        return;
    }
    const auto scene = scenes ? scenes(entry.animations.front().file) : std::nullopt;
    drawable.animation = scene ? Animation::bind(*scene, 0, drawable.models.front()) : std::nullopt;
}

bool Playback::play(const AnimationSet& set, std::uint8_t number, double now, std::uint32_t loops) {
    if (set.find(number) == nullptr) {
        return false;
    }
    playing = Playing{number, now, loops};
    queued.reset();
    return true;
}

bool Playback::queue(const AnimationSet& set, std::uint8_t number, double now) {
    if (!playing || set.find(number) == nullptr) {
        return false;
    }
    double starts = std::numeric_limits<double>::infinity();
    if (playing->loops != 0) {
        const auto* current = set.find(playing->number);
        const double lasts = current != nullptr ? double{current->duration} * playing->loops : 0.0;
        starts = std::max(now, playing->started + lasts);
    }
    queued = Queued{number, starts};
    return true;
}

void Playback::stop() {
    playing.reset();
    queued.reset();
}

Playback Playback::at(double now) const {
    return queued && now >= queued->starts ? Playback{Playing{queued->number, queued->starts, 0}, std::nullopt}
                                           : *this;
}

Pose pose_at(const Drawable& drawable, const AnimationSet& set, const Playback& playback, double now) {
    const auto current = playback.at(now);
    const auto* animation = current.playing ? set.find(current.playing->number) : nullptr;
    if (animation == nullptr) {
        return drawable.pose(nullptr, 0.0F);
    }
    return drawable.pose(animation, static_cast<float>(now - current.playing->started), current.playing->loops);
}

} // namespace odl::model
