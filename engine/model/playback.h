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

// The animations that the game's table of models gives a model, by the numbers it plays them by.
struct AnimationSet {
    // Gives the Granny file of a name as the table spells it. Nothing when the game has none.
    using SceneSource = std::function<std::optional<formats::Gr2Scene>(std::string_view file)>;

    std::map<std::uint8_t, Animation> animations;
    // The number of the first that the table lists, which a new object of the model plays.
    // Nothing when the table lists none or the first is not among `animations`.
    std::optional<std::uint8_t> first;

    // Those of `entry`, bound to the first model of its file. One whose file the game lacks, or
    // that Granny does not play on the model, is left out.
    static AnimationSet of(const data::Model& entry, const Model& model, const SceneSource& scenes);

    const Animation* find(std::uint8_t number) const;
};

// Leaves `drawable` with the animation that a new object of the model plays, looping (1.5C
// `0050e610`): the first that the table lists for the model. A model that the table lists none
// for keeps the animation of its own file, and one whose first Granny does not play has none.
void bind_starting_animation(Drawable& drawable, const data::Model& entry, const AnimationSet::SceneSource& scenes);

// The animations that an object plays at once, which are blended by their weights. Times are
// seconds of the clock that the object's animations run by.
struct Playback {
    static constexpr double never = std::numeric_limits<double>::infinity();

    enum class Role : std::uint8_t {
        // The animation that the whole body is in.
        Base,
        // Takes the place of the base when that ends.
        Next,
        // Played once over the base, on the bones that it has tracks for.
        Over,
        // The same, looping until something ends it.
        Held,
        // Was one of these, and is being eased out.
        Leaving,
    };

    // A weight's factor over time: a cubic Bezier curve of four values.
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
        // How many seconds of the animation go by in one of the clock.
        float speed = 1;

        // How far it is eased in, or not yet eased out: from 0 to 1.
        float eased(double now) const;
        // 0 before it starts and once it has ended.
        float weight_at(double now) const;
        bool operator==(const Layer&) const = default;
    };

    std::vector<Layer> layers;

    // Each plays an animation of `set` from `now`, eased in over `ease` seconds as what had its role
    // is eased out. For a number that the set lacks it changes nothing and gives false.

    // As the base (1.5C `0046f6a0`), dropping what was to follow. Played `loops` times, it is eased
    // out over the same time at its end.
    bool play(const AnimationSet& set, std::uint8_t number, double now, std::uint32_t loops = 0, float ease = 0,
              float speed = 1);
    // To loop from the end of the base (1.5C `00470770`), eased in over the last `ease` seconds
    // before: at once when the base has ended, and never when it loops without end. False as well
    // without a base.
    bool queue(const AnimationSet& set, std::uint8_t number, double now, float ease = 0);
    // Over the base, once (1.5C `004701e0`) or until it is let go (1.5C `004704e0`).
    bool play_over(const AnimationSet& set, std::uint8_t number, double now, float ease = 0);
    bool hold_over(const AnimationSet& set, std::uint8_t number, double now, float ease = 0);
    // Eases out what is held over the base.
    void let_go(double now, float ease);
    void stop() { layers.clear(); }
    // Drops the animations and the easing that have ended by `now`, and makes what was to follow
    // the base the base.
    void update(double now);

    const Layer* find(Role role) const;
    // Whether the pose stays what it was at the last update until something else is played.
    bool holds_still(const AnimationSet& set) const;

    bool operator==(const Playback&) const = default;

private:
    void leave(Role role, double now, float ease);
};

// The pose of `drawable` at `now` by what its first model plays: the rest pose of its skeletons
// when it plays nothing.
Pose pose_at(const Drawable& drawable, const AnimationSet& set, const Playback& playback, double now);

} // namespace odl::model
