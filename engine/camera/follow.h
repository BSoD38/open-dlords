#pragma once

#include "engine/formats/vec3.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace odl::camera {

// The player character that a camera follows. Angles are in the game's units, 1024 to a full turn.
struct Followed {
    formats::Vec3 feet;
    float height = 0;
    // The player faces along (sin heading, 0, cos heading).
    float heading = 0;
    // A positive value looks down.
    float pitch = 0;
    bool is_walking_forward = false;
    bool is_airborne = false;
};

struct Barriers {
    // The first point where a straight line from `from` to `to` is blocked. Empty when the line is clear.
    std::function<std::optional<formats::Vec3>(const formats::Vec3& from, const formats::Vec3& to)> obstacle;
    // The height of the ground. Set on the overworld only.
    std::function<float(const formats::Vec3& place)> ground;
    std::function<bool(const formats::Vec3& place)> under_water;
};

// What the player's settings ask of the camera.
struct Handling {
    // It stays where it is swung to, at the distance that the player set.
    bool orbits = false;
    // Its angles and its place are not eased, whatever the smoothing. The zoom and the way back from an obstacle are.
    bool stiff = false;
    // The option of the Collector's Edition, from 0 to 100. Its angles ease more slowly with a higher value.
    std::uint32_t smoothing = 50;
};

// The game's camera behind a player character (1.5C `0051c1c0`), in world units. Where the game updates per frame, this
// camera updates by elapsed time. How it moves is described in docs/systems/camera.md.
class FollowCamera {
public:
    static constexpr float min_distance = 1024.0F;
    static constexpr float max_distance = 8192.0F;

    // Changes the distance the camera keeps when nothing is in the way. Positive `steps` move it closer.
    void zoom(float steps);
    // Rotates the camera around the player, relative to the player's heading. `by` is in units of angle.
    void swing(float by) { swing_ += by; }
    float swung() const { return swing_; }
    void set_handling(const Handling& handling) { handling_ = handling; }
    const Handling& handling() const { return handling_; }

    // The swing eases back to 0 unless `holds` is true or the camera orbits.
    void update(float seconds, const Followed& whom, const Barriers& barriers, bool holds = false);
    // Makes the next update move the camera straight to its place behind the player, however far that is.
    void jump() {
        placed_ = false;
        swing_ = 0.0F;
    }

    const formats::Vec3& position() const { return position_; }
    // Of length 1.
    formats::Vec3 ahead() const;

private:
    Handling handling_;
    bool placed_ = false;
    formats::Vec3 position_;
    formats::Vec3 feet_;
    // The camera's angles around the player, in units of angle.
    float yaw_ = 0;
    float pitch_ = 0;
    float swing_ = 0;
    float wanted_distance_ = 2432.0F;
    float zoomed_ = 2432.0F;
    float distance_ = 2432.0F;
    // Extra height of the point the camera looks from and at. It grows as obstacles leave the camera less room.
    float raise_ = 0;
    // The view direction in radians: `facing_` from +Z towards +X, `tilt_` above the horizon.
    float facing_ = 0;
    float tilt_ = 0;
};

} // namespace odl::camera
