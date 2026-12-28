#pragma once

#include "engine/formats/data_tables.h"
#include "engine/formats/vec3.h"
#include "engine/level/doors.h"
#include "engine/model/drawable.h"
#include "engine/model/pose.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace odl::simulation {

// The upright cylinder that a creature or a round prop collides by, in world units, which stands
// where the creature or the prop is. One without a radius collides with nothing.
struct Body {
    float radius = 0;
    float height = 0;

    bool operator==(const Body&) const = default;
};

Body body_of(const formats::MonsterRecord& kind);
// Of one that collides with nothing too.
float height_of(const formats::MonsterRecord& kind);
// What the game keeps as the radius of a creature's object, whatever it collides by.
float radius_of(const formats::MonsterRecord& kind);
Body body_of(const formats::PropRecord& kind);

// A prop that creatures collide with, in world units.
struct SolidProp {
    // Of a prop of a round kind, which creatures do not step onto: it stands at `centre`.
    std::optional<Body> body;
    // Of any other, three corners each.
    std::vector<formats::Vec3> triangles;
    // All of it is nearer than `radius` to `centre`, over the ground.
    formats::Vec3 centre;
    float radius = 0;
};

// Of a prop whose model is in `pose`. Nothing for one that nothing collides with. `transform` is
// its world transform, and a round one is `widening` times as wide as its kind.
std::optional<SolidProp> solid_prop(const formats::PropRecord& kind, const formats::Vec3& position,
                                    const model::Drawable& drawable, const model::Pose& pose,
                                    const model::Matrix& transform, float widening = 1.0F);

// Part of the outline, seen from above, of what stands in a creature's way: all that is nearer
// than `radius` to the line between two points.
struct Obstacle {
    formats::Vec3 from;
    formats::Vec3 to;
    float radius = 0;
    // Another creature, and not a prop.
    bool alive = false;

    // Of the line, over the ground.
    formats::Vec3 nearest_to(const formats::Vec3& place) const;
    float distance_to(const formats::Vec3& place) const;
};

// What the creatures of a level or of the overworld collide with besides its walls: each other,
// the props and the doors. A copy shares all but the creatures, so that a search on another
// thread can have one of its own.
class Obstacles {
public:
    // The props of a level, or of a block of the overworld, in place of those it had.
    void set_props(std::uint32_t block, std::vector<SolidProp> props);
    void drop_props(std::uint32_t block) { blocks_.erase(block); }
    bool has_props(std::uint32_t block) const { return blocks_.contains(block); }
    // Where the models of the level are, as `placements` gives them.
    void set_doors(std::vector<level::ModelPlacement> placements) {
        doors_ = std::make_shared<const std::vector<level::ModelPlacement>>(std::move(placements));
    }
    // Puts the creature of a number at a position.
    void set_creature(std::uint32_t number, const Body& body, const formats::Vec3& position);
    void drop_creature(std::uint32_t number) { creatures_.erase(number); }

    // None while each model is where the file has it.
    std::span<const level::ModelPlacement> doors() const { return *doors_; }
    // The highest surface of a prop at a point, among those no higher than `most`.
    std::optional<float> surface_at(float x, float z, float most) const;
    // Where a line from one place to another first meets a prop.
    std::optional<formats::Vec3> meets_a_prop(const formats::Vec3& from, const formats::Vec3& to) const;
    // What a creature at `feet` would walk into within `reach` of its body. It steps onto what
    // reaches no higher than `highest_step` over its feet, or than half its radius if that is more.
    std::vector<Obstacle> around(std::uint32_t number, const Body& body, const formats::Vec3& feet,
                                 float highest_step, float reach) const;

private:
    struct Block {
        std::vector<SolidProp> props;
        // Round all of them, seen from above.
        formats::Vec3 low;
        formats::Vec3 high;
    };
    struct Creature {
        Body body;
        formats::Vec3 position;
    };

    std::map<std::uint32_t, std::shared_ptr<const Block>> blocks_;
    std::shared_ptr<const std::vector<level::ModelPlacement>> doors_ =
        std::make_shared<const std::vector<level::ModelPlacement>>();
    std::map<std::uint32_t, Creature> creatures_;
};

} // namespace odl::simulation
