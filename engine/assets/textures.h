#pragma once

#include "engine/assets/install.h"
#include "engine/formats/image.h"
#include "engine/level/water.h"
#include "engine/sky/sky.h"

#include <optional>
#include <string>
#include <vector>

namespace odl::assets {

// Water that reflects the environment map of that name, or the one the game starts with where
// the name is empty. Nothing when a texture cannot be read.
std::optional<level::WaterTextures> water_textures(const Install& install, const std::string& reflection);

// A texture that cannot be read has no pixels.
sky::Textures sky_textures(const Install& install);

// Of the overworld's ground. Both throw when they cannot be read.
formats::IndexedImage ground_noise(const Install& install);
std::vector<formats::Image> road_textures(const Install& install);

} // namespace odl::assets
