#pragma once

// docs/systems/camera.md
namespace odl::camera {

// The larger dimension of the frame, divided by the zoom, is the distance of the projection
// plane from the camera in pixels (1.5C `00604a58` and `00460ab0`, Steam `00786474` and
// `00476e40`).
inline constexpr float collectors_zoom = 1.6F;
inline constexpr float steam_zoom = 1.3F;

// In radians, for a frame of aspect ratio `aspect` (width over height).
float vertical_field_of_view(float zoom, float aspect);

} // namespace odl::camera
