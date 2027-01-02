#pragma once

#include "engine/data/model_table.h"
#include "engine/formats/gr2_scene.h"
#include "engine/model/animation.h"
#include "engine/model/drawable.h"

#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

namespace odl::model {

// The animations that the game's model table lists for a model, by the numbers that the game plays
// them by.
struct AnimationSet {
    // Returns the Granny file of a name as the table spells it. Empty when the game has none.
    using SceneSource = std::function<std::optional<formats::Gr2Scene>(std::string_view file)>;

    std::map<std::uint8_t, Animation> animations;
    // The number of the first animation that the table lists, which a new object of the model plays.
    // Empty when the table lists none or the first is not in `animations`.
    std::optional<std::uint8_t> first;

    // The animations of `entry`, bound to the first model of its file. An animation whose file the
    // game lacks, or that Granny does not play on the model, is left out.
    static AnimationSet of(const data::Model& entry, const Model& model, const SceneSource& scenes);

    const Animation* find(std::uint8_t number) const;
};

// Sets `drawable` to the looping animation that a new object of the model plays (1.5C `0050e610`):
// the first that the table lists for the model. A model with none listed keeps the animation of its
// own file. If Granny does not play the first one, the model has no animation.
void bind_starting_animation(Drawable& drawable, const data::Model& entry, const AnimationSet::SceneSource& scenes);

// The animations that an object plays at once, blended by their weights. Times are in seconds of the
// clock that runs the object's animations.
struct Playback {
    static constexpr double never = std::numeric_limits<double>::infinity();

    enum class Role : std::uint8_t {
        // The main animation of the whole body.
        Base,
        // Replaces the base when the base ends.
        Next,
        // Played once over the base, on the bones that it has tracks for.
        Overlay,
        // Like `Overlay`, but loops until ended.
        OverlayLoop,
        // Had one of these roles and is being eased out.
        Leaving,
    };

    // A weight factor over time: a cubic Bezier curve with four values.
    struct Ease {
        double from = 0;
        double to = 0;
        std::array<float, 4> values{};

        float at(double now) const;
        bool operator==(const Ease&) const = default;
    };

    struct Layer {
        Role role = Role::Base;
        std::uint8_t number = 0;
        double started = 0;
        double ends = never;
        // 0 for looping without end.
        std::uint32_t loops = 0;
        float weight = 1;
        std::optional<Ease> in = std::nullopt;
        std::optional<Ease> out = std::nullopt;
        // Playback rate: seconds of animation per second of the clock.
        float speed = 1;
        // The track of `data::AnimationSoundTable` that it plays. Empty for a silent animation.
        std::optional<std::uint8_t> sound_track = std::nullopt;

        // The easing factor from 0 to 1: rises while easing in, falls while easing out.
        float eased(double now) const;
        // 0 before it starts and once it has ended.
        float weight_at(double now) const;
        bool operator==(const Layer&) const = default;
    };

    std::vector<Layer> layers;

    // The functions below play an animation of `set` from `now`, easing it in over `ease` seconds
    // while easing out the animation that had the same role. For a number that the set lacks, they
    // change nothing and return false.

    // Plays as the base (1.5C `0046f6a0`) and drops the queued animation. With `loops` above 0 it
    // plays that many times and is eased out over `ease` seconds at its end.
    bool play(const AnimationSet& set, std::uint8_t number, double now, std::uint32_t loops = 0, float ease = 0,
              float speed = 1);
    // Queues an animation that loops from the end of the base (1.5C `00470770`), eased in over the
    // last `ease` seconds of the base. It starts at once if the base has ended, and never if the
    // base loops forever. Also returns false without a base.
    bool queue(const AnimationSet& set, std::uint8_t number, double now, float ease = 0);
    // Play over the base: once (1.5C `004701e0`), or held until `let_go` (1.5C `004704e0`).
    bool play_over(const AnimationSet& set, std::uint8_t number, double now, float ease = 0, float speed = 1);
    bool hold_over(const AnimationSet& set, std::uint8_t number, double now, float ease = 0, float speed = 1);
    // Eases out the held animation.
    void let_go(double now, float ease);
    void stop() { layers.clear(); }
    // Puts everything off by `seconds`: called for each frame, it holds the pose still.
    void wait(double seconds);
    // Has a looping animation go on at another rate from the pose that it shows at `now`.
    void set_speed(Role role, float speed, double now);
    // Drops the animations and easing that have ended by `now`. If the base has ended, the queued
    // animation becomes the base.
    void update(double now);

    const Layer* find(Role role) const;
    // Whether the pose stays what it was at the last update until something else is played.
    bool is_pose_constant(const AnimationSet& set) const;

    bool operator==(const Playback&) const = default;

private:
    void leave(Role role, double now, float ease);
};

// The pose of `drawable` at `now` from the animations playing on its first model. The rest pose of
// its skeletons when nothing is playing.
Pose pose_at(const Drawable& drawable, const AnimationSet& set, const Playback& playback, double now);

} // namespace odl::model
