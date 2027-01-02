#pragma once

#include "engine/formats/data_tables.h"
#include "engine/level/props.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"
#include "engine/simulation/obstacles.h"
#include "engine/simulation/prop_animation.h"

#include <optional>

namespace odl::simulation {

// The model of a prop. The drawable and the animations have to outlive the prop.
struct PropModel {
    const model::Drawable* drawable = nullptr;
    const model::AnimationSet* animations = nullptr;
    std::optional<level::BoundingSphere> sphere;

    // Whether the model's initial animation moves.
    bool loops() const { return drawable->animation && !drawable->animation->still(); }
};

// A prop of a level, its kind, and what it is shown by.
struct ModelledProp {
    level::PlacedProp prop;
    formats::PropRecord kind;
    PropModel model;
    std::optional<PropModel> second_model = std::nullopt;
};

// A prop that can be switched on and off, or whose model animates by itself.
class ActiveProp {
public:
    explicit ActiveProp(const ModelledProp& made);

    const level::PlacedProp& prop() const { return made_.prop; }
    const formats::PropRecord& kind() const { return made_.kind; }

    // Whether it has a model or animation for the on state.
    bool can_turn() const;
    bool on() const { return on_; }
    bool can_break() const { return !on_ && (made_.kind.flags & formats::PropRecord::Breakable) != 0; }
    bool broken() const { return on_ && (made_.kind.flags & formats::PropRecord::Breakable) != 0; }
    bool has_second_model() const { return on_ && made_.second_model; }
    const PropModel& shown() const { return has_second_model() ? *made_.second_model : made_.model; }
    // Null while it is in the default pose of its model.
    const model::Playback* playing() const { return turned_ ? &playback_ : nullptr; }

    void turn(bool on, double now);
    // Has it do an action. Every action but `StayOff` and `TurnOff` leaves it on.
    void act(PropAction action, double now);
    // Moves it, and turns it by `angles` if they are given.
    void put(const formats::Vec3& position, const std::optional<formats::Vec3>& angles);
    // A passable prop has no `solid`.
    void set_passable(bool is_passable);
    void update(double now);

    // That of the model that it shows.
    model::Pose pose(double now) const;
    // What creatures collide with at `now`: nothing once it shows its second model, a crate in
    // pieces (1.5C `0053b310`), or while it is passable.
    std::optional<SolidProp> solid(double now) const;
    // Whether `solid` may have changed since the last call.
    bool take_changed();

private:
    ModelledProp made_;
    bool on_ = false;
    // Until first switched, it keeps the default pose of its model, like every new prop in the game.
    bool turned_ = false;
    bool moves_ = false;
    bool changed_ = false;
    bool is_passable_ = false;
    model::Playback playback_;
};

} // namespace odl::simulation
