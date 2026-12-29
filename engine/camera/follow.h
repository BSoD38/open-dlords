#pragma once

#include "engine/formats/vec3.h"

#include <functional>
#include <optional>

namespace odl::camera {

// Whom a camera follows. Angles are in the game's units, 1024 to a full turn.
struct Followed {
    formats::Vec3 feet;
    float height = 0;
    // It faces along (sin heading, 0, cos heading).
    float heading = 0;
    // Above 0 it looks down.
    float look = 0;
    bool walks_forward = false;
    bool in_the_air = false;
};

// What keeps a camera from going somewhere.
struct Barriers {
    // Where a straight way from one place to another is first stopped. Nothing when it is clear.
    std::function<std::optional<formats::Vec3>(const formats::Vec3& from, const formats::Vec3& to)> obstacle;
    // The height of the ground, for the overworld alone.
    std::function<float(const formats::Vec3& place)> ground;
    std::function<bool(const formats::Vec3& place)> under_water;
};

// The game's camera behind a member of the party (1.5C `0051c1c0`), in world units. What of the
// game's goes by the frame goes by the time here. How it moves is in docs/systems/camera.md.
class FollowCamera {
public:
    static constexpr float nearest = 1024.0F;
    static constexpr float farthest = 8192.0F;

    // How far off it is where nothing is in the way: above 0 it comes nearer.
    void zoom(float steps);
    // Turns it round the member, whichever way that faces.
    void swing(float by) { swing_ += by; }

    // The camera swings back unless it `holds` the swing.
    void update(float seconds, const Followed& whom, const Barriers& barriers, bool holds = false);
    // Has it be where it belongs with the next update, however far that is.
    void jump() { placed_ = false; }

    const formats::Vec3& position() const { return position_; }
    // Of length 1.
    formats::Vec3 ahead() const;

private:
    bool placed_ = false;
    formats::Vec3 position_;
    formats::Vec3 feet_;
    // Where it is round the member, in units of angle.
    float yaw_ = 0;
    float pitch_ = 0;
    float swing_ = 0;
    float wanted_distance_ = 2432.0F;
    float zoomed_ = 2432.0F;
    float distance_ = 2432.0F;
    // How much higher it looks as it has less room than it is to have.
    float raise_ = 0;
    // Where it looks, in radians: from +Z towards +X, and above the horizon.
    float facing_ = 0;
    float tilt_ = 0;
};

} // namespace odl::camera
