#pragma once

#include "engine/data/model_table.h"
#include "engine/formats/gr2_scene.h"
#include "engine/model/animation.h"
#include "engine/model/drawable.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string_view>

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

// What an object plays at full weight: nothing, or one animation and the one queued to loop
// after it (1.5C `0046f6a0`, `00470770`). Times are seconds of the clock that the object's
// animations run by.
struct Playback {
    struct Playing {
        std::uint8_t number = 0;
        double started = 0;
        // 0 for looping without end.
        std::uint32_t loops = 0;

        bool operator==(const Playing&) const = default;
    };
    struct Queued {
        std::uint8_t number = 0;
        // Infinite after an animation that loops without end.
        double starts = 0;

        bool operator==(const Queued&) const = default;
    };

    std::optional<Playing> playing;
    std::optional<Queued> queued;

    // Plays an animation of `set` from `now`, in place of what plays and of what is queued. For a
    // number that the set lacks it changes nothing and gives false.
    bool play(const AnimationSet& set, std::uint8_t number, double now, std::uint32_t loops = 0);
    // Queues an animation of `set` to loop from the moment the one that plays ends: from `now`
    // when it has ended, and never when it loops without end. It changes nothing and gives false
    // when nothing plays or the set lacks the number.
    bool queue(const AnimationSet& set, std::uint8_t number, double now);
    void stop();
    // What plays at `now`: the queued animation once it has started.
    Playback at(double now) const;

    bool operator==(const Playback&) const = default;
};

// The pose of `drawable` at `now` by what its first model plays: the rest pose of its skeletons
// when it plays nothing.
Pose pose_at(const Drawable& drawable, const AnimationSet& set, const Playback& playback, double now);

} // namespace odl::model
