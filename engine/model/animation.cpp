#include "engine/model/animation.h"

#include "engine/formats/text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <string_view>

namespace odl::model {

namespace {

using formats::Gr2Scene;

constexpr std::size_t highest_degree = 3;
constexpr std::size_t widest_curve = 9;
// A track group flag: its tracks are sorted by name.
constexpr std::int32_t sorted_tracks = 2;
// The minimum total weight on a bone. The bone's own transform makes up the difference.
constexpr float least_total_weight = 0.2F;

// The knots and control points around one time that evaluating a curve reads: twice the degree in knots,
// with the time between the two central ones, and a control point index for each knot. The first degree +
// 1 indices are used.
struct Window {
    std::array<float, 2 * highest_degree> knots{};
    std::array<std::size_t, 2 * highest_degree> control_points{};
    // Whether the window reaches past an end of the curve.
    bool gathered = false;
};

Window window(std::span<const float> knots, std::size_t degree, std::size_t span, Wrap wrap) {
    const std::size_t count = knots.size();
    // If the end of the curve wraps, its last knot is the first of the next loop.
    const std::size_t own = wrap.end ? count - 1 : count;
    const auto first = static_cast<std::ptrdiff_t>(span) - static_cast<std::ptrdiff_t>(degree);
    Window window;
    window.gathered = first < 0 || static_cast<std::size_t>(first) + 2 * degree > own;
    for (std::size_t entry = 0; entry < std::max(2 * degree, std::size_t{1}); ++entry) {
        const auto at = first + static_cast<std::ptrdiff_t>(entry);
        std::size_t source = 0;
        float shift = 0;
        if (!window.gathered || (at >= 0 && static_cast<std::size_t>(at) < own)) {
            source = static_cast<std::size_t>(at);
        } else if (at < 0) {
            if (wrap.start) {
                source = static_cast<std::size_t>(std::max<std::ptrdiff_t>(at + static_cast<std::ptrdiff_t>(count) - 1, 0));
                shift = -knots[count - 1];
            }
        } else if (wrap.end) {
            source = std::min(static_cast<std::size_t>(at) - own, count - 1);
            shift = knots[own];
        } else {
            source = count - 1;
        }
        window.knots[entry] = knots[source] + shift;
        window.control_points[entry] = source;
    }
    return window;
}

// The fraction of the way from one knot to the next at `t`. Two equal knots have no span between them and
// give 0.
float along(float from, float to, float t) {
    return to != from ? (t - from) / (to - from) : 0.0F;
}

// The weight of each control of a curve at a time: the B-spline's basis functions.
std::array<float, highest_degree + 1> weights(std::size_t degree, const std::array<float, 2 * highest_degree>& k, float t) {
    switch (degree) {
    case 1: {
        const float a = along(k[0], k[1], t);
        return {1 - a, a};
    }
    case 2: {
        const float a = along(k[1], k[2], t);
        const float b = along(k[0], k[2], t);
        const float c = along(k[1], k[3], t);
        const float both = a + b - a * b;
        return {1 - both, both - c * a, c * a};
    }
    case 3: {
        const float a = along(k[2], k[3], t);
        const float b = along(k[1], k[3], t);
        const float c = along(k[2], k[4], t);
        const float d = along(k[0], k[3], t);
        const float e = along(k[1], k[4], t);
        const float f = along(k[2], k[5], t);
        const float outer = (1 - b) * (1 - a);
        const float inner = c * a;
        const float centre = (1 - c) * a + (1 - a) * b;
        return {(1 - d) * outer, outer * d + (1 - e) * centre, centre * e + (1 - f) * inner, inner * f};
    }
    default:
        return {1};
    }
}

void normalise(std::array<float, 4>& quaternion) {
    float length = 0;
    for (const float part : quaternion) {
        length += part * part;
    }
    length = std::sqrt(length);
    if (length > 0.0F && std::isfinite(length)) {
        for (float& part : quaternion) {
            part /= length;
        }
    }
}

template <std::size_t Size>
void add_scaled(std::array<float, Size>& sum, const std::array<float, Size>& values, float factor) {
    for (std::size_t i = 0; i < Size; ++i) {
        sum[i] += values[i] * factor;
    }
}

// Granny orders names by their bytes as signed numbers.
int order(std::string_view a, std::string_view b) {
    for (std::size_t i = 0;; ++i) {
        const int x = i < a.size() ? static_cast<signed char>(a[i]) : 0;
        const int y = i < b.size() ? static_cast<signed char>(b[i]) : 0;
        if (x != y || x == 0) {
            return x - y;
        }
    }
}

const Gr2Scene::TransformTrack* track_named(const Gr2Scene::TrackGroup& group, std::string_view name) {
    const auto& tracks = group.transform_tracks;
    if ((group.accumulation_flags & sorted_tracks) == 0) {
        const auto found = std::find_if(tracks.begin(), tracks.end(),
                                        [&](const Gr2Scene::TransformTrack& track) { return track.name == name; });
        return found == tracks.end() ? nullptr : &*found;
    }
    // Granny binary-searches a sorted group. Among several tracks with one name it returns the one that
    // the search lands on.
    std::size_t first = 0;
    std::size_t left = tracks.size();
    while (left > 0 && first < tracks.size()) {
        const std::size_t centre = first + left / 2;
        const int found = order(name, tracks[centre].name);
        if (found == 0) {
            return &tracks[centre];
        }
        if (found < 0) {
            left = centre - first;
        } else {
            left -= centre - first + 1;
            first = centre + 1;
        }
    }
    return nullptr;
}

} // namespace

void sample(const Gr2Scene::Curve& curve, float seconds, Wrap wrap, std::span<float> value) {
    const std::size_t dimension = value.size();
    if (dimension == 0 || dimension > widest_curve) {
        return;
    }
    const std::size_t count = std::min(curve.knots.size(), curve.control_points.size() / dimension);
    if (count == 0) {
        return;
    }
    const auto control = [&](std::size_t index) {
        return std::span(curve.control_points).subspan(index * dimension, dimension);
    };
    if (count == 1 || curve.degree < 0 || static_cast<std::size_t>(curve.degree) > highest_degree) {
        std::ranges::copy(control(0), value.begin());
        return;
    }
    const std::span knots(curve.knots.data(), count);
    const auto degree = static_cast<std::size_t>(curve.degree);
    // Granny searches from the second knot on for the first one that is not before the time.
    const auto reached = std::lower_bound(knots.begin() + 1, knots.end(), seconds);
    const std::size_t span = std::min(static_cast<std::size_t>(reached - knots.begin()), count - 1);
    const Window around = window(knots, degree, span, wrap);

    std::array<std::array<float, widest_curve>, highest_degree + 1> control_points{};
    for (std::size_t i = 0; i <= degree; ++i) {
        std::ranges::copy(control(around.control_points[i]), control_points[i].begin());
    }
    // Granny flips each quaternion into the hemisphere of the previous one only in a window that reaches
    // past an end; elsewhere the file already stores them that way.
    if (dimension == 4 && around.gathered) {
        for (std::size_t i = 1; i <= degree; ++i) {
            const auto& before = control_points[i - 1];
            auto& quaternion = control_points[i];
            if (before[0] * quaternion[0] + before[1] * quaternion[1] + before[2] * quaternion[2] +
                    before[3] * quaternion[3] < 0.0F) {
                for (std::size_t part = 0; part < 4; ++part) {
                    quaternion[part] = -quaternion[part];
                }
            }
        }
    }
    const auto share = weights(degree, around.knots, seconds);
    for (std::size_t part = 0; part < dimension; ++part) {
        float sum = 0;
        for (std::size_t i = 0; i <= degree; ++i) {
            sum += share[i] * control_points[i][part];
        }
        value[part] = sum;
    }
}

std::optional<Animation> Animation::bind(const Gr2Scene& scene, std::size_t index, const Model& model) {
    if (index >= scene.animations.size()) {
        return std::nullopt;
    }
    const auto& source = scene.animations[index];
    const Gr2Scene::TrackGroup* group = nullptr;
    for (const auto candidate : source.track_groups) {
        if (candidate < scene.track_groups.size() && formats::same_ignoring_case(scene.track_groups[candidate].name, model.name)) {
            group = &scene.track_groups[candidate];
            break;
        }
    }
    if (group == nullptr) {
        return std::nullopt;
    }
    Animation animation;
    animation.duration = source.duration;
    animation.tracks.resize(model.bones.size());
    for (std::size_t i = 0; i < model.bones.size(); ++i) {
        if (const auto* track = track_named(*group, model.bones[i].name)) {
            animation.tracks[i] = *track;
        }
    }
    return animation;
}

std::vector<formats::Gr2Transform> Animation::local_pose(const Model& model, float seconds, std::uint32_t loops) const {
    float clock = 0;
    float loop = 0;
    const float last_loop = loops == 0 ? 0.0F : static_cast<float>(loops - 1);
    if (duration > 0.0F && std::isfinite(seconds)) {
        clock = seconds;
        if (loops != 0) {
            loop = std::clamp(std::floor(seconds / duration), 0.0F, last_loop);
            clock -= loop * duration;
        } else if (clock > duration || clock < 0.0F) {
            clock = std::fmod(clock, duration);
            if (clock < 0.0F) {
                clock += duration;
            }
        }
        clock = std::clamp(clock, 0.0F, duration);
    }
    const Wrap wrap = loops == 0 ? Wrap{true, true} : Wrap{loop > 0.0F, loop < last_loop};
    std::vector<formats::Gr2Transform> local_pose(model.bones.size());
    for (std::size_t i = 0; i < model.bones.size(); ++i) {
        if (i >= tracks.size() || !tracks[i]) {
            local_pose[i] = model.bones[i].transform;
            continue;
        }
        // A curve without knots leaves its part of the transform at identity.
        local_pose[i].flags = model.bones[i].transform.flags;
        sample(tracks[i]->position, clock, wrap, local_pose[i].position);
        sample(tracks[i]->orientation, clock, wrap, local_pose[i].orientation);
        sample(tracks[i]->scale_shear, clock, wrap, local_pose[i].scale_shear);
        normalise(local_pose[i].orientation);
    }
    return local_pose;
}

std::vector<formats::Gr2Transform> blended_pose(const Model& model, std::span<const Weighted> playing) {
    if (playing.size() == 1 && playing.front().weight >= least_total_weight) {
        const auto& alone = playing.front();
        return alone.animation->local_pose(model, alone.seconds, alone.loops);
    }
    std::vector<formats::Gr2Transform> sums(model.bones.size());
    std::vector<float> totals(model.bones.size(), 0.0F);
    const auto add = [&](std::size_t bone, const formats::Gr2Transform& transform, float weight) {
        const auto& rest = model.bones[bone].transform.orientation;
        const auto& orientation = transform.orientation;
        // A quaternion and its opposite are the same rotation, and would cancel each other out.
        const bool opposite = std::inner_product(orientation.begin(), orientation.end(), rest.begin(), 0.0F) < 0.0F;
        add_scaled(sums[bone].position, transform.position, weight);
        add_scaled(sums[bone].orientation, orientation, opposite ? -weight : weight);
        add_scaled(sums[bone].scale_shear, transform.scale_shear, weight);
        totals[bone] += weight;
    };
    for (auto& sum : sums) {
        sum.orientation = {};
        sum.scale_shear = {};
    }
    for (const auto& [animation, seconds, loops, weight] : playing) {
        const auto pose = animation->local_pose(model, seconds, loops);
        for (std::size_t i = 0; i < pose.size(); ++i) {
            if (i < animation->tracks.size() && animation->tracks[i]) {
                add(i, pose[i], weight);
            }
        }
    }
    for (std::size_t i = 0; i < sums.size(); ++i) {
        const auto& rest = model.bones[i].transform;
        if (totals[i] <= 0.0F) {
            sums[i] = rest;
            continue;
        }
        if (totals[i] < least_total_weight) {
            add(i, rest, least_total_weight - totals[i]);
        }
        sums[i].flags = rest.flags;
        for (auto& part : sums[i].position) {
            part /= totals[i];
        }
        for (auto& part : sums[i].scale_shear) {
            part /= totals[i];
        }
        normalise(sums[i].orientation);
    }
    return sums;
}

bool Animation::still() const {
    const auto constant = [](const formats::Gr2Scene::Curve& curve, std::size_t dimension) {
        const auto& controls = curve.control_points;
        for (std::size_t i = dimension; i < controls.size(); ++i) {
            if (controls[i] != controls[i - dimension]) {
                return false;
            }
        }
        return true;
    };
    return std::all_of(tracks.begin(), tracks.end(), [&](const auto& track) {
        return !track || (constant(track->position, 3) && constant(track->orientation, 4) &&
                          constant(track->scale_shear, 9));
    });
}

} // namespace odl::model
