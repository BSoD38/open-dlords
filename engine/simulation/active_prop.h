#pragma once

#include "engine/formats/data_tables.h"
#include "engine/level/props.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"
#include "engine/simulation/obstacles.h"

#include <optional>

namespace odl::simulation {

// What a prop is shown by. The drawable and the animations have to outlive the prop.
struct PropModel {
    const model::Drawable* drawable = nullptr;
    const model::AnimationSet* animations = nullptr;
    std::optional<level::BoundingSphere> sphere;

    // Whether the animation that the model starts in moves it.
    bool loops() const { return drawable->animation && !drawable->animation->still(); }
};

// A prop of a level, its kind, and what it is shown by.
struct ModelledProp {
    level::PlacedProp prop;
    formats::PropRecord kind;
    PropModel model;
    std::optional<PropModel> second_model = std::nullopt;
};

// A prop whose model turns on and off, or moves by itself.
class ActiveProp {
public:
    explicit ActiveProp(const ModelledProp& made);

    const level::PlacedProp& prop() const { return made_.prop; }
    const formats::PropRecord& kind() const { return made_.kind; }

    // Whether it has something to show when it is on.
    bool can_turn() const;
    bool on() const { return on_; }
    bool can_break() const { return !on_ && (made_.kind.flags & formats::PropRecord::Breakable) != 0; }
    bool broken() const { return on_ && (made_.kind.flags & formats::PropRecord::Breakable) != 0; }
    bool shows_second_model() const { return on_ && made_.second_model; }
    const PropModel& shown() const { return shows_second_model() ? *made_.second_model : made_.model; }
    // Null while it is in the pose that its model is in by itself.
    const model::Playback* playing() const { return turned_ ? &playback_ : nullptr; }

    void turn(bool on, double now);
    void update(double now);

    // What creatures collide with at `now`: nothing once it shows its second model, a crate in
    // pieces (1.5C `0053b310`).
    std::optional<SolidProp> solid(double now) const;
    // Whether that may be another than when this was last asked.
    bool take_changed();

private:
    ModelledProp made_;
    bool on_ = false;
    // Until it is turned it is in its model's pose, as every prop the game has just made.
    bool turned_ = false;
    bool moves_ = false;
    bool changed_ = false;
    model::Playback playback_;
};

} // namespace odl::simulation
