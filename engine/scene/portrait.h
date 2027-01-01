#pragma once

#include "engine/data/body_table.h"
#include "engine/data/model_table.h"
#include "engine/formats/vec3.h"
#include "engine/level/creatures.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"
#include "engine/model/pose.h"
#include "engine/render/model_renderer.h"
#include "engine/scene/view.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>

// Images of a creature alone. How the Steam version takes the portrait of one (`00504bf0`, `00505010`):
// docs/systems/ui.md#the-portrait-on-the-player-frame.
namespace odl::scene {

// The side of the square portrait, in pixels.
inline constexpr std::uint32_t portrait_size = 128;

// In world units.
struct PortraitShot {
    formats::Vec3 camera;
    formats::Vec3 light;
    // The heading that the creature is turned to for the shot, in units of 1024 to the full turn.
    float heading = 0;
};
PortraitShot portrait_shot(const formats::Vec3& feet, float heading);

// The field of view of the portrait, in radians. The game cuts the portrait out of the middle of a view of the whole
// screen, so the wider the screen is in pixels, the narrower the view.
float portrait_field_of_view(float screen_width, float screen_height);

// The pose that a portrait is taken in, whatever the creature does: the start of the animation in which it stands
// at ease, or the rest pose of a model without that animation. Not as the game, which takes the pose of the moment.
model::Pose portrait_pose(const model::Drawable& body, const model::AnimationSet& animations);

struct PortraitSubject {
    // As the scene draws it. The portrait has it upright, whatever its pitch.
    level::Creature creature;
    // Its height in world units, for a body without a bone of the head.
    float height = 0;
    const model::Drawable* body = nullptr;
    // As `portrait_pose` gives it.
    const model::Pose* pose = nullptr;
    // Of its bounding sphere: the centre in model space, and the radius in world units.
    glm::vec4 centre{0.0F, 0.0F, 0.0F, 1.0F};
    float radius = 0;
    data::LightFactors factors;
    bool is_player = false;
};

struct Portrait {
    // The creature turned for the shot, with the world transform of its body.
    level::Creature turned;
    // In scene units.
    Camera camera;
    // The only light on the creature, at a position in scene units. Black when it does not reach the creature.
    render::Light light;
    glm::vec3 ambient{0.0F};
    glm::vec3 specular{0.0F};
};
// `units` is the number of scene units to the world unit. The camera is on the side of the game's. For a body with
// the bone `Bip01 Head` it stands as far off as makes the head half as wide as the portrait, in the middle of what the
// player frame shows, on any screen. Another body gets the game's shot.
Portrait portrait_of(const PortraitSubject& subject, const data::BodyTable& bodies, float field_of_view, float units);

// A rectangle of the screen of 800 by 600 that the pages of the Collector's Edition are laid out for, in pixels.
struct FigureArea {
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
};
// How the page of the gear shows the player (1.5C `004e2fc0`, `004e32a0`): from in front and to the side, under the
// light of the portrait. The game draws it over the whole screen, of which this is the part that `area` covers.
Portrait figure_of(const PortraitSubject& subject, const data::BodyTable& bodies, const FigureArea& area, float units);

// Either of the two, for a scene that knows the creature and its units.
using TakePortrait = std::function<Portrait(const PortraitSubject&, const data::BodyTable&, float units)>;
TakePortrait portrait_on(float screen_width, float screen_height);
TakePortrait figure_in(const FigureArea& area);

} // namespace odl::scene
