#pragma once

#include "engine/assets/install.h"
#include "engine/formats/image.h"
#include "engine/level/water.h"
#include "engine/sky/sky.h"

#include <optional>
#include <string>
#include <vector>

namespace odl::assets {

// The water textures, reflecting the environment map of that name, or the game's default one when
// the name is empty. Empty when a texture cannot be read.
std::optional<level::WaterTextures> water_textures(const Install& install, const std::string& reflection);

// A texture that cannot be read has no pixels.
sky::Textures sky_textures(const Install& install);

// The noise image and road textures of the overworld's ground. Both functions throw when they
// cannot be read.
formats::IndexedImage ground_noise(const Install& install);
std::vector<formats::Image> road_textures(const Install& install);

} // namespace odl::assets
