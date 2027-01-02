#include "engine/model/playback.h"

#include <algorithm>

namespace odl::model {

namespace {

// The values that the game passes to Granny: large weights that let an animation over the base
// outweigh it, and the easing curves.
constexpr float weight_over = 100.0F;
constexpr float weight_held = 50.0F;
constexpr double seconds_to_leave = 0.5;
constexpr float sharp_tangent = 0.01F;
constexpr std::array<float, 4> smooth_rise{0.0F, 0.0F, 1.0F, 1.0F};
constexpr std::array<float, 4> smooth_fall{1.0F, 1.0F, 0.0F, 0.0F};
constexpr std::array<float, 4> sharp_rise{0.0F, 0.0F, sharp_tangent, 1.0F};
constexpr std::array<float, 4> sharp_fall{1.0F, sharp_tangent, 0.0F, 0.0F};
// Granny ignores an animation whose weight is at most this.
constexpr float min_weight = 0.001F;

std::optional<Playback::Ease> easing(double from, double to, const std::array<float, 4>& values) {
    return to > from ? std::optional(Playback::Ease{from, to, values}) : std::nullopt;
}

} // namespace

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

float Playback::Ease::at(double now) const {
    const auto t = now >= to ? 1.0F : now <= from ? 0.0F : static_cast<float>((now - from) / (to - from));
    const float u = 1.0F - t;
    return u * u * u * values[0] + 3.0F * u * u * t * values[1] + 3.0F * u * t * t * values[2] + t * t * t * values[3];
}

float Playback::Layer::eased(double now) const {
    // An animation shorter than its easing is only eased out.
    if (in && now <= in->to && !(out && out->from <= in->from)) {
        return in->at(now);
    }
    return out ? out->at(now) : 1.0F;
}

float Playback::Layer::weight_at(double now) const {
    return now < started || now >= ends ? 0.0F : weight * eased(now);
}

const Playback::Layer* Playback::find(Role role) const {
    const auto has_role = [&](const Layer& layer) { return layer.role == role; };
    const auto found = std::find_if(layers.begin(), layers.end(), has_role);
    return found != layers.end() ? &*found : nullptr;
}

void Playback::leave(Role role, double now, float ease) {
    const auto has_role = [&](const Layer& other) { return other.role == role; };
    const auto layer = std::find_if(layers.begin(), layers.end(), has_role);
    if (layer == layers.end()) {
        return;
    }
    const double seconds = role == Role::Overlay ? std::min<double>(ease, layer->ends - now) : ease;
    if (!(seconds > 0.0)) {
        layers.erase(layer);
        return;
    }
    layer->out = Ease{now, now + seconds, {layer->eased(now), sharp_tangent, 0.0F, 0.0F}};
    layer->in.reset();
    layer->ends = now + seconds;
    layer->role = Role::Leaving;
}

bool Playback::play(const AnimationSet& set, std::uint8_t number, double now, std::uint32_t loops, float ease,
                    float speed) {
    const auto* animation = set.find(number);
    if (animation == nullptr) {
        return false;
    }
    update(now);
    std::erase_if(layers, [](const Layer& layer) { return layer.role == Role::Next; });
    leave(Role::Base, now, ease);
    Layer layer{Role::Base, number, now, never, loops, 1.0F, easing(now, now + ease, smooth_rise), std::nullopt};
    layer.speed = speed;
    if (loops != 0) {
        layer.ends = now + double{animation->duration} * loops / speed;
        layer.out = easing(layer.ends - ease, layer.ends, smooth_fall);
    }
    layers.push_back(layer);
    return true;
}

bool Playback::queue(const AnimationSet& set, std::uint8_t number, double now, float ease) {
    const auto* base = find(Role::Base);
    if (base == nullptr || set.find(number) == nullptr) {
        return false;
    }
    const double left = std::max(0.0, base->ends - now);
    const double ends = now + left;
    const double starts = ends - std::min<double>(ease, left);
    std::erase_if(layers, [](const Layer& layer) { return layer.role == Role::Next; });
    layers.push_back({Role::Next, number, starts, never, 0, 1.0F, easing(starts, ends, smooth_rise), std::nullopt});
    return true;
}

bool Playback::play_over(const AnimationSet& set, std::uint8_t number, double now, float ease, float speed) {
    const auto* animation = set.find(number);
    if (animation == nullptr) {
        return false;
    }
    leave(Role::Overlay, now, ease);
    const double ends = now + double{animation->duration} / speed;
    layers.push_back({Role::Overlay, number, now, ends, 1, weight_over, easing(now, now + ease, sharp_rise),
                      easing(ends - seconds_to_leave, ends, sharp_fall), speed});
    return true;
}

bool Playback::hold_over(const AnimationSet& set, std::uint8_t number, double now, float ease, float speed) {
    if (set.find(number) == nullptr) {
        return false;
    }
    leave(Role::OverlayLoop, now, ease);
    const auto in = easing(now, now + ease, sharp_rise);
    layers.push_back({Role::OverlayLoop, number, now, never, 0, weight_held, in, std::nullopt, speed});
    return true;
}

void Playback::let_go(double now, float ease) { leave(Role::OverlayLoop, now, ease); }

void Playback::wait(double seconds) {
    for (auto& layer : layers) {
        layer.started += seconds;
        layer.ends += seconds;
        for (auto* ease : {&layer.in, &layer.out}) {
            if (*ease) {
                (*ease)->from += seconds;
                (*ease)->to += seconds;
            }
        }
    }
}

void Playback::set_speed(Role role, float speed, double now) {
    for (auto& layer : layers) {
        if (layer.role == role && layer.loops == 0 && layer.speed != speed && speed > 0.0F) {
            layer.started = now - (now - layer.started) * static_cast<double>(layer.speed) / static_cast<double>(speed);
            layer.speed = speed;
        }
    }
}

void Playback::update(double now) {
    std::erase_if(layers, [&](const Layer& layer) { return layer.ends <= now; });
    const bool without_base = find(Role::Base) == nullptr;
    for (auto& layer : layers) {
        if (layer.in && layer.in->to <= now) {
            layer.in.reset();
        }
        if (without_base && layer.role == Role::Next) {
            layer.role = Role::Base;
        }
    }
}

bool Playback::is_pose_constant(const AnimationSet& set) const {
    return std::all_of(layers.begin(), layers.end(), [&](const Layer& layer) {
        const auto* animation = set.find(layer.number);
        const bool still = animation == nullptr || animation->still();
        return layer.started == never || (still && layer.ends == never && !layer.in);
    });
}

Pose pose_at(const Drawable& drawable, const AnimationSet& set, const Playback& playback, double now) {
    std::vector<Weighted> playing;
    for (const auto& layer : playback.layers) {
        const auto* animation = set.find(layer.number);
        const float weight = layer.weight_at(now);
        if (animation != nullptr && weight > min_weight) {
            playing.push_back({animation, static_cast<float>(now - layer.started) * layer.speed, layer.loops, weight});
        }
    }
    if (playing.empty() || drawable.models.empty()) {
        return drawable.pose(nullptr, 0.0F);
    }
    return drawable.pose(blended_pose(drawable.models.front(), playing));
}

} // namespace odl::model
