#pragma once

#include "engine/formats/data_tables.h"
#include "engine/formats/vec3.h"
#include "engine/level/doors.h"
#include "engine/model/drawable.h"
#include "engine/model/pose.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace odl::simulation {

// The vertical cylinder that a creature or a round prop collides with, in world units, placed at its position. A
// radius of 0 means no collision.
struct Body {
    float radius = 0;
    float height = 0;

    bool operator==(const Body&) const = default;
};

Body body_of(const formats::MonsterRecord& kind);
// Also defined for a creature that does not collide.
float height_of(const formats::MonsterRecord& kind);
// The radius of the game's creature object, even if it does not collide.
float radius_of(const formats::MonsterRecord& kind);
Body body_of(const formats::PropRecord& kind);

// A prop that creatures collide with, in world units.
struct SolidProp {
    // Set for a prop of a round kind, which creatures do not step onto. It stands at `centre`.
    std::optional<Body> body;
    // For any other prop: its triangles, three corners each.
    std::vector<formats::Vec3> triangles;
    // The whole prop is within `radius` of `centre`, measured horizontally.
    formats::Vec3 centre;
    float radius = 0;

    // Where no creature is spawned: see `Obstacles::has_room`. `position` is that of the prop, and `full_body` is its
    // cylinder at the full radius of its kind.
    formats::Vec3 position;
    Body full_body;
    bool has_path_map = false;
    bool holds_creatures = false;
};

// The collision shape of a prop whose model is in `pose`. Nothing for a prop that does not collide. `transform` is
// its world transform. The radius of a round prop is that of its kind times `widening`.
std::optional<SolidProp> solid_prop(const formats::PropRecord& kind, const formats::Vec3& position,
                                    const model::Drawable& drawable, const model::Pose& pose,
                                    const model::Matrix& transform, float widening = 1.0F);

// The fraction of the line from `from` to `from + direction` at which it meets a triangle.
std::optional<float> triangle_hit_distance(const formats::Vec3& from, const formats::Vec3& direction,
                                           const formats::Vec3& a, const formats::Vec3& b, const formats::Vec3& c);

// A part of the top-down outline of something in a creature's way: everything within `radius` of the line from `from`
// to `to`.
struct Obstacle {
    formats::Vec3 from;
    formats::Vec3 to;
    float radius = 0;
    // A creature, not a prop.
    bool alive = false;

    // Measured to the line, horizontally.
    formats::Vec3 nearest_to(const formats::Vec3& place) const;
    float distance_to(const formats::Vec3& place) const;
};

// What creatures of a level or the overworld collide with, apart from walls: each other, props and doors. A copy
// shares the props and doors but has its own creatures, so a search on another thread can use a copy.
class Obstacles {
public:
    // Replaces the props of a level or of an overworld block.
    void set_props(std::uint32_t block, std::vector<SolidProp> props);
    void drop_props(std::uint32_t block) { blocks_.erase(block); }
    bool has_props(std::uint32_t block) const { return blocks_.contains(block); }
    // Sets the placements of the level's models, from `placements`.
    void set_doors(std::vector<level::ModelPlacement> placements) {
        doors_ = std::make_shared<const std::vector<level::ModelPlacement>>(std::move(placements));
    }
    void set_creature(std::uint32_t number, const Body& body, const formats::Vec3& position);
    void drop_creature(std::uint32_t number) { creatures_.erase(number); }

    // Empty while every model is where the file puts it.
    std::span<const level::ModelPlacement> doors() const { return *doors_; }
    // The highest prop surface at a point that is no higher than `max_height`.
    std::optional<float> surface_at(float x, float z, float max_height) const;
    // The first point where the line from `from` to `to` hits a prop.
    std::optional<formats::Vec3> find_prop_hit(const formats::Vec3& from, const formats::Vec3& to) const;
    struct MetCreature {
        std::uint32_t number = 0;
        // Where the ball is when it touches the creature.
        formats::Vec3 at;
    };
    // The first creature whose body a ball of this radius touches on its way from `from` to `to`. It goes through
    // those that `ignores` says it does.
    // shortcut: the game tests the triangles of the posed model (1.5C `0050cf40`), which a thin limb lets a missile
    // pass; test the model once a missile that should have missed is seen to hit.
    std::optional<MetCreature> find_creature_hit(const formats::Vec3& from, const formats::Vec3& to, float radius,
                                                 const std::function<bool(std::uint32_t)>& ignores) const;
    // The number of that creature, where all but `but` count.
    std::optional<std::uint32_t> first_creature_on(const formats::Vec3& from, const formats::Vec3& to, float radius,
                                                   std::uint32_t but) const;
    // Whether the game would spawn a creature at `feet`: nothing is within `radius`. A creature or a prop counts as a
    // cylinder, and a prop with a path map as the box around it, or as its triangles if it holds creatures.
    bool has_room(const formats::Vec3& feet, float radius) const;
    // The obstacles within `reach` of the body of a creature at `feet`. The creature steps onto anything no higher
    // above its feet than `max_step_height`, or than half its radius if that is more.
    std::vector<Obstacle> around(std::uint32_t number, const Body& body, const formats::Vec3& feet,
                                 float max_step_height, float reach) const;

private:
    struct Block {
        std::vector<SolidProp> props;
        // Bounds of all the props, seen from above.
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
