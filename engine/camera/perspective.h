#pragma once

// docs/systems/camera.md
namespace odl::camera {

// The larger side of the picture, divided by the zoom, is how far the picture lies from the eye
// in pixels (1.5C `00604a58` and `00460ab0`, Steam `00786474` and `00476e40`).
inline constexpr float collectors_zoom = 1.6F;
inline constexpr float steam_zoom = 1.3F;

// In radians, from the bottom to the top of a picture `aspect` times as wide as it is high.
float vertical_field_of_view(float zoom, float aspect);

} // namespace odl::camera
