#pragma once

#include "engine/camera/perspective.h"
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

#include <cstddef>
#include <cstdint>
#include <functional>

// Images of a creature alone. How the Steam version takes the portrait of one (`00504bf0`, `00505010`):
// docs/systems/ui/player-frame.md#the-portrait-on-the-player-frame.
namespace odl::scene {

// The side of the square portrait, in pixels.
inline constexpr std::uint32_t portrait_size = 128;
// The first of the 67 rows of it that the player frame shows.
inline constexpr float player_frame_row = 46.0F;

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
// the bone `Bip01 Head` it stands as far off as makes the head half as wide as the portrait, in the middle of the 67
// rows from `first_row` on, on any screen. A small body without a head, but with a bone for a helm, gets the game's
// shot, and any other is seen whole.
Portrait portrait_of(const PortraitSubject& subject, const data::BodyTable& bodies, float field_of_view, float units,
                     float first_row = player_frame_row);

// How a version shows the player among its gear: from in front and to the side, under the light of the portrait. The
// distances are in world units, from the feet of the player.
struct FigureShot {
    // Of the camera, and the first also of the light.
    float ahead;
    float to_the_left;
    float eye_height;
    float light_height;
    // Of 1,024 to a full turn. The player faces the camera at 0.
    float turned_past_the_camera;
    float zoom;
    // The screen that the pages are laid out for, in pixels.
    glm::vec2 screen;
};
// 1.5C `004e2fc0`, `004e32a0`.
inline constexpr FigureShot collectors_figure{
    3712.0F, 1728.0F, 928.0F, 2976.0F, 24.0F, camera::collectors_zoom, {800.0F, 600.0F}};
// Steam `00504720`, `00504870`, on a screen of 5:4. On a wider one it has other distances, by which the player stays in
// the middle of the window and keeps its size there.
inline constexpr FigureShot steam_figure{
    6144.0F, 2336.0F, 864.0F, 2912.0F, 0.0F, camera::steam_zoom, {1280.0F, 1024.0F}};

// A rectangle of the screen of a shot.
struct FigureArea {
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
};
// The game draws the player over the whole screen, of which this is the part that `area` covers.
Portrait figure_of(const PortraitSubject& subject, const data::BodyTable& bodies, const FigureShot& figure,
                   const FigureArea& area, float units);

// How a version shows a new character on the screen where the player makes it. The camera stands at the origin and
// looks along z, and the light is the same in both versions.
struct HeroShot {
    // How far the camera looks down, and the heading of the hero, of 1,024 to a full turn.
    float pitch = 0;
    float heading = 0;
    // In world units.
    formats::Vec3 feet;
    // The rest is in pixels of the screen that the page is laid out for. `middle` is what the camera looks at.
    float focal_length = 0;
    glm::vec2 middle{0.0F};
    glm::vec2 screen{1.0F};
};
// 1.5C `004e2d40`, for a screen of 800 by 600. On a larger one the hero stays at the same pixels from the upper left.
HeroShot collectors_hero(std::size_t body_type, float screen_width, float screen_height);
// Steam `004fcd90`.
HeroShot steam_hero(float screen_width, float screen_height);
Portrait hero_of(const PortraitSubject& subject, const data::BodyTable& bodies, const HeroShot& hero, float units);

// The portrait or the figure, for a scene that knows the creature and its units.
using TakePortrait = std::function<Portrait(const PortraitSubject&, const data::BodyTable&, float units)>;
TakePortrait portrait_on(float screen_width, float screen_height, float first_row = player_frame_row);
TakePortrait figure_in(const FigureShot& figure, const FigureArea& area);

} // namespace odl::scene
